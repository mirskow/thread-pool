#include "./include/tpool/thread_pool.hpp"

#include <atomic>
#include <iostream>

int main() {
    constexpr int task_count = 1000;

    std::atomic<int> counter{0};

    {
        ThreadPool pool{4};

        for (int i = 0; i < task_count; ++i) {
            bool accepted = pool.enqueue([&counter] {
                counter.fetch_add(1);
            });

            if (!accepted) {
                std::cerr << "Failed to enqueue task\n";
                return 1;
            }
        }
    }

    std::cout << "Completed tasks: " << counter.load() << '\n';

    if (counter.load() != task_count) {
        std::cerr << "Test failed\n";
        return 1;
    }

    std::cout << "Test passed\n";

    return 0;
}