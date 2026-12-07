# thread-pool

A simple thread pool implementation in C++20.

The project implements a fixed-size thread pool that executes submitted tasks using a set of worker threads and a shared task queue.

## requirements

- C++20 compatible compiler,
- CMake 3.16 or newer,
- CMake-compatible installation of Google Test,
- Google Benchmark (required to build benchmarks)

## Build

Clone the repository:

```bash
git clone https://github.com/mirskov/thread-pool.git
cd thread-pool
```

Configure and build:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

## Tests

Build the project and run the tests:

```bash
ctest --test-dir build --output-on-failure
```

## Benchmarks

The project uses Google Benchmark to measure task execution performance.

Build and run benchmarks:

```bash
./build/benchmarks/thread_pool_benchmarks \
    --benchmark_repetitions=10 \
    --benchmark_report_aggregates_only=true
```