#ifndef THREAD_POOL_HPP
#define THREAD_POOL_HPP

#include "task_queue.hpp"

#include <cstddef>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>


class ThreadPool {
private:
    std::vector<std::unique_ptr<TaskQueue>> queues;
    std::vector<std::thread> workers;

    std::size_t next_queue = 0;

    std::mutex state_mutex;
    bool stopping = false;

    void worker_loop(std::size_t worker_id);
    void shutdown();
    void stop();
    void join();
public:
    explicit ThreadPool(std::size_t thread_count);

    ~ThreadPool();

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    bool enqueue(std::function<void()> task);

    template <typename Function, typename... Args>
    auto submit(Function&& function, Args&&... args)
        -> std::future<std::invoke_result_t<Function, Args...>>
    {
        using Result = std::invoke_result_t<Function, Args...>;

        auto task = std::make_shared<std::packaged_task<Result()>>(
            [fn = std::forward<Function>(function),
            ...args = std::forward<Args>(args)]() mutable {
                return std::invoke(std::move(fn), std::move(args)...);
            }
        );

        std::future<Result> result = task->get_future();

        if (!enqueue([task] {
            (*task)();
        })) {
            throw std::runtime_error("ThreadPool is stopped");
        }

        return result;
    }
};

#endif 