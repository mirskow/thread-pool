#include "tpool/thread_pool.hpp"

#include <stdexcept>
#include <utility>
#include <iostream>
#include <cstdint>

namespace {
    thread_local ThreadPool* current_pool = nullptr;
    thread_local std::size_t current_worker_id = 0;

    thread_local std::uint64_t steal_rng_state = 0;
    thread_local std::uint32_t tick = 0;

    thread_local std::vector<Task> batch_buffer;

    std::uint64_t next_random() {
        steal_rng_state ^= steal_rng_state >> 12;
        steal_rng_state ^= steal_rng_state << 25;
        steal_rng_state ^= steal_rng_state >> 27;

        return steal_rng_state * 0x2545F4914F6CDD1DULL;
    }
}

ThreadPool::ThreadPool(std::size_t thread_count) {
    if (thread_count == 0) {
        throw std::invalid_argument("ThreadPool requires at least one worker");
    }

    local_queues.reserve(thread_count);
    workers.reserve(thread_count);

    for (std::size_t i = 0; i < thread_count; ++i) {
        local_queues.push_back(std::make_unique<TaskQueue>());
    }

    try {
        for (std::size_t i = 0; i < thread_count; ++i) {
            workers.emplace_back(&ThreadPool::worker_loop, this, i);
        }
    } catch (...) {
        shutdown();
        throw;
    }
}

ThreadPool::~ThreadPool() {
    shutdown();
}

void ThreadPool::worker_loop(std::size_t worker_id) {
    current_pool = this;
    current_worker_id = worker_id;

    steal_rng_state =
        reinterpret_cast<std::uintptr_t>(this) ^
        (static_cast<std::uint64_t>(worker_id) + 1) *
        0x9E3779B97F4A7C15ULL;

    if (steal_rng_state == 0) {
        steal_rng_state = 1;
    }

    Task task;

    while (true) {
        if (!wait_for_task(worker_id, task)) {
            break;
        }

        try {
            task();
        } catch (const std::exception& e) {
            std::cerr << "Task execution failed: " << e.what() << '\n';
        } catch (...) {
            std::cerr << "Task execution failed: unknown exception\n";
        }

        task = nullptr;
        finish(1);
    }

    current_pool = nullptr;
}

bool ThreadPool::wait_for_task(std::size_t worker_id, Task& task) {
    while (true) {
        if (try_get_task(worker_id, task)) {
            return true;
        }

        if (stopping.load(std::memory_order_acquire)) {
            return try_get_task(worker_id, task);
        }

        sleepers.fetch_add(1, std::memory_order_seq_cst);

        const std::size_t epoch = work_epoch.load(std::memory_order_seq_cst);

        if (try_get_task(worker_id, task)) {
            sleepers.fetch_sub(1, std::memory_order_seq_cst);
            return true;
        }

        if (stopping.load(std::memory_order_acquire)) {
            sleepers.fetch_sub(1, std::memory_order_seq_cst);
            return try_get_task(worker_id, task);
        }

        work_epoch.wait(epoch, std::memory_order_acquire);

        sleepers.fetch_sub(1, std::memory_order_seq_cst);
    }
}

bool ThreadPool::try_get_task(std::size_t worker_id, Task& task) {
    if (++tick % kInjectionCheckInterval == 0) {
        if (take_batch(global_queue, worker_id, task, local_queues.size()) != 0) {
            return true;
        }
    }

    if (local_queues[worker_id]->try_pop_local(task)) {
        return true;
    }

    if (take_batch(global_queue, worker_id, task, local_queues.size()) != 0) {
        return true;
    }

    const std::size_t n = local_queues.size();
    if (n <= 1) {
        return false;
    }

    const std::size_t start = next_random() % (n - 1);

    for (std::size_t i = 0; i < n - 1; ++i) {
        const std::size_t idx = (start + i) % (n - 1);
        const std::size_t victim = idx >= worker_id ? idx + 1 : idx;

        const std::size_t taken = take_batch(*local_queues[victim], worker_id, task, 2);

        if (taken != 0) {
            stolen_tasks.fetch_add(taken, std::memory_order_relaxed);
            return true;
        }
    }

    return false;
}

std::size_t ThreadPool::take_batch(TaskQueue& src, std::size_t worker_id, Task& task, std::size_t divisor) {
    auto& buffer = batch_buffer;
    buffer.clear();

    const std::size_t taken = src.pop_batch(buffer, kMaxBatch, divisor);

    if (taken == 0) {
        return 0;
    }

    task = std::move(buffer[0]);

    if (taken > 1) {
        local_queues[worker_id]->adopt_batch(buffer, 1);
        signal_work(1);
    }

    buffer.clear();

    return taken;
}

void ThreadPool::signal_work(std::size_t count) {
    const std::size_t sleeping = sleepers.load(std::memory_order_seq_cst);
    if (sleeping == 0) {
        return;
    }

    work_epoch.fetch_add(1, std::memory_order_seq_cst);

    if (count >= sleeping) {
        work_epoch.notify_all();
    } else {
        for (std::size_t i = 0; i < count; ++i) {
            work_epoch.notify_one();
        }
    }
}

bool ThreadPool::enqueue(Task task) {
    if (!task || stopping.load(std::memory_order_acquire)) {
        return false;
    }

    TaskQueue* target_queue = &global_queue;

    if (current_pool == this) {
        target_queue = local_queues[current_worker_id].get();
    }

    pending.fetch_add(1, std::memory_order_relaxed);

    try {
        if (!target_queue->push(std::move(task))) {
            if (pending.fetch_sub(1, std::memory_order_acq_rel) == 1) {
                pending.notify_all();
            }

            return false;
        }
    } catch (...) {
        if (pending.fetch_sub(1, std::memory_order_acq_rel) == 1) {
            pending.notify_all();
        }

        throw;
    }

    signal_work(1);
    return true;
}

bool ThreadPool::enqueue_bulk(std::vector<Task>& tasks) {
    if (tasks.empty()) {
        return true;
    }

    if (stopping.load(std::memory_order_acquire)) {
        return false;
    }

    TaskQueue* target_queue = &global_queue;

    if (current_pool == this) {
        target_queue = local_queues[current_worker_id].get();
    }

    const std::size_t count = tasks.size();
    std::size_t accepted = 0;

    pending.fetch_add(count, std::memory_order_relaxed);

    try {
        if (!target_queue->push_batch(tasks, accepted)) {
            finish(count - accepted);
            return false;
        }
    } catch (...) {
        signal_work(accepted);
        finish(count - accepted);
        throw;
    }

    signal_work(accepted);
    return true;
}

void ThreadPool::post(Task task) {
    if (!task) {
        throw std::invalid_argument("ThreadPool::post: empty task");
    }

    if (!enqueue(std::move(task))) {
        throw std::runtime_error("ThreadPool is stopped");
    }
}

void ThreadPool::post_bulk(std::vector<Task> tasks) {
    if (tasks.empty()) {
        return;
    }

    for (const auto& task : tasks) {
        if (!task) {
            throw std::invalid_argument("ThreadPool::post_bulk: empty task");
        }
    }

    if (!enqueue_bulk(tasks)) {
        throw std::runtime_error("ThreadPool is stopped");
    }
}

void ThreadPool::finish(std::size_t n) {
    if (pending.fetch_sub(n, std::memory_order_acq_rel) == n) {
        pending.notify_all();
    }
}

void ThreadPool::wait_idle() {
    if (current_pool == this) {
        throw std::logic_error(
            "ThreadPool::wait_idle cannot be called from its worker thread"
        );
    }

    std::size_t count = pending.load(std::memory_order_acquire);

    while (count != 0) {
        pending.wait(count, std::memory_order_acquire);
        count = pending.load(std::memory_order_acquire);
    }
}

void ThreadPool::shutdown() {
    stop();

    if (stopping.exchange(true, std::memory_order_acq_rel)) {
        return;
    }
    
    work_epoch.fetch_add(1, std::memory_order_seq_cst);
    work_epoch.notify_all();

    join();
}

void ThreadPool::stop() {
    global_queue.shutdown();

    for (auto& queue : local_queues) {
        queue->shutdown();
    }
}

void ThreadPool::join(){
    for (auto& worker : workers) {
        if (worker.joinable()) {
            worker.join();
        }
    }
}

std::size_t ThreadPool::get_stolen_tasks() const {
    return stolen_tasks.load(std::memory_order_relaxed);
}

void ThreadPool::reset_stolen_tasks() {
    stolen_tasks.store(0, std::memory_order_relaxed);
}

std::size_t ThreadPool::pending_tasks() const {
    return pending.load(std::memory_order_acquire);
}