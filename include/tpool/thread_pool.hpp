#ifndef THREAD_POOL_HPP
#define THREAD_POOL_HPP

#include "task_queue.hpp"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>


enum class SchedulingPolicy {
    RoundRobin,
    LeastLoaded
};


class ThreadPool {
private:
    std::vector<std::unique_ptr<TaskQueue>> queues;
    std::vector<std::thread> workers;
    std::atomic<std::size_t> waiting_workers{0};

    SchedulingPolicy scheduling_policy;

    std::atomic<std::size_t> next_queue{0};

    std::shared_mutex state_mutex;
    bool stopping = false;

    std::mutex work_mutex;
    std::condition_variable work_condition;
    bool work_stopping = false;

    void worker_loop(std::size_t worker_id);
    bool enqueue(std::move_only_function<void()> task);
    TaskQueue& select_queue();

    bool try_get_task(std::size_t worker_id, std::move_only_function<void()>& task);
    bool wait_for_task(std::size_t worker_id, std::move_only_function<void()>& task);

    void shutdown();
    void stop();
    void join();
public:
    explicit ThreadPool(std::size_t thread_count, SchedulingPolicy policy = SchedulingPolicy::RoundRobin);

    // Fire-and-forget: без future и packaged_task, самый дешёвый путь.
    // Исключение из задачи вызывающему не вернуть: воркер его залогирует.
    void post(std::move_only_function<void()> task) {
        if (!task) {
            throw std::invalid_argument("ThreadPool::post: empty task");
        }

        if (!enqueue(std::move(task))) {
            throw std::runtime_error("ThreadPool is stopped");
        }
    }

    template <typename Function, typename... Args>
    [[nodiscard]] auto submit(Function&& function, Args&&... args)
        -> std::future<std::invoke_result_t<
            std::decay_t<Function>&&, 
            std::decay_t<Args>&&...
        >>
    {
        using Result = std::invoke_result_t<
            std::decay_t<Function>&&, 
            std::decay_t<Args>&&...
        >;

        std::packaged_task<Result()> task(
            [fn = std::forward<Function>(function),
            ...args = std::forward<Args>(args)]() mutable {
                return std::invoke(std::move(fn), std::move(args)...);
            }
        );

        std::future<Result> result = task.get_future();

        post([task = std::move(task)]() mutable {
            task();
        });

        return result;
    }


    ~ThreadPool();
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;
};

#endif