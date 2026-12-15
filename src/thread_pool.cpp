#include "tpool/thread_pool.hpp"

#include <stdexcept>
#include <utility>
#include <iostream>
#include <algorithm>

ThreadPool::ThreadPool(std::size_t thread_count, SchedulingPolicy policy) 
    : scheduling_policy(policy)
{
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
    while (true) {
        std::move_only_function<void()> task;

        if (!wait_for_task(worker_id, task)) {
            return;
        }

        try {
            task();
        } catch (const std::exception& e) {
            std::cerr << "Task execution failed: " << e.what() << '\n';
        } catch (...) {
            std::cerr << "Task execution failed: unknown exception\n";
        }
    }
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
            return false;
        }

        const std::size_t epoch = work_epoch.load(std::memory_order_acquire);

        if (try_get_task(worker_id, task)) {
            return true;
        }

        if (stopping.load(std::memory_order_acquire)) {
            return false;
        }

        work_epoch.wait(epoch, std::memory_order_acquire);
    }
}

bool ThreadPool::try_get_task(std::size_t worker_id, std::move_only_function<void()>& task) {
    if (queues[worker_id]->try_pop(task)) {
        return true;
    }

    for (std::size_t i = 1; i < queues.size(); ++i) {
        const std::size_t queue_index =
            (worker_id + i) % queues.size();

        if (queues[queue_index]->try_steal(task)) {
            return true;
        }
    }

    return false;
}

bool ThreadPool::enqueue(std::move_only_function<void()> task) {
    if (!task || stopping.load(std::memory_order_acquire)) {
        return false;
    }

    if (!select_queue().push(std::move(task))) {
        return false;
    }

    work_epoch.fetch_add(1, std::memory_order_release);
    work_epoch.notify_one();

    return true;
}

TaskQueue& ThreadPool::select_queue() {
    const std::size_t queue_index = next_queue.fetch_add(1, std::memory_order_relaxed);
    std::size_t selected_queue = queue_index % queues.size();

    switch (scheduling_policy) {
        case SchedulingPolicy::RoundRobin: {
            // O(1)
            break;
        }

        case SchedulingPolicy::LeastLoaded: {
            // O(N)
            std::size_t min_size = queues[selected_queue]->size();

            for (std::size_t i = 1; i < queues.size(); ++i) {
                const std::size_t index = (queue_index + i) % queues.size();
                const std::size_t queue_size = queues[index]->size();

                if (queue_size < min_size) {
                    min_size = queue_size;
                    selected_queue = index;
                }
            }

            break;
        }
    }

    return *queues[selected_queue];
}

void ThreadPool::shutdown() {
    stop();

    stopping.exchange(true, std::memory_order_acq_rel);
    
    work_epoch.fetch_add(1, std::memory_order_release);
    work_epoch.notify_all();

    join();
}

void ThreadPool::stop() {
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