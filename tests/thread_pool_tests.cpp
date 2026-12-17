
#include <gtest/gtest.h>

#include "tpool/thread_pool.hpp"

#include <thread>
#include <atomic>
#include <chrono>
#include <future>
#include <stdexcept>
#include <vector>
#include <condition_variable>
#include <unordered_set>
#include <functional>
#include <memory>
#include <mutex>

TEST(ThreadPoolTests, RejectsZeroWorkers) {
    EXPECT_THROW(
        ThreadPool pool(0),
        std::invalid_argument
    );
}

// 1. Проверяем, что задача выполняется.
TEST(ThreadPoolTests, ExecuteTask) {
    ThreadPool pool(2);

    std::atomic<bool> executed = false;

    auto future = pool.submit([&executed] {
        executed = true;
    });

    future.get();

    EXPECT_TRUE(executed.load());
}

// 2. Проверяем возврат результата задачи.
TEST(ThreadPoolTests, SubmitReturnsResult) {
    ThreadPool pool(2);

    auto future = pool.submit([] {
        return 42;
    });

    EXPECT_EQ(future.get(), 42);
}

// 3. Проверяем передачу исключения через future.
TEST(ThreadPoolTests, PropagateException) {
    ThreadPool pool(2);

    auto future = pool.submit([] {
        throw std::runtime_error("Task failed");
    });

    EXPECT_THROW(future.get(), std::runtime_error);
}

// 4. Проверяем, что worker продолжает работать после исключения.
TEST(ThreadPoolTests, ContinueAfterException) {
    ThreadPool pool(1);

    auto failed_task = pool.submit([] {
        throw std::runtime_error("Task failed");
    });

    EXPECT_THROW(failed_task.get(), std::runtime_error);

    auto successful_task = pool.submit([] {
        return 42;
    });

    EXPECT_EQ(successful_task.get(), 42);
}

// 5. Проверяем выполнение нескольких задач.
TEST(ThreadPoolTests, ExecuteMultipleTasks) {
    constexpr int task_count = 100;

    ThreadPool pool(4);

    std::atomic<int> counter = 0;
    std::vector<std::future<void>> futures;

    for (int i = 0; i < task_count; ++i) {
        futures.push_back(pool.submit([&counter] {
            counter.fetch_add(1);
        }));
    }

    for (auto& future : futures) {
        future.get();
    }

    EXPECT_EQ(counter.load(), task_count);
}

// 6. Проверяем, что задачи действительно выполняются конкурентно.
TEST(ThreadPoolTests, ExecuteTasksConcurrently) {
    ThreadPool pool(2);

    std::promise<void> first_started;
    std::promise<void> second_started;

    auto first_signal = first_started.get_future();
    auto second_signal = second_started.get_future();

    auto first = pool.submit([&first_started] {
        first_started.set_value();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    });

    auto second = pool.submit([&second_started] {
        second_started.set_value();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    });

    EXPECT_EQ(
        first_signal.wait_for(std::chrono::seconds(2)),
        std::future_status::ready
    );

    EXPECT_EQ(
        second_signal.wait_for(std::chrono::seconds(2)),
        std::future_status::ready
    );

    first.get();
    second.get();
}

// 7. Проверяем graceful shutdown:
// уже поставленные задачи должны завершиться.
TEST(ThreadPoolTests, ShutdownDrainsQueue) {
    constexpr int task_count = 100;

    std::atomic<int> counter = 0;

    {
        ThreadPool pool(4);

        for (int i = 0; i < task_count; ++i) {
            pool.post([&counter] { counter.fetch_add(1); });
        }
    }

    EXPECT_EQ(counter.load(), task_count);
}

TEST(ThreadPoolTests, TasksAreDistributedAcrossWorkers) {
    constexpr std::size_t worker_count = 4;

    ThreadPool pool(worker_count);

    std::mutex mutex;
    std::condition_variable condition;

    std::vector<std::thread::id> worker_ids;

    std::promise<void> release_promise;
    std::shared_future<void> release = release_promise.get_future();

    std::vector<std::future<void>> futures;

    for (std::size_t i = 0; i < worker_count; ++i) {
        futures.push_back(pool.submit([&] {
            {
                std::lock_guard<std::mutex> lock(mutex);
                worker_ids.push_back(std::this_thread::get_id());
            }

            condition.notify_one();

            // Не даём воркеру перейти к следующей задаче,
            // пока остальные воркеры не получат свою.
            release.wait();
        }));
    }

    bool all_started;

    {
        std::unique_lock<std::mutex> lock(mutex);

        all_started = condition.wait_for(
            lock,
            std::chrono::seconds(5),
            [&] {
                return worker_ids.size() == worker_count;
            }
        );
    }

    // Разрешаем всем задачам завершиться даже при ошибке.
    release_promise.set_value();

    for (auto& future : futures) {
        future.get();
    }

    EXPECT_TRUE(all_started);

    std::unordered_set<std::thread::id> unique_worker_ids(
        worker_ids.begin(),
        worker_ids.end()
    );

    EXPECT_EQ(unique_worker_ids.size(), worker_count);
}

TEST(ThreadPoolTests, SubmitWithStdRef) {
    ThreadPool pool(4);
    int a = 0;
    pool.submit([](int& x) { ++x; }, std::ref(a)).get();
    EXPECT_EQ(a, 1);
}

TEST(ThreadPoolTests, SubmitWithArguments) {
    ThreadPool pool(4);
    auto f = pool.submit([](int x, int y) { return x + y; }, 2, 3);
    EXPECT_EQ(f.get(), 5);
}

TEST(ThreadPoolTests, SubmitWithMoveOnlyArgument) {
    ThreadPool pool(4);
    auto f = pool.submit([](std::unique_ptr<int> p) { return *p; },
                         std::make_unique<int>(7));
    EXPECT_EQ(f.get(), 7);
}

TEST(ThreadPoolTests, SubmitAcceptsMoveOnlyCallable) {
    ThreadPool pool(1);

    auto value = std::make_unique<int>(42);

    auto future = pool.submit([value = std::move(value)] {
        return *value;
    });

    EXPECT_EQ(future.get(), 42);
}

TEST(ThreadPoolTests, PostRejectsEmptyTask) {
    ThreadPool pool(1);
    EXPECT_THROW(
        pool.post(std::move_only_function<void()>{}), 
        std::invalid_argument
    );
}

TEST(ThreadPoolTests, WorkerSurvivesThrowingPostedTask) {
    ThreadPool pool(1);
    pool.post([] { throw std::runtime_error("boom"); });  // воркер залогирует в cerr
    EXPECT_EQ(pool.submit([] { return 7; }).get(), 7);
}

TEST(ThreadPoolTests, TaskCanPostTask) {
    std::promise<int> done;
    auto result = done.get_future();

    ThreadPool pool(2);

    pool.post([&pool, &done] {
        pool.post([&done] { done.set_value(42); });
    });

    ASSERT_EQ(result.wait_for(std::chrono::seconds(5)), std::future_status::ready);
    EXPECT_EQ(result.get(), 42);
}

TEST(ThreadPoolTests, PostAcceptsMoveOnlyCallable) {
    ThreadPool pool(1);

    auto value = std::make_unique<int>(42);

    std::promise<int> promise;
    auto future = promise.get_future();

    pool.post([value = std::move(value), &promise] {
        promise.set_value(*value);
    });

    EXPECT_EQ(future.get(), 42);
}

TEST(ThreadPoolTests, WorkerStealsTaskFromAnotherWorker) {
    ThreadPool pool(2);

    std::promise<std::thread::id> child_thread_promise;
    auto child_thread_future = child_thread_promise.get_future().share();

    auto parent_future = pool.submit(
        [&pool, &child_thread_promise, child_thread_future] {
            const auto parent_thread_id = std::this_thread::get_id();

            // Создаём задачу в локальной очереди текущего worker.
            pool.post([&child_thread_promise] {
                child_thread_promise.set_value(
                    std::this_thread::get_id()
                );
            });

            // Родительская задача ждёт выполнения дочерней.
            // Второй worker должен украсть её из локальной очереди.
            if (child_thread_future.wait_for(std::chrono::seconds(2))
                != std::future_status::ready) {
                return false;
            }

            return child_thread_future.get() != parent_thread_id;
        }
    );

    EXPECT_TRUE(parent_future.get());
}

TEST(ThreadPoolTests, WaitIdleWaitsForRunningTasks) {
    ThreadPool pool(2);

    std::promise<void> started;
    std::promise<void> release;

    auto release_future = release.get_future().share();

    pool.post([&started, release_future] {
        started.set_value();
        release_future.wait();
    });

    started.get_future().wait();

    auto wait_future = std::async(std::launch::async, [&pool] {
        pool.wait_idle();
    });

    EXPECT_EQ(
        wait_future.wait_for(std::chrono::milliseconds(100)),
        std::future_status::timeout
    );

    release.set_value();

    EXPECT_EQ(
        wait_future.wait_for(std::chrono::seconds(2)),
        std::future_status::ready
    );
}

TEST(ThreadPoolTests, WaitIdleWaitsForNestedTasks) {
    ThreadPool pool(2);

    std::promise<void> child_started;
    std::promise<void> release_child;

    auto release_future = release_child.get_future().share();

    pool.post([&pool, &child_started, release_future] {
        pool.post([&child_started, release_future] {
            child_started.set_value();
            release_future.wait();
        });
    });

    child_started.get_future().wait();

    auto wait_future = std::async(std::launch::async, [&pool] {
        pool.wait_idle();
    });

    EXPECT_EQ(
        wait_future.wait_for(std::chrono::milliseconds(100)),
        std::future_status::timeout
    );

    release_child.set_value();

    EXPECT_EQ(
        wait_future.wait_for(std::chrono::seconds(2)),
        std::future_status::ready
    );
}

TEST(ThreadPoolTests, WaitIdleReturnsImmediatelyWhenPoolIsEmpty) {
    ThreadPool pool(2);

    const auto start = std::chrono::steady_clock::now();

    pool.wait_idle();

    const auto elapsed = std::chrono::steady_clock::now() - start;

    EXPECT_LT(elapsed, std::chrono::seconds(1));
}

TEST(ThreadPoolTests, ExecutesMultipleNestedTasksWithBatching) {
    constexpr std::size_t child_count = 1000;

    ThreadPool pool(4);
    std::atomic<std::size_t> completed{0};

    auto parent = pool.submit([&pool, &completed] {
        for (std::size_t i = 0; i < child_count; ++i) {
            pool.post([&completed] {
                completed.fetch_add(1, std::memory_order_relaxed);
            });
        }
    });

    parent.get();
    pool.wait_idle();

    EXPECT_EQ(completed.load(std::memory_order_relaxed), child_count);
}


TEST(ThreadPoolTests, ExecutesTasksSubmittedAfterIdle) {
    constexpr std::size_t rounds = 10;
    constexpr std::size_t tasks_per_round = 100;

    ThreadPool pool(4);

    std::atomic<std::size_t> completed{0};

    for (std::size_t round = 0; round < rounds; ++round) {
        std::vector<std::future<void>> futures;
        futures.reserve(tasks_per_round);

        for (std::size_t i = 0; i < tasks_per_round; ++i) {
            futures.push_back(pool.submit([&completed] {
                completed.fetch_add(1, std::memory_order_relaxed);
            }));
        }

        for (auto& future : futures) {
            future.get();
        }

        // Убеждаемся, что пул снова полностью простаивает.
        pool.wait_idle();

        EXPECT_EQ(
            completed.load(std::memory_order_relaxed),
            (round + 1) * tasks_per_round
        );
    }
}


TEST(ThreadPoolTests, ExecutesOneMillionTasksExactlyOnce) {
    constexpr std::size_t task_count = 1'000'000;
    constexpr std::size_t worker_count = 4;

    ThreadPool pool(worker_count);

    // Для каждой задачи храним количество её выполнений.
    std::vector<std::atomic<std::size_t>> executions(task_count);

    for (auto& count : executions) {
        count.store(0, std::memory_order_relaxed);
    }

    for (std::size_t i = 0; i < task_count; ++i) {
        pool.post([&executions, i] {
            executions[i].fetch_add(1, std::memory_order_relaxed);
        });
    }

    // Ожидаем завершения всех принятых задач.
    pool.wait_idle();

    std::size_t invalid_count = 0;
    std::size_t first_invalid_index = task_count;
    std::size_t first_invalid_value = 0;

    for (std::size_t i = 0; i < task_count; ++i) {
        const std::size_t count =
            executions[i].load(std::memory_order_relaxed);

        if (count != 1) {
            if (invalid_count == 0) {
                first_invalid_index = i;
                first_invalid_value = count;
            }

            ++invalid_count;
        }
    }

    EXPECT_EQ(invalid_count, 0)
        << "Tasks not executed exactly once: " << invalid_count
        << ", first invalid task index: " << first_invalid_index
        << ", its execution count: " << first_invalid_value;
}

TEST(ThreadPoolTests, WaitIdleFromWorkerThrowsLogicError) {
    ThreadPool pool(1);

    auto result = pool.submit([&pool] {
        EXPECT_THROW(pool.wait_idle(), std::logic_error);
    });

    ASSERT_NO_THROW(result.get());

    pool.wait_idle();
}