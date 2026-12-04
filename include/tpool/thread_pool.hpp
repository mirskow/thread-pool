#ifndef THREAD_POOL_HPP
#define THREAD_POOL_HPP

#include "task_queue.hpp"

#include <cstddef>
#include <functional>
#include <thread>
#include <vector>

class ThreadPool {
private:
    TaskQueue task_queue;
    std::vector<std::thread> workers;

    void worker_loop();

public:
    explicit ThreadPool(std::size_t thread_count);

    ~ThreadPool();

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    bool enqueue(std::function<void()> task);
};

#endif 