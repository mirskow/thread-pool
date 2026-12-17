
#include <benchmark/benchmark.h>

#include "tpool/thread_pool.hpp"

#include <atomic>
#include <barrier>
#include <cstdint>
#include <future>
#include <thread>
#include <vector>

// Полезная работа, которую выполняет каждая задача.
static std::uint64_t cpu_work(
    std::uint64_t value,
    int iterations
) {
    for (int i = 0; i < iterations; ++i) {
        value = value * 1664525ULL + 1013904223ULL;
    }

    return value;
}

// Последовательное выполнение.
static void BM_Sequential(benchmark::State& state) {
    constexpr int task_count = 100;
    constexpr int work_iterations = 100'000;

    for (auto _ : state) {
        std::uint64_t result = 0;

        for (int i = 0; i < task_count; ++i) {
            result += cpu_work(i, work_iterations);
        }

        benchmark::DoNotOptimize(static_cast<std::uint64_t>(result));
    }

    state.SetItemsProcessed(state.iterations() * task_count);
}

// Выполнение через ThreadPool.
static void BM_ThreadPool(benchmark::State& state) {
    constexpr int task_count = 100;
    constexpr int work_iterations = 100'000;

    ThreadPool pool(state.range(0));

    for (auto _ : state) {
        std::vector<std::future<std::uint64_t>> futures;
        futures.reserve(task_count);

        for (int i = 0; i < task_count; ++i) {
            futures.push_back(pool.submit([i] {
                return cpu_work(i, work_iterations);
            }));
        }

        std::uint64_t result = 0;

        for (auto& future : futures) {
            result += future.get();
        }

        benchmark::DoNotOptimize(static_cast<std::uint64_t>(result));
    }

    state.SetItemsProcessed(state.iterations() * task_count);
}

// Конкурентная отправка задач несколькими producer-потоками.
static void BM_ThreadPool_ConcurrentSubmit(benchmark::State& state) {
    constexpr int tasks_per_producer = 1000;
    constexpr int worker_count = 4;

    const int producer_count = static_cast<int>(state.range(0));

    ThreadPool pool(worker_count);

    for (auto _ : state) {
        state.PauseTiming();

        std::barrier start_barrier(producer_count + 1);

        std::vector<std::thread> producers;
        producers.reserve(producer_count);

        for (int i = 0; i < producer_count; ++i) {
            producers.emplace_back([&pool, &start_barrier] {
                std::vector<std::future<std::uint64_t>> futures;
                futures.reserve(tasks_per_producer);

                start_barrier.arrive_and_wait();

                for (int j = 0; j < tasks_per_producer; ++j) {
                    futures.push_back(pool.submit([j] {
                        return cpu_work(j, 1000);
                    }));
                }

                for (auto& future : futures) {
                    future.get();
                }
            });
        }

        state.ResumeTiming();

        start_barrier.arrive_and_wait();

        for (auto& producer : producers) {
            producer.join();
        }
    }

    state.SetItemsProcessed(
        state.iterations() * producer_count * tasks_per_producer
    );
}

// Измерение только скорости отправки задач.
// Ожидание выполнения исключено из измеряемого времени.
static void BM_ThreadPool_SubmitOnly(benchmark::State& state) {
    constexpr int tasks_per_producer = 1000;
    constexpr int worker_count = 4;

    const int producer_count = static_cast<int>(state.range(0));

    ThreadPool pool(worker_count);

    for (auto _ : state) {
        state.PauseTiming();

        std::barrier start_barrier(producer_count + 1);

        std::vector<std::thread> producers;
        producers.reserve(producer_count);

        std::vector<std::vector<std::future<void>>> futures(producer_count);

        for (auto& producer_futures : futures) {
            producer_futures.reserve(tasks_per_producer);
        }

        for (int i = 0; i < producer_count; ++i) {
            producers.emplace_back([&pool, &start_barrier, &futures, i] {
                start_barrier.arrive_and_wait();

                for (int j = 0; j < tasks_per_producer; ++j) {
                    futures[i].push_back(pool.submit([] {}));
                }
            });
        }

        state.ResumeTiming();

        start_barrier.arrive_and_wait();

        for (auto& producer : producers) {
            producer.join();
        }

        state.PauseTiming();

        for (auto& producer_futures : futures) {
            for (auto& future : producer_futures) {
                future.get();
            }
        }

        state.ResumeTiming();
    }

    state.SetItemsProcessed(
        state.iterations() * producer_count * tasks_per_producer
    );
}

// Fork-Join: parent-задачи создают дочерние задачи.
// Worker-потоки могут забирать дочерние задачи через work stealing.
static void BM_ThreadPool_ForkJoin(benchmark::State& state) {
    constexpr int worker_count = 4;
    constexpr int parent_count = 4;
    constexpr int children_per_parent = 250;
    constexpr int work_iterations = 1000;

    constexpr int total_children =
        parent_count * children_per_parent;

    constexpr int total_tasks =
        parent_count + total_children;

    ThreadPool pool(worker_count);
    std::atomic<int> remaining{0};

    std::uint64_t total_stolen = 0;

    for (auto _ : state) {
        pool.reset_stolen_tasks();

        remaining.store(total_tasks, std::memory_order_relaxed);

        for (int i = 0; i < parent_count; ++i) {
            pool.post([&pool, &remaining] {
                for (int j = 0; j < children_per_parent; ++j) {
                    pool.post([&remaining, j] {
                        const auto result = cpu_work(j, work_iterations);
                        benchmark::DoNotOptimize(static_cast<std::uint64_t>(result));

                        if (remaining.fetch_sub(
                                1,
                                std::memory_order_acq_rel
                            ) == 1) {
                            remaining.notify_one();
                        }
                    });
                }

                if (remaining.fetch_sub(
                        1,
                        std::memory_order_acq_rel
                    ) == 1) {
                    remaining.notify_one();
                }
            });
        }

        int count = remaining.load(std::memory_order_acquire);

        while (count != 0) {
            remaining.wait(count, std::memory_order_acquire);
            count = remaining.load(std::memory_order_acquire);
        }

        total_stolen += pool.get_stolen_tasks();
    }

    state.counters["StolenTasks"] =
        static_cast<double>(total_stolen) / state.iterations();

    state.SetItemsProcessed(
        state.iterations() * total_tasks
    );
}

BENCHMARK(BM_Sequential)
    ->UseRealTime();

BENCHMARK(BM_ThreadPool)
    ->Arg(1)
    ->Arg(2)
    ->Arg(4)
    ->Arg(8)
    ->UseRealTime();

BENCHMARK(BM_ThreadPool_ConcurrentSubmit)
    ->Arg(1)
    ->Arg(2)
    ->Arg(4)
    ->Arg(8)
    ->UseRealTime();

BENCHMARK(BM_ThreadPool_SubmitOnly)
    ->Arg(1)
    ->Arg(2)
    ->Arg(4)
    ->Arg(8)
    ->UseRealTime();

BENCHMARK(BM_ThreadPool_ForkJoin)
    ->UseRealTime();
