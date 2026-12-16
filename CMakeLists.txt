cmake_minimum_required(VERSION 3.20)
project(thread_pool LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(SANITIZE_THREAD  "Build with ThreadSanitizer"  OFF)
option(SANITIZE_ADDRESS "Build with AddressSanitizer" OFF)
option(BUILD_BENCHMARKS "Build benchmarks"            ON)

if(SANITIZE_THREAD AND SANITIZE_ADDRESS)
    message(FATAL_ERROR "ThreadSanitizer and AddressSanitizer cannot be combined")
endif()

add_compile_options(-Wall -Wextra -Wpedantic)

if(SANITIZE_THREAD)
    add_compile_options(-fsanitize=thread -g)
    add_link_options(-fsanitize=thread)
endif()

if(SANITIZE_ADDRESS)
    add_compile_options(-fsanitize=address -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address)
endif()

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
add_subdirectory(examples)

if(BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()