CXX ?= clang++
CXXFLAGS ?= -std=c++20 -O2 -g -Wall -Wextra -fno-exceptions -fno-rtti -Iinclude
LDFLAGS ?= -luring

SRCS = src/arena.cpp src/utf8.cpp src/json.cpp src/store.cpp src/server.cpp
OBJS = $(SRCS:src/%.cpp=build/%.o)

.PHONY: all test clean oracle-deps

all: build/textdoc-server

build:
	mkdir -p build

build/%.o: src/%.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/textdoc-server: $(OBJS)
	$(CXX) $(CXXFLAGS) $(OBJS) -o $@ $(LDFLAGS)

oracle-deps:
	cd oracle && npm install --omit=dev

test: all oracle-deps
	node harness/client.mjs --server oracle
	node harness/client.mjs --server textdoc
	node harness/client.mjs --compare

clean:
	rm -rf build
