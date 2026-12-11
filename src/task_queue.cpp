#include "tpool/task_queue.hpp"

#include <utility>
#include <mutex>

bool TaskQueue::push(std::function<void()> task) {
    {
        std::lock_guard<std::mutex> lock{queue_mutex};

        if (stopping) {
            return false;
        }

        tasks.push(std::move(task));
    }

    condition.notify_one();

    return true;
}

bool TaskQueue::wait_and_pop(std::function<void()>& task) {
    std::unique_lock<std::mutex> lock{this->queue_mutex};

    condition.wait(lock, [this] {
        return stopping || !tasks.empty();
    });

    if (stopping && tasks.empty()) {
        return false;
    }

    task = std::move(tasks.front());
    tasks.pop();

    return true;
}

bool TaskQueue::try_pop(std::function<void()>& task) {
    std::lock_guard<std::mutex> lock{queue_mutex};

    if (tasks.empty()) {
        return false;
    }

    task = std::move(tasks.front());
    tasks.pop();

    return true;
}
    
void TaskQueue::shutdown() {
    {
        std::lock_guard<std::mutex> lock{queue_mutex};
        stopping = true;
    }

    condition.notify_all();
}

std::size_t TaskQueue::size() const {
    std::lock_guard<std::mutex> lock{queue_mutex};
    return tasks.size();
}

bool TaskQueue::empty() const {
    std::lock_guard<std::mutex> lock{queue_mutex};
    return tasks.empty();
}