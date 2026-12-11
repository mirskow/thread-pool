BUILD_DIR := build
CMAKE := cmake
BENCHMARK := $(BUILD_DIR)/benchmarks/thread_pool_benchmarks

.PHONY: all configure build test benchmark clean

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

clean:
	$(CMAKE) -E rm -rf $(BUILD_DIR)
