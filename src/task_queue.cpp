#include "task_queue.hpp"

#include <utility>

void TaskQueue::push(std::function<void()> task) {
    tasks.push(std::move(task));
}

void TaskQueue::execute_one() {
    if (tasks.empty()) {
        return;
    }

    auto task = std::move(tasks.front());
    tasks.pop();

    if (task) {
        task();
    }
}

void TaskQueue::execute_all() {
    while (!tasks.empty()) {
        execute_one();
    }
}

std::size_t TaskQueue::size() const {
    return tasks.size();
}

bool TaskQueue::empty() const {
    return tasks.empty();
}