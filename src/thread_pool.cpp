#include "../include/tpool/thread_pool.hpp"

#include <stdexcept>
#include <utility>

ThreadPool::ThreadPool(std::size_t thread_count) {
    if (thread_count <= 0) {
        throw std::invalid_argument("ThreadPool requires at least one worker");
    }

    workers.reserve(thread_count);

    try {
        for (std::size_t i = 0; i < thread_count; ++i) {
            workers.emplace_back(&ThreadPool::worker_loop, this);
        }
    } catch (...) {
        task_queue.shutdown();

        for (auto& worker : workers) {
            if (worker.joinable()) {
                worker.join();
            }
        }

        throw;
    }
}

ThreadPool::~ThreadPool() {
    task_queue.shutdown();

    for (auto& worker : workers) {
        if (worker.joinable()) {
            worker.join();
        }
    }
}

void ThreadPool::worker_loop() {
    while (true) {
        std::function<void()> task;

        if (!task_queue.wait_and_pop(task)) {
            return;
        }

        if (task) {
            task();
        }
    }
}

bool ThreadPool::enqueue(std::function<void()> task) {
    if (!task) {
        return false;
    }

    return task_queue.push(std::move(task));
}