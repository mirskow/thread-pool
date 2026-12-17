# thread-pool

A fixed-size thread pool with work stealing, written in C++23.

Worker threads sleep while there is nothing to do, wake up when tasks arrive,
and steal work from each other to stay balanced. The repository includes a demo
that schedules one million tasks, a GoogleTest suite and Google Benchmark
benchmarks.

## Features

- Fixed number of worker threads, set at construction
- Idle workers block using `std::atomic::wait`, with no busy-waiting
- Per-worker local queues with work stealing (a thief takes about half of a
  victim's queue, rounded up, at most 64 tasks)
- Global injection queue for tasks posted from outside the pool
- Batched transfers between queues to reduce mutex contention
- `post`, `post_bulk` and `submit` (returns `std::future`, supports move-only
  callables and arguments)
- `wait_idle()` waits for all pending tasks, including tasks spawned by tasks
- Graceful shutdown: the destructor finishes all already queued tasks

## Requirements

- Linux (tested on Ubuntu 26.04.1 LTS)
- GCC 12+ or Clang with libc++ 19+ (C++23)
- CMake 3.20 or newer
- GNU Make
- Google Test
- Google Benchmark

On Debian/Ubuntu:

```bash
sudo apt install build-essential cmake libgtest-dev libbenchmark-dev
```

## Build

```bash
git clone https://github.com/mirskov/thread-pool.git
cd thread-pool
make build
```

Or use CMake directly:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

## Usage

```cpp
#include "tpool/thread_pool.hpp"

#include <utility>
#include <vector>

ThreadPool pool(4);

// Fire-and-forget
pool.post([] { /* work */ });

// With a result
auto future = pool.submit([](int a, int b) { return a + b; }, 2, 3);
int sum = future.get();

// Many tasks at once (one lock acquisition for the whole batch)
std::vector<Task> batch;
for (int i = 0; i < 1000; ++i) {
    batch.emplace_back([] { /* work */ });
}
pool.post_bulk(std::move(batch));

// Wait until every task, including nested ones, has finished
pool.wait_idle();
```

| Method | Description |
|--------|-------------|
| `post(Task)` | Schedules a task. Throws `std::invalid_argument` for an empty task and `std::runtime_error` if the pool is stopping. |
| `post_bulk(std::vector<Task>)` | Schedules multiple tasks under one queue lock. Throws `std::invalid_argument` if a task is empty and `std::runtime_error` if the pool is stopping. |
| `submit(f, args...)` | Schedules `f(args...)` and returns a `std::future` with the result or the exception. |
| `wait_idle()` | Blocks until no tasks are pending. |
| `pending_tasks()` | Number of tasks that are queued or running. |
| `get_stolen_tasks()` / `reset_stolen_tasks()` | Work-stealing statistics. |

## Demo

The demo schedules 1,000,000 tasks through `post_bulk`, waits for completion,
pauses so that the workers go to sleep, then runs a second wave to show that
they wake up again.

```bash
make example        # runs build/examples/million_tasks
```

Example output:

```
Threads: 8

Wave 1:
  Tasks submitted: 1000000
  Tasks completed: 1000000
  Stolen tasks:    3537
  Execution time:  138 ms

Pool is idle, sleeping for 500 ms (workers are blocked)...

Wave 2:
  Tasks submitted: 1000000
  Tasks completed: 1000000
  Stolen tasks:    11730
  Execution time:  112 ms

Result: OK
```

While the demo is paused, the process should show close to 0% CPU in `top`:
the workers are blocked, not spinning.

## Tests

```bash
make test
```

Or directly:

```bash
ctest --test-dir build --output-on-failure
```

The suite covers task execution and results, exception propagation, concurrent
execution, work distribution and stealing, nested tasks, `wait_idle`,
graceful shutdown, move-only callables and arguments, and a check that one
million tasks each run exactly once.

## Sanitizers

```bash
make tsan   # ThreadSanitizer
make asan   # AddressSanitizer + UndefinedBehaviorSanitizer
```

Each target builds into its own directory (`build-tsan`, `build-asan`) and
runs the full test suite. TSan and ASan cannot be combined. Sanitizer builds
require GCC or Clang.

Status: all 35 tests pass under ThreadSanitizer and under
AddressSanitizer + UBSan with no reports (GCC 15.2.0,
Ubuntu 26.04.1 LTS).
The one-million-task test takes about 5 s in a Release build and 23 s under TSan.

## Benchmarks

```bash
make benchmark
```

Or directly:

```bash
./build/benchmarks/thread_pool_benchmarks \
    --benchmark_repetitions=10 \
    --benchmark_report_aggregates_only=true
```

Results on Intel Core Ultra 5 125H, 8 logical CPUs,
Ubuntu 26.04.1 LTS, GCC 15.2.0, Release build. Median of 10 repetitions, `real_time`.

| Benchmark | 1 thread | 2 threads | 4 threads | 8 threads |
|-----------|----------|-----------|-----------|-----------|
| `BM_ThreadPool` (time per iteration) | 10.79 ms | 5.21 ms | 2.76 ms | 2.73 ms |
| Speedup vs 1 thread | 1.00× | 2.07× | 3.92× | 3.96× |

The sequential baseline (`BM_Sequential`) takes 10.15 ms, so the pool on one
thread adds about 6% overhead and four threads run 3.7× faster than the baseline.

`BM_ThreadPool_ForkJoin` (nested tasks) takes 0.54 ms per iteration with about
165 tasks stolen per iteration, which shows that stealing is exercised.

## Design

### Task lookup

Each worker looks for a task in this order:

1. its own local queue (LIFO, good cache locality);
2. the global queue: a batch is taken and the remainder moves to the local queue;
3. other workers' queues, starting from a random victim (FIFO, about half).

Every 61st lookup checks the global queue first, so tasks posted from outside
cannot be starved by a busy local queue. Tasks posted from inside a worker go
to that worker's local queue.

### Sleeping and waking

When a worker finds nothing, it increments `sleepers`, reads `work_epoch`,
checks all queues once more and only then blocks on `work_epoch.wait(epoch)`.
A producer pushes the task first, then reads `sleepers`. If it is non-zero, the
producer bumps `work_epoch` and notifies. Because the worker re-checks the
queues after announcing itself, a task pushed in between is never missed.
When nobody sleeps, posting a task costs no system call.

### Completion tracking

`pending` is incremented before a task is queued and decremented after it has
run and its captured state has been destroyed. A parent task finishes after it
has posted its children, so `wait_idle()` cannot return while nested work
remains.

### Shutdown

The destructor closes all queues to new tasks, wakes every worker and joins
them. Workers exit only after a full pass over all queues finds nothing, so
every task queued before shutdown is executed.

## Notes and limitations

- `post` after shutdown has begun throws `std::runtime_error`. Tasks spawned by
  running tasks during the final drain are rejected too.
- `wait_idle()` called from a worker thread throws `std::logic_error`.
- Blocking on a future inside a task can deadlock if all workers are blocked
  this way. The pool does not run other tasks while waiting.
- Exceptions from tasks passed to `post` are logged to `std::cerr`. Exceptions
  from `submit` tasks are delivered through the future.
- Destroying the pool from one of its own workers is not supported.
- Allocation failures during worker-side queue operations are not recovered and may terminate the process.
- Task execution order is not guaranteed. Tasks transferred to a
  local queue are processed according to its LIFO policy.

## Project structure

```
include/tpool/   public headers (thread_pool.hpp, task_queue.hpp)
src/             thread pool and task queue implementation
tests/           GoogleTest suite
examples/        million_tasks demo
benchmarks/      Google Benchmark benchmarks
Makefile         shortcuts: build, test, example, benchmark, tsan, asan, clean
```

## Clean

```bash
make clean
```

## License

MIT