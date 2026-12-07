find_package(benchmark REQUIRED)

add_executable(thread_pool_benchmarks
    thread_pool_benchmarks.cpp
)

target_link_libraries(thread_pool_benchmarks
    PRIVATE
        thread_pool
        benchmark::benchmark
        benchmark::benchmark_main
)