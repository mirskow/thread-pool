#ifndef THREAD_POOL_HPP
#define THREAD_POOL_HPP

#include "tpool/task_queue.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <future>
#include <memory>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>


class ThreadPool {
private:
    static constexpr std::uint32_t kInjectionCheckInterval = 8;

    TaskQueue injection_queue;

    std::vector<std::unique_ptr<TaskQueue>> queues;
    std::vector<std::thread> workers;

    std::atomic<std::size_t> stolen_tasks{0};
    std::atomic<std::size_t> pending{0};

    std::atomic<bool> stopping{false};
    std::atomic<std::size_t> work_epoch{0};

    void worker_loop(std::size_t worker_id);
    bool enqueue(std::move_only_function<void()> task);

    bool try_get_task(std::size_t worker_id, std::move_only_function<void()>& task);
    bool wait_for_task(std::size_t worker_id, std::move_only_function<void()>& task);

    void shutdown();
    void stop();
    void join();
public:
    void wait_idle();

    std::size_t get_stolen_tasks() const {
        return stolen_tasks.load(std::memory_order_relaxed);
    }

    void reset_stolen_tasks() {
        stolen_tasks.store(0, std::memory_order_relaxed);
    }

    explicit ThreadPool(std::size_t thread_count);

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