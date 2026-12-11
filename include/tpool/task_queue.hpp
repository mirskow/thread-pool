#ifndef TASK_QUEUE_HPP
#define TASK_QUEUE_HPP

#include <cstddef>
#include <functional>
#include <queue>
#include <mutex>
#include <condition_variable>

class TaskQueue {
private:
    std::queue<std::function<void()>> tasks;
    mutable std::mutex queue_mutex;
    std::condition_variable condition;
    bool stopping = false;

public:
    bool push(std::function<void()> task);
    bool wait_and_pop(std::function<void()>& task);
    bool try_pop(std::function<void()>& task);
    
    void shutdown();
    std::size_t size() const;
    bool empty() const;
};

#endif