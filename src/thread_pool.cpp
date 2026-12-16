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

    queues.reserve(thread_count);
    workers.reserve(thread_count);

    for (std::size_t i = 0; i < thread_count; ++i) {
        queues.push_back(std::make_unique<TaskQueue>());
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

    while (true) {
        std::move_only_function<void()> task;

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

        if (pending.fetch_sub(1, std::memory_order_acq_rel) == 1) {
            pending.notify_all();
        }
    }

    current_pool = nullptr;
}

bool ThreadPool::wait_for_task(
    std::size_t worker_id,
    std::move_only_function<void()>& task
) {
    while (true) {
        if (try_get_task(worker_id, task)) {
            return true;
        }

        if (stopping.load(std::memory_order_acquire)) {
            return try_get_task(worker_id, task);
        }

        const std::size_t epoch = work_epoch.load(std::memory_order_acquire);

        if (try_get_task(worker_id, task)) {
            return true;
        }

        if (stopping.load(std::memory_order_acquire)) {
            return try_get_task(worker_id, task);
        }

        work_epoch.wait(epoch, std::memory_order_acquire);
    }
}

bool ThreadPool::try_get_task(std::size_t worker_id, std::move_only_function<void()>& task) {
    if (++tick % kInjectionCheckInterval == 0) {
        if (injection_queue.try_pop_fifo(task)) {
            return true;
        }
    }

    if (queues[worker_id]->try_pop_local(task)) {
        return true;
    }

    if (injection_queue.try_pop_fifo(task)) {
        return true;
    }


    if (queues.size() <= 1) {
        return false;
    }

    const std::size_t victim_count = queues.size() - 1;
    const std::size_t start = next_random() % victim_count;

    for (std::size_t i = 0; i < victim_count; ++i) {
        const std::size_t index = (start + i) % victim_count;
        const std::size_t victim = index >= worker_id ? index + 1 : index;

        if (queues[victim]->try_pop_fifo(task)) {
            stolen_tasks.fetch_add(1, std::memory_order_relaxed);
            return true;
        }
    }

    return false;
}

bool ThreadPool::enqueue(std::move_only_function<void()> task) {
    if (!task || stopping.load(std::memory_order_acquire)) {
        return false;
    }

    TaskQueue* target_queue = &injection_queue;

    if (current_pool == this) {
        target_queue = queues[current_worker_id].get();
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

    work_epoch.fetch_add(1, std::memory_order_release);
    work_epoch.notify_one();

    return true;
}

void ThreadPool::wait_idle() {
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
    
    work_epoch.fetch_add(1, std::memory_order_release);
    work_epoch.notify_all();

    join();
}

void ThreadPool::stop() {
    injection_queue.shutdown();

    for (auto& queue : queues) {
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