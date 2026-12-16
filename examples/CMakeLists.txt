add_executable(million_tasks million_tasks.cpp)

target_link_libraries(million_tasks
    PRIVATE
        thread_pool
)