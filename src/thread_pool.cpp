#include "tpool/thread_pool.hpp"

#include <stdexcept>
#include <utility>
#include <iostream>

ThreadPool::ThreadPool(std::size_t thread_count) {
    if (thread_count == 0) {
        throw std::invalid_argument("ThreadPool requires at least one worker");
    }

    workers.reserve(thread_count);

    try {
        for (std::size_t i = 0; i < thread_count; ++i) {
            workers.emplace_back(&ThreadPool::worker_loop, this);
        }
    } catch (...) {
        shutdown();
        throw;
    }
}

ThreadPool::~ThreadPool() {
    shutdown();
}

void ThreadPool::worker_loop() {
    while (true) {
        std::function<void()> task;

        if (!task_queue.wait_and_pop(task)) {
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

    return task_queue.push(std::move(task));
}

void ThreadPool::shutdown() {
    stop();
    join();
}

void ThreadPool::stop(){
    task_queue.shutdown();
}

void ThreadPool::join(){
    for (auto& worker : workers) {
        if (worker.joinable()) {
            worker.join();
        }
    }
}