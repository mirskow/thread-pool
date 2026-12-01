#ifndef TASK_HPP
#define TASK_HPP

#include <string>

class Task {
private:
    int id;
    std::string name;

public:
    Task(int id, const std::string& name);

    Task(const Task& other_task);

    Task(Task&& other_task) noexcept;

    void print() const;

    ~Task();
};

#endif