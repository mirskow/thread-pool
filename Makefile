BUILD_DIR := build
CMAKE := cmake
BENCHMARK := $(BUILD_DIR)/benchmarks/thread_pool_benchmarks
EXAMPLE := $(BUILD_DIR)/examples/million_tasks

.PHONY: all configure build test benchmark example tsan asan clean

all: build test

configure:
	$(CMAKE) -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=Release

build: configure
	$(CMAKE) --build $(BUILD_DIR) -j

test: build
	ctest --test-dir $(BUILD_DIR) --output-on-failure

benchmark: build
	$(BENCHMARK) --benchmark_repetitions=10 \
		--benchmark_report_aggregates_only=true

example: build
	$(EXAMPLE)

tsan:
	$(CMAKE) -S . -B build-tsan -DCMAKE_BUILD_TYPE=RelWithDebInfo -DSANITIZE_THREAD=ON -DBUILD_BENCHMARKS=OFF
	$(CMAKE) --build build-tsan -j
	ctest --test-dir build-tsan --output-on-failure

asan:
	$(CMAKE) -S . -B build-asan -DCMAKE_BUILD_TYPE=RelWithDebInfo -DSANITIZE_ADDRESS=ON -DBUILD_BENCHMARKS=OFF
	$(CMAKE) --build build-asan -j
	ctest --test-dir build-asan --output-on-failure

clean:
	$(CMAKE) -E rm -rf $(BUILD_DIR) build-tsan build-asan
