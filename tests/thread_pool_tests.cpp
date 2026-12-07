#include <gtest/gtest.h>

#include "tpool/thread_pool.hpp"

#include <stdexcept>

TEST(ThreadPoolTests, SubmitReturnsResult) {
    ThreadPool pool(2);

    auto future = pool.submit([] {
        return 42;
    });

    EXPECT_EQ(future.get(), 42);
}

TEST(ThreadPoolTests, PropagateException) {
    ThreadPool pool(2);

    auto future = pool.submit([] {
        throw std::runtime_error("Task failed");
    });

    EXPECT_THROW(future.get(), std::runtime_error);
}

TEST(ThreadPoolTests, ContinueAfterException) {
    ThreadPool pool(2);

    auto failed_task = pool.submit([] {
        throw std::runtime_error("Task failed");
    });

    EXPECT_THROW(failed_task.get(), std::runtime_error);

    auto successful_task = pool.submit([] {
        return 42;
    });

    EXPECT_EQ(successful_task.get(), 42);
}