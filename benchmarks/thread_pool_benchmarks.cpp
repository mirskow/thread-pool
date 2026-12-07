
#include <benchmark/benchmark.h>

#include "tpool/thread_pool.hpp"

#include <cstdint>
#include <future>
#include <vector>

// Полезная работа, которую выполняет каждая задача
static std::uint64_t cpu_work(
    std::uint64_t value,
    int iterations
) {
    for (int i = 0; i < iterations; ++i) {
        value = value * 1664525ULL + 1013904223ULL;
    }

    return value;
}

// Последовательное выполнение
static void BM_Sequential(benchmark::State& state) {
    constexpr int task_count = 100;
    constexpr int work_iterations = 100'000;

    for (auto _ : state) {
        std::uint64_t result = 0;

        for (int i = 0; i < task_count; ++i) {
            result += cpu_work(i, work_iterations);
        }

        benchmark::DoNotOptimize(result);
    }

    state.SetItemsProcessed(state.iterations() * task_count);
}

// Выполнение через ThreadPool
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

        benchmark::DoNotOptimize(result);
    }

    state.SetItemsProcessed(state.iterations() * task_count);
}

BENCHMARK(BM_Sequential)->UseRealTime();

BENCHMARK(BM_ThreadPool)
    ->Arg(1)
    ->Arg(2)
    ->Arg(4)
    ->Arg(8)
    ->UseRealTime();
