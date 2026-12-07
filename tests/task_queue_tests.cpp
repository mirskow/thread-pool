#include <gtest/gtest.h>

#include "tpool/task_queue.hpp"

#include <functional>

#include <chrono>
#include <future>
#include <thread>

// Проверяем, что push() добавляет задачу,
// а wait_and_pop() успешно извлекает её.
TEST(TaskQueueTests, PushAndPopTask) {
    TaskQueue queue;

    bool executed = false;

    std::function<void()> task = [&executed] {
        executed = true;
    };

    EXPECT_TRUE(queue.push(task));

    std::function<void()> received_task;

    EXPECT_TRUE(queue.wait_and_pop(received_task));

    ASSERT_TRUE(received_task);

    received_task();

    EXPECT_TRUE(executed);
}


// Проверяем, что wait_and_pop() ожидает появления задачи.
TEST(TaskQueueTests, WaitsForTask) {
    TaskQueue queue;

    auto future = std::async(std::launch::async, [&queue] {
        std::function<void()> task;
        return queue.wait_and_pop(task);
    });

    // Пока задача не добавлена, извлечение не должно завершиться.
    EXPECT_EQ(
        future.wait_for(std::chrono::milliseconds(100)),
        std::future_status::timeout
    );

    // Добавляем задачу — ожидающий поток должен разблокироваться.
    EXPECT_TRUE(queue.push([] {}));

    EXPECT_EQ(
        future.wait_for(std::chrono::seconds(2)),
        std::future_status::ready
    );

    EXPECT_TRUE(future.get());
}

// Остановка пустой очереди
TEST(TaskQueueTests, ShutdownWakesWaitingThread) {
    TaskQueue queue;

    auto future = std::async(std::launch::async, [&queue] {
        std::function<void()> task;
        return queue.wait_and_pop(task);
    });

    EXPECT_EQ(
        future.wait_for(std::chrono::milliseconds(100)),
        std::future_status::timeout
    );

    queue.shutdown();

    ASSERT_EQ(
        future.wait_for(std::chrono::seconds(2)),
        std::future_status::ready
    );

    EXPECT_FALSE(future.get());
}


// Обработка оставшихся задач после остановки
TEST(TaskQueueTests, ShutdownPreservesQueuedTasks) {
    TaskQueue queue;

    int executed = 0;

    queue.push([&executed] {
        ++executed;
    });

    queue.push([&executed] {
        ++executed;
    });

    queue.shutdown();

    std::function<void()> task;

    EXPECT_TRUE(queue.wait_and_pop(task));
    task();

    EXPECT_TRUE(queue.wait_and_pop(task));
    task();

    EXPECT_FALSE(queue.wait_and_pop(task));

    EXPECT_EQ(executed, 2);
}


TEST(TaskQueueTests, RejectsTasksAfterShutdown) {
    TaskQueue queue;

    queue.shutdown();

    EXPECT_FALSE(queue.push([] {}));
    EXPECT_TRUE(queue.empty());
    EXPECT_EQ(queue.size(), 0);
}