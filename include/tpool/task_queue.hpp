#ifndef TASK_QUEUE_HPP
#define TASK_QUEUE_HPP

#include <cstddef>
#include <functional>
#include <deque>
#include <mutex>

class TaskQueue {
private:
    std::deque<std::move_only_function<void()>> tasks;
    mutable std::mutex queue_mutex;
    bool stopping = false;

public:
    bool push(std::move_only_function<void()> task);
    
    bool try_pop_local(std::move_only_function<void()>& task);
    bool try_pop_fifo(std::move_only_function<void()>& task);
    
    void shutdown();
    std::size_t size() const;
    bool empty() const;
};

#endif