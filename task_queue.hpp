#ifndef TASK_QUEUE_HPP
#define TASK_QUEUE_HPP

#include <cstddef>
#include <functional>
#include <queue>

class TaskQueue {
private:
    std::queue<std::function<void()>> tasks;

public:
    void push(std::function<void()> task);
    void execute_one();
    void execute_all();

    std::size_t size() const;
    bool empty() const;
};

#endif