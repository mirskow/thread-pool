cmake_minimum_required(VERSION 3.20)
project(thread_pool LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_library(thread_pool
    src/thread_pool.cpp
    src/task_queue.cpp
)

target_include_directories(thread_pool
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(thread_pool
    PUBLIC
        Threads::Threads
)

enable_testing()
add_subdirectory(tests)

target_compile_options(thread_pool PRIVATE
    -fsanitize=thread
    -g
    -O1
)

target_link_options(thread_pool PRIVATE
    -fsanitize=thread
)

target_compile_options(thread_pool_tests PRIVATE
    -fsanitize=thread
    -g
    -O1
)

target_link_options(thread_pool_tests PRIVATE
    -fsanitize=thread
)