CXX ?= clang++
CXXFLAGS ?= -std=c++20 -O2 -g -Wall -Wextra -fno-exceptions -fno-rtti -Iinclude
LDFLAGS ?= -luring
GTEST_CFLAGS := $(shell pkgconf gtest --cflags 2>/dev/null)
GTEST_LIBS := $(shell pkgconf gtest --libs 2>/dev/null)

SRCS = src/arena.cpp src/utf8.cpp src/json.cpp src/state.cpp src/store.cpp src/messages.cpp src/invariants.cpp src/server.cpp
LIB_SRCS = src/arena.cpp src/utf8.cpp src/json.cpp src/state.cpp src/store.cpp src/messages.cpp src/invariants.cpp
OBJS = $(SRCS:src/%.cpp=build/%.o)
LIB_OBJS = $(LIB_SRCS:src/%.cpp=build/%.o)

.PHONY: all test clean oracle-deps

all: build/textdoc-server build/test_textdoc

build:
	mkdir -p build

build/%.o: src/%.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/textdoc-server: $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $@ $(LDFLAGS)

build/test_textdoc: $(LIB_OBJS) test/test_textdoc.cpp test/test_main.cpp | build
	$(CXX) $(CXXFLAGS) $(GTEST_CFLAGS) $(LIB_OBJS) test/test_textdoc.cpp test/test_main.cpp -o $@ $(GTEST_LIBS) -lgtest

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

clean:
	rm -rf build
