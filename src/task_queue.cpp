#include "../include/tpool/task_queue.hpp"

#include <utility>
#include <mutex>

bool TaskQueue::push(std::function<void()> task) {
    {
        std::lock_guard<std::mutex> lock{mutex};

        if (stopping) {
            return false;
        }

        tasks.push(std::move(task));
    }

    condition.notify_one();

    return true;
}

bool TaskQueue::wait_and_pop(std::function<void()>& task) {
    std::unique_lock<std::mutex> lock{this->mutex};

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
    
void TaskQueue::shutdown() {
    {
        std::lock_guard<std::mutex> lock{mutex};
        stopping = true;
    }

    condition.notify_all();
}