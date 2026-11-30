#include "task.hpp"

#include <iostream>

Task::Task(int id, const std::string& name)
    : id{id}, name{name} {}

void Task::print() const {
    std::cout << id << ": " << name << '\n';
}

Task::~Task() {
    std::cout << "Task destroyed" << '\n';
}