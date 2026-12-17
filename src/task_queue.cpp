#include "tpool/task_queue.hpp"

#include <algorithm>
#include <mutex>
#include <utility>
#include <iterator>

bool TaskQueue::push(Task task) {
    if (!task) {
        return false;
    }

    std::lock_guard<std::mutex> lock{queue_mutex};

    if (stopping) {
        return false;
    }

    tasks.push_back(std::move(task));
    return true;
}

bool TaskQueue::push_batch(std::vector<Task>& batch, std::size_t& accepted) {
    std::lock_guard<std::mutex> lock{queue_mutex};
    accepted = 0;

    if (stopping) {
        return false;
    }

    for (auto& task : batch) {
        tasks.push_back(std::move(task));
        ++accepted;
    }

    return true;
}

void TaskQueue::adopt_batch(std::vector<Task>& batch, std::size_t from) {
    std::lock_guard<std::mutex> lock{queue_mutex};

    if (from >= batch.size()) {
        return;
    }

    tasks.insert(
        tasks.end(),
        std::make_move_iterator(batch.begin() + from),
        std::make_move_iterator(batch.end())
    );
}

std::size_t TaskQueue::pop_batch(std::vector<Task>& out, std::size_t max_count, std::size_t divisor) {
    std::lock_guard<std::mutex> lock{queue_mutex};

    if (tasks.empty()) {
        return 0;
    }

    const std::size_t d = std::max<std::size_t>(divisor, 1);
    const std::size_t share = (tasks.size() + d - 1) / d;
    const std::size_t count = std::min({max_count, share, tasks.size()});

    out.reserve(out.size() + count);

    for (std::size_t i = 0; i < count; ++i) {
        out.push_back(std::move(tasks.front()));
        tasks.pop_front();
    }

    return count;
}

bool TaskQueue::try_pop_local(Task& task) {
    std::lock_guard<std::mutex> lock{queue_mutex};

    if (tasks.empty()) {
        return false;
    }

    task = std::move(tasks.back());
    tasks.pop_back();

    return true;
}

void TaskQueue::shutdown() {
    std::lock_guard<std::mutex> lock{queue_mutex};
    stopping = true;
}

bool TaskQueue::empty() const {
    std::lock_guard<std::mutex> lock{queue_mutex};
    return tasks.empty();
}

std::size_t TaskQueue::size() const {
    std::lock_guard<std::mutex> lock{queue_mutex};
    return tasks.size();
}