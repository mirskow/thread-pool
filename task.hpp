#ifndef TASK_HPP
#define TASK_HPP

#include <string>

class Task {
private:
    int id;
    std::string name;

public:
    Task(int id, const std::string& name);

    void print() const;

    ~Task();
};

#endif