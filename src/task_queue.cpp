#include "tpool/task_queue.hpp"

#include <utility>
#include <mutex>

bool TaskQueue::push(std::move_only_function<void()> task) {
    if (!task || stopping) {
        return false;
    }

    std::lock_guard<std::mutex> lock{queue_mutex};

    if (stopping) {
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

std::size_t TaskQueue::size() const {
    std::lock_guard<std::mutex> lock{queue_mutex};
    return tasks.size();
}

bool TaskQueue::empty() const {
    std::lock_guard<std::mutex> lock{queue_mutex};
    return tasks.empty();
}