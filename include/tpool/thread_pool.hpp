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

using Task = std::move_only_function<void()>;

class ThreadPool {
private:
    static constexpr std::uint32_t kInjectionCheckInterval = 61;
    static constexpr std::size_t kMaxBatch = 64;

    TaskQueue global_queue;

    std::vector<std::unique_ptr<TaskQueue>> local_queues;
    std::vector<std::thread> workers;

    alignas(64) std::atomic<bool> stopping{false};
    alignas(64) std::atomic<std::size_t> stolen_tasks{0};
    alignas(64) std::atomic<std::size_t> pending{0};
    alignas(64) std::atomic<std::size_t> work_epoch{0};
    alignas(64) std::atomic<std::size_t> sleepers{0};

    void worker_loop(std::size_t worker_id);
    bool enqueue(Task task);
    bool enqueue_bulk(std::vector<Task>& tasks);

    bool try_get_task(std::size_t worker_id, Task& task);
    bool wait_for_task(std::size_t worker_id, Task& task);

    std::size_t take_batch(TaskQueue& src, std::size_t worker_id, Task& task, std::size_t divisor);

    void signal_work(std::size_t count = 1);
    void finish(std::size_t n);

    void shutdown();
    void stop();
    void join();
public:
    explicit ThreadPool(std::size_t thread_count);
    ~ThreadPool();
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;
    
    void wait_idle();
    void post(Task task);
    void post_bulk(std::vector<Task> tasks);

    std::size_t get_stolen_tasks() const;
    void reset_stolen_tasks();
    std::size_t pending_tasks() const;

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
};

#endif