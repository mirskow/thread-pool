find_package(GTest REQUIRED)

add_executable(thread_pool_tests
    thread_pool_tests.cpp
    task_queue_tests.cpp
)

target_compile_definitions(thread_pool_tests PRIVATE THREAD_POOL_TESTING)

target_link_libraries(thread_pool_tests
    PRIVATE
        thread_pool
        GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(thread_pool_tests)