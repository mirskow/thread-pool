set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)

add_subdirectory(
    "${CMAKE_CURRENT_SOURCE_DIR}/../../benchmark"
    "${CMAKE_BINARY_DIR}/benchmark"
    EXCLUDE_FROM_ALL
)

add_executable(thread_pool_benchmarks
    thread_pool_benchmarks.cpp
)

target_link_libraries(thread_pool_benchmarks
    PRIVATE
        thread_pool
        benchmark::benchmark
        benchmark::benchmark_main
)
