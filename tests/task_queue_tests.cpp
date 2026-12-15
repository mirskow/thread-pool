
#include <gtest/gtest.h>

#include "tpool/task_queue.hpp"

#include <functional>
#include <vector>

TEST(TaskQueueTests, PushAndTryPop) {
    TaskQueue queue;
    bool executed = false;

    ASSERT_TRUE(queue.push([&executed] { executed = true; }));

    std::move_only_function<void()> received;
    ASSERT_TRUE(queue.try_pop(received));
    ASSERT_TRUE(received);

    received();
    EXPECT_TRUE(executed);
}

TEST(TaskQueueTests, TryPopOnEmptyQueueReturnsFalse) {
    TaskQueue queue;
    std::move_only_function<void()> task;

    EXPECT_FALSE(queue.try_pop(task));
    EXPECT_FALSE(task);
}

TEST(TaskQueueTests, TryStealOnEmptyQueueReturnsFalse) {
    TaskQueue queue;
    std::move_only_function<void()> task;

    EXPECT_FALSE(queue.try_steal(task));
    EXPECT_FALSE(task);
}

TEST(TaskQueueTests, PreservesLifoOrderForOwner) {
    TaskQueue queue;
    std::vector<int> order;

    for (int i = 0; i < 3; ++i) {
        ASSERT_TRUE(queue.push([&order, i] { order.push_back(i); }));
    }

    std::move_only_function<void()> task;
    while (queue.try_pop(task)) {
        task();
    }

    EXPECT_EQ(order, (std::vector<int>{2, 1, 0}));
}

TEST(TaskQueueTests, PreservesFifoOrderForStealing) {
    TaskQueue queue;
    std::vector<int> order;

    for (int i = 0; i < 3; ++i) {
        ASSERT_TRUE(queue.push([&order, i] { order.push_back(i); }));
    }

    std::move_only_function<void()> task;
    while (queue.try_steal(task)) {
        task();
    }

    EXPECT_EQ(order, (std::vector<int>{0, 1, 2}));
}

TEST(TaskQueueTests, ShutdownPreservesQueuedTasks) {
    TaskQueue queue;
    int executed = 0;

    ASSERT_TRUE(queue.push([&executed] { ++executed; }));
    ASSERT_TRUE(queue.push([&executed] { ++executed; }));

    queue.shutdown();

    std::move_only_function<void()> task;

    ASSERT_TRUE(queue.try_pop(task));
    task();

    ASSERT_TRUE(queue.try_pop(task));
    task();

    EXPECT_FALSE(queue.try_pop(task));
    EXPECT_EQ(executed, 2);
}

TEST(TaskQueueTests, RejectsTasksAfterShutdown) {
    TaskQueue queue;

    queue.shutdown();

    EXPECT_FALSE(queue.push([] {}));
    EXPECT_TRUE(queue.empty());
    EXPECT_EQ(queue.size(), 0u);
}
