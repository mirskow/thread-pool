
#include <gtest/gtest.h>

#include "tpool/task_queue.hpp"

#include <functional>
#include <vector>

TEST(TaskQueueTests, PushAndTryPop) {
    TaskQueue queue;
    bool executed = false;

    ASSERT_TRUE(queue.push([&executed] { executed = true; }));

    std::move_only_function<void()> received;
    ASSERT_TRUE(queue.try_pop_local(received));
    ASSERT_TRUE(received);

    received();
    EXPECT_TRUE(executed);
}

TEST(TaskQueueTests, TryPopOnEmptyQueueReturnsFalse) {
    TaskQueue queue;
    std::move_only_function<void()> task;

    EXPECT_FALSE(queue.try_pop_local(task));
    EXPECT_FALSE(task);
}

TEST(TaskQueueTests, PreservesLifoOrderForOwner) {
    TaskQueue queue;
    std::vector<int> order;

    for (int i = 0; i < 3; ++i) {
        ASSERT_TRUE(queue.push([&order, i] { order.push_back(i); }));
    }

    std::move_only_function<void()> task;
    while (queue.try_pop_local(task)) {
        task();
    }

    EXPECT_EQ(order, (std::vector<int>{2, 1, 0}));
}

TEST(TaskQueueTests, ShutdownPreservesQueuedTasks) {
    TaskQueue queue;
    int executed = 0;

    ASSERT_TRUE(queue.push([&executed] { ++executed; }));
    ASSERT_TRUE(queue.push([&executed] { ++executed; }));

    queue.shutdown();

    std::move_only_function<void()> task;

    ASSERT_TRUE(queue.try_pop_local(task));
    task();

    ASSERT_TRUE(queue.try_pop_local(task));
    task();

    EXPECT_FALSE(queue.try_pop_local(task));
    EXPECT_EQ(executed, 2);
}

TEST(TaskQueueTests, RejectsTasksAfterShutdown) {
    TaskQueue queue;

    queue.shutdown();

    EXPECT_FALSE(queue.push([] {}));
    EXPECT_TRUE(queue.empty());
    EXPECT_EQ(queue.size(), 0u);
}

TEST(TaskQueueTests, PopBatchReturnsLimitedTasks) {
    TaskQueue queue;
    std::vector<Task> batch;

    for (int i = 0; i < 10; ++i) {
        ASSERT_TRUE(queue.push([] {}));
    }

    const std::size_t taken = queue.pop_batch(batch, 3, 1);

    EXPECT_EQ(taken, 3u);
    EXPECT_EQ(batch.size(), 3u);
    EXPECT_EQ(queue.size(), 7u);
}

TEST(TaskQueueTests, PopBatchRespectsDivisor) {
    TaskQueue queue;
    std::vector<Task> batch;

    for (int i = 0; i < 10; ++i) {
        ASSERT_TRUE(queue.push([] {}));
    }

    const std::size_t taken = queue.pop_batch(batch, 8, 2);

    EXPECT_EQ(taken, 5u);
    EXPECT_EQ(batch.size(), 5u);
    EXPECT_EQ(queue.size(), 5u);
}

TEST(TaskQueueTests, PreservesFifoOrder) {
    TaskQueue queue;
    std::vector<Task> batch;
    std::vector<int> order;

    for (int i = 0; i < 3; ++i) {
        ASSERT_TRUE(queue.push([&order, i] {
            order.push_back(i);
        }));
    }

    const std::size_t taken = queue.pop_batch(batch, 3, 1);

    ASSERT_EQ(taken, 3u);
    ASSERT_EQ(batch.size(), 3u);

    for (auto& task : batch) {
        ASSERT_TRUE(task);
        task();
    }

    EXPECT_EQ(order, (std::vector<int>{0, 1, 2}));
    EXPECT_TRUE(queue.empty());
}

TEST(TaskQueueTests, AdoptBatchTransfersRemainingTasks) {
    TaskQueue queue;
    std::vector<Task> batch;
    std::vector<int> order;

    for (int i = 0; i < 5; ++i) {
        batch.emplace_back([&order, i] {
            order.push_back(i);
        });
    }

    queue.adopt_batch(batch, 2);

    EXPECT_EQ(queue.size(), 3u);

    std::vector<Task> received;
    const std::size_t taken = queue.pop_batch(received, 3, 1);

    ASSERT_EQ(taken, 3u);

    for (auto& task : received) {
        ASSERT_TRUE(task);
        task();
    }

    EXPECT_EQ(order, (std::vector<int>{2, 3, 4}));
    EXPECT_TRUE(queue.empty());
}

TEST(TaskQueueTests, PopBatchOnEmptyQueueReturnsZero) {
    TaskQueue queue;
    std::vector<Task> batch;

    const std::size_t taken = queue.pop_batch(batch, 8, 2);

    EXPECT_EQ(taken, 0u);
    EXPECT_TRUE(batch.empty());
    EXPECT_TRUE(queue.empty());
}