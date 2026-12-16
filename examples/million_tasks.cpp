#include "tpool/thread_pool.hpp"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <iostream>

int main() {
    constexpr std::size_t task_count = 1'000'000;
    constexpr std::size_t thread_count = 4;

    ThreadPool pool(thread_count);

    std::atomic<std::size_t> completed{0};

    const auto start = std::chrono::steady_clock::now();

    for (std::size_t i = 0; i < task_count; ++i) {
        pool.post([&completed]() {
            completed.fetch_add(1, std::memory_order_relaxed);
        });
    }

    pool.wait_idle();

    const auto end = std::chrono::steady_clock::now();

    const auto elapsed =
        std::chrono::duration_cast<std::chrono::milliseconds>(
            end - start
        );

    std::cout << "Tasks submitted: " << task_count << '\n';
    std::cout << "Tasks completed: " << completed.load() << '\n';
    std::cout << "Threads: " << thread_count << '\n';
    std::cout << "Stolen tasks: " << pool.get_stolen_tasks() << '\n';
    std::cout << "Execution time: " << elapsed.count() << " ms\n";

    return completed.load() == task_count ? 0 : 1;
}