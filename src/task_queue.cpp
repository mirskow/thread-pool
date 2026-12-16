#include "tpool/task_queue.hpp"

#include <mutex>
#include <utility>

bool TaskQueue::push(std::move_only_function<void()> task) {
    std::lock_guard<std::mutex> lock{queue_mutex};

    if (!task || stopping) {
        return false;
    }

    tasks.push_back(std::move(task));
    return true;
}

bool TaskQueue::try_pop_local(std::move_only_function<void()>& task) {
    std::lock_guard<std::mutex> lock{queue_mutex};

    if (tasks.empty()) {
        return false;
    }

    task = std::move(tasks.back());
    tasks.pop_back();

    return true;
}

bool TaskQueue::try_pop_fifo(std::move_only_function<void()>& task) {
    std::lock_guard<std::mutex> lock{queue_mutex};

    if (tasks.empty()) {
        return false;
    }

    task = std::move(tasks.front());
    tasks.pop_front();

    return true;
}
    
void TaskQueue::shutdown() {
    std::lock_guard<std::mutex> lock{queue_mutex};
    stopping = true;
}