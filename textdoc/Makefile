CXX ?= clang++
CXXFLAGS ?= -std=c++20 -O2 -g -Wall -Wextra -fno-exceptions -fno-rtti -Iinclude
LDFLAGS ?= -luring
GTEST_CFLAGS := $(shell pkgconf gtest --cflags 2>/dev/null)
GTEST_LIBS := $(shell pkgconf gtest --libs 2>/dev/null)
BENCH_CFLAGS := $(shell pkgconf benchmark --cflags 2>/dev/null)
BENCH_LIBS := $(shell pkgconf benchmark --libs 2>/dev/null)

SRCS = src/arena.cpp src/utf8.cpp src/json.cpp src/state.cpp src/store.cpp src/messages.cpp src/invariants.cpp src/server.cpp
LIB_SRCS = src/arena.cpp src/utf8.cpp src/json.cpp src/state.cpp src/store.cpp src/messages.cpp src/invariants.cpp
OBJS = $(SRCS:src/%.cpp=build/%.o)
LIB_OBJS = $(LIB_SRCS:src/%.cpp=build/%.o)

.PHONY: all test bench clean oracle-deps

all: build/textdoc-server build/test_textdoc

build:
	mkdir -p build

build/%.o: src/%.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/textdoc-server: $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $@ $(LDFLAGS)

build/test_textdoc: $(LIB_OBJS) test/test_textdoc.cpp test/test_main.cpp | build
	$(CXX) $(CXXFLAGS) -DTEXTDOC_DEBUG_SLOW $(GTEST_CFLAGS) build/arena.o build/utf8.o build/json.o build/state.o build/store_debug.o build/messages.o build/invariants.o test/test_textdoc.cpp test/test_main.cpp -o $@ $(GTEST_LIBS) -lgtest

build/store_debug.o: src/store.cpp | build
	$(CXX) $(CXXFLAGS) -DTEXTDOC_DEBUG_SLOW -c $< -o $@

build/bench_textdoc: $(LIB_OBJS) bench/bench_textdoc.cpp | build
	$(CXX) -std=c++20 -O2 -g -Wall -Wextra -Iinclude $(BENCH_CFLAGS) $(LIB_OBJS) bench/bench_textdoc.cpp -o $@ $(BENCH_LIBS) -lbenchmark -lpthread

oracle-deps:
	cd oracle && npm install --omit=dev

test: all oracle-deps
	./build/test_textdoc
	node harness/client.mjs --server oracle
	node harness/client.mjs --server textdoc
	node harness/client.mjs --compare
	node harness/data-driven.mjs
	node harness/utf8-edge.mjs
	node harness/fuzz-matrix.mjs

bench: all oracle-deps build/bench_textdoc
	node harness/gen-bench-edits.mjs
	node harness/gen-bench-20k.mjs
	./build/bench_textdoc --benchmark_min_time=0.5s --benchmark_repetitions=5 --benchmark_report_aggregates_only=true --benchmark_filter=Thousand
	./build/bench_textdoc --benchmark_min_time=0.5s --benchmark_repetitions=5 --benchmark_report_aggregates_only=true --benchmark_filter=TwentyK
	node harness/bench-oracle.mjs
	node --expose-gc harness/bench-oracle.mjs bench/edits-20k-multiline-deletes.json

clean:
	rm -rf build
