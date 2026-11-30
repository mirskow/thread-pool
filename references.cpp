#include <iostream>

void add_tasks(int& task_count, int increment) {
    task_count += increment;
}

int main() {
    auto task_count{10};
    int* task_count_ptr{&task_count};

    *task_count_ptr = 20;

    int& reference_task_count = task_count;

    add_tasks(reference_task_count, 5);

    std::cout << "Task count: " << task_count << '\n';

    return 0;
}