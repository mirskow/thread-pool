#include "tpool/thread_pool.hpp"

#include <chrono>
#include <iostream>
#include <thread>

int main() {
    ThreadPool pool(3);

    for (int i = 1; i <= 6; ++i) {
        pool.submit([i] {
            std::cout << "Task " << i << " started\n";

            std::this_thread::sleep_for(
                std::chrono::seconds(2)
            );

            std::cout << "Task " << i << " finished\n";
        });
    }

    std::cout << "All tasks submitted\n";
}