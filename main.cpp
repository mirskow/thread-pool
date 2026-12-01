#include <iostream>
#include "task_queue.hpp"

double calculate_task_per_thread(int thread_count, int task_count) {
    return static_cast<double>(task_count) / thread_count;
}

bool is_overloaded(int thread_count, int task_count) {
    return task_count > thread_count;
}

int main() {
    const int max_threads{8};
    auto task_count = 10;

    std::cout << "Max threads: " << max_threads << '\n';
    std::cout << "Task count: " << task_count << '\n';
    std::cout << "Task per thread: " << calculate_task_per_thread(max_threads, task_count) << '\n';

    std::cout << "Queue overloaded: " << std::boolalpha << is_overloaded(max_threads, task_count) << '\n';

    TaskQueue queue;

    queue.push([](){
        std::cout << "Task 1\n";
    });

    queue.push([](){
        std::cout << "Task 2\n";
    });

    queue.push([]() {
        std::cout << "Task 3\n";
    });

    queue.execute_all();
    
    return 0;
}