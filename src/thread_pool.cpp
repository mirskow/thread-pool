#include "tpool/thread_pool.hpp"

#include <stdexcept>
#include <utility>
#include <iostream>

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
    TaskQueue& queue = *queues[worker_id];

    while (true) {
        std::function<void()> task;

        if (!queue.wait_and_pop(task)) {
            return;
        }

        if (task) {
            try {
                task();
            } catch (const std::exception& e) {
                std::cerr << "Task execution failed: " << e.what() << '\n';
            } catch (...) {
                std::cerr << "Task execution failed: unknown exception\n";
            }
        }
    }
}

bool ThreadPool::enqueue(std::function<void()> task) {
    if (!task) {
        return false;
    }

    std::lock_guard<std::mutex> lock(state_mutex);

    if (stopping) {
        return false;
    }

    const std::size_t index = next_queue % queues.size();
    ++next_queue;

    return queues[index]->push(std::move(task));
}

void ThreadPool::shutdown() {
    {
        std::lock_guard<std::mutex> lock(state_mutex);

        if (stopping) {
            return;
        }

        stopping = true;
    }
    
    stop();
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