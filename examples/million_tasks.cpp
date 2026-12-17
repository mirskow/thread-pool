#include "tpool/thread_pool.hpp"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <iostream>
#include <thread>
#include <vector>

namespace {
    constexpr std::size_t kTaskCount = 1'000'000;
    constexpr std::size_t kChunkSize = 512;
    constexpr auto kPause = std::chrono::milliseconds(500);

    struct WaveResult {
        std::size_t completed;
        std::size_t stolen;
        std::chrono::milliseconds elapsed;
    };

    // Планирует task_count задач пачками через post_bulk и ждёт их завершения
    WaveResult run_wave(ThreadPool& pool, std::size_t task_count) {
        std::atomic<std::size_t> completed{0};

        pool.reset_stolen_tasks();

        const auto start = std::chrono::steady_clock::now();

        std::vector<Task> chunk;
        chunk.reserve(kChunkSize);

        for (std::size_t i = 0; i < task_count; ++i) {
            chunk.emplace_back([&completed] {
                completed.fetch_add(1, std::memory_order_relaxed);
            });

            if (chunk.size() == kChunkSize) {
                pool.post_bulk(std::move(chunk));
                // После move состояние вектора не определено: сбрасываем и
                // заново резервируем память
                chunk.clear();
                chunk.reserve(kChunkSize);
            }
        }

        if (!chunk.empty()) {
            pool.post_bulk(std::move(chunk));
        }

        pool.wait_idle();

        const auto end = std::chrono::steady_clock::now();

        return {
            completed.load(std::memory_order_relaxed),
            pool.get_stolen_tasks(),
            std::chrono::duration_cast<std::chrono::milliseconds>(end - start)
        };
    }

    void print_wave(const char* name, const WaveResult& r, std::size_t expected) {
        std::cout << name << ":\n"
                << "  Tasks submitted: " << expected << '\n'
                << "  Tasks completed: " << r.completed << '\n'
                << "  Stolen tasks:    " << r.stolen << '\n'
                << "  Execution time:  " << r.elapsed.count() << " ms\n";
    }

} // namespace

int main() {
    std::size_t thread_count = std::thread::hardware_concurrency();
    if (thread_count == 0) {
        thread_count = 4;
    }

    ThreadPool pool(thread_count);

    std::cout << "Threads: " << thread_count << "\n\n";

    // Волна 1: воркеры просыпаются, разбирают задачи, затем засыпают
    const WaveResult first = run_wave(pool, kTaskCount);
    print_wave("Wave 1", first, kTaskCount);

    // Пауза: очереди пусты, воркеры блокируются на work_epoch.wait()
    std::cout << "\nPool is idle, sleeping for " << kPause.count()
              << " ms (workers are blocked)...\n\n";
    std::this_thread::sleep_for(kPause);

    // Волна 2: воркеры снова снимаются с блокировки
    const WaveResult second = run_wave(pool, kTaskCount);
    print_wave("Wave 2", second, kTaskCount);

    const bool ok = first.completed == kTaskCount &&
                    second.completed == kTaskCount &&
                    pool.pending_tasks() == 0;

    std::cout << "\nResult: " << (ok ? "OK" : "FAILED") << '\n';

    return ok ? 0 : 1;
}