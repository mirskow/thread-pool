#include "task.hpp"

#include <iostream>
#include <utility>

Task::Task(int id, const std::string& name)
    : id{id}, name{name} {}

Task::Task(const Task& other_task)
    : id{other_task.id}, name{other_task.name} {
        std::cout << "Copy constructor\n";
}

Task::Task(Task&& other_task) noexcept
    : id{other_task.id}, name{std::move(other_task.name)} {
        std::cout << "Move constructor\n";
}

void Task::print() const {
    std::cout << id << ": " << name << '\n';
}

Task::~Task() {
    std::cout << "Task destroyed" << '\n';
}