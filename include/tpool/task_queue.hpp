#ifndef TASK_QUEUE_HPP
#define TASK_QUEUE_HPP

#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <vector>

using Task = std::move_only_function<void()>;

class alignas(64) TaskQueue {
private:
    std::deque<Task> tasks;
    mutable std::mutex queue_mutex;
    bool stopping = false;

public:
    bool push(Task task);
    bool try_pop_local(Task& task);

    bool push_batch(std::vector<Task>& batch, std::size_t& accepted);
    void adopt_batch(std::vector<Task>& batch, std::size_t from);
    std::size_t pop_batch(std::vector<Task>& out, std::size_t max_count, std::size_t divisor);

    void shutdown();
    bool empty() const;
    std::size_t size() const;
};

#endif