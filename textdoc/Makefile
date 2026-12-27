CXX ?= clang++
SIMDUTF_CFLAGS := $(shell pkgconf simdutf --cflags 2>/dev/null)
SIMDUTF_LIBS := $(shell pkgconf simdutf --libs 2>/dev/null)
CXXFLAGS ?= -std=c++20 -O2 -g -Wall -Wextra -fno-exceptions -fno-rtti -Iinclude -Isrc $(SIMDUTF_CFLAGS)
LDFLAGS ?= -luring $(SIMDUTF_LIBS)
GTEST_CFLAGS := $(shell pkgconf gtest --cflags 2>/dev/null)
GTEST_LIBS := $(shell pkgconf gtest --libs 2>/dev/null)
BENCH_CFLAGS := $(shell pkgconf benchmark --cflags 2>/dev/null)
BENCH_LIBS := $(shell pkgconf benchmark --libs 2>/dev/null)
BENCH_CXXFLAGS := -std=c++20 -O3 -DNDEBUG -Wall -Wextra -fno-exceptions -fno-rtti -Iinclude -Isrc $(SIMDUTF_CFLAGS)
BENCH_LIB_SRCS = src/arena.cpp src/utf8.cpp src/json.cpp src/state.cpp $(STORE_SRCS) src/messages.cpp src/invariants.cpp
BENCH_LIB_OBJS = $(patsubst src/%.cpp,build/bench/%.o,$(BENCH_LIB_SRCS))

STORE_SRCS = $(wildcard src/store/*.cpp)
SRCS = src/arena.cpp src/utf8.cpp src/json.cpp src/state.cpp $(STORE_SRCS) src/messages.cpp src/invariants.cpp src/server.cpp
LIB_SRCS = src/arena.cpp src/utf8.cpp src/json.cpp src/state.cpp $(STORE_SRCS) src/messages.cpp src/invariants.cpp
OBJS = $(patsubst src/%.cpp,build/%.o,$(SRCS))
LIB_OBJS = $(patsubst src/%.cpp,build/%.o,$(LIB_SRCS))
STORE_DEBUG_OBJS = $(patsubst src/store/%.cpp,build/store_debug/%.o,$(STORE_SRCS))

.PHONY: all test bench scenarios stress clean oracle-deps

all: build/textdoc-server build/test_textdoc

build:
	mkdir -p build

build/%.o: src/%.cpp | build
	mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/textdoc-server: $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $@ $(LDFLAGS)

build/test_textdoc: $(LIB_OBJS) $(STORE_DEBUG_OBJS) test/test_textdoc.cpp test/test_review_bugs.cpp test/test_main.cpp | build
	$(CXX) $(CXXFLAGS) -DTEXTDOC_DEBUG_SLOW $(GTEST_CFLAGS) build/arena.o build/utf8.o build/json.o build/state.o $(STORE_DEBUG_OBJS) build/messages.o build/invariants.o test/test_textdoc.cpp test/test_review_bugs.cpp test/test_main.cpp -o $@ $(GTEST_LIBS) -lgtest $(SIMDUTF_LIBS)

build/store_debug/%.o: src/store/%.cpp | build
	mkdir -p build/store_debug
	$(CXX) $(CXXFLAGS) -DTEXTDOC_DEBUG_SLOW -c $< -o $@

build/bench/%.o: src/%.cpp | build
	mkdir -p $(dir $@)
	$(CXX) $(BENCH_CXXFLAGS) -c $< -o $@

build/bench_textdoc: $(BENCH_LIB_OBJS) bench/bench_textdoc.cpp | build
	$(CXX) $(BENCH_CXXFLAGS) $(BENCH_CFLAGS) $(BENCH_LIB_OBJS) bench/bench_textdoc.cpp -o $@ $(BENCH_LIBS) -lbenchmark -lpthread $(SIMDUTF_LIBS)

build/bench_scenario: $(BENCH_LIB_OBJS) bench/bench_scenario.cpp | build
	$(CXX) $(BENCH_CXXFLAGS) $(BENCH_LIB_OBJS) bench/bench_scenario.cpp -o $@ $(SIMDUTF_LIBS)

build/bench_stress: $(BENCH_LIB_OBJS) bench/bench_stress.cpp | build
	$(CXX) $(BENCH_CXXFLAGS) $(BENCH_LIB_OBJS) bench/bench_stress.cpp -o $@ $(SIMDUTF_LIBS)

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

scenarios: oracle-deps build/bench_scenario
	node --expose-gc harness/scenarios.mjs

stress: oracle-deps build/bench_stress
	node --expose-gc harness/stress.mjs

bench: oracle-deps build/bench_textdoc
	node harness/gen-bench-edits.mjs
	node harness/gen-bench-20k.mjs
	./build/bench_textdoc --benchmark_min_time=0.5s --benchmark_repetitions=5 --benchmark_report_aggregates_only=true --benchmark_filter=Thousand
	./build/bench_textdoc --benchmark_min_time=0.5s --benchmark_repetitions=5 --benchmark_report_aggregates_only=true --benchmark_filter=TwentyK
	node --expose-gc harness/bench-oracle.mjs
	node --expose-gc harness/bench-oracle.mjs bench/edits-20k-multiline-deletes.json

clean:
	rm -rf build
