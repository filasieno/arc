CXX ?= clang++
NODE_BYTES ?= 512
CXXFLAGS ?= -std=c++20 -O2 -g -Wall -Wextra -fno-exceptions -fno-rtti -I. -I.. -I../include -I../src -DTEXTDOC_NODE_BYTES=$(NODE_BYTES)
LDFLAGS ?= -luring
GTEST_CFLAGS := $(shell pkgconf gtest --cflags 2>/dev/null)
GTEST_LIBS := $(shell pkgconf gtest --libs 2>/dev/null)

MOD_SRCS = config.cpp page.cpp support.cpp sumtree.cpp line.cpp query.cpp check.cpp store.cpp
MOD_OBJS = $(patsubst %.cpp,build/%.o,$(MOD_SRCS))
MOD_DEBUG_OBJS = $(patsubst %.cpp,build/debug/%.o,$(MOD_SRCS))
COMMON_SRCS = ../src/arena.cpp ../src/utf8.cpp ../src/json.cpp ../src/state.cpp ../src/messages.cpp ../src/invariants.cpp
COMMON_OBJS = $(patsubst ../src/%.cpp,build/common/%.o,$(COMMON_SRCS))

.PHONY: all test clean

all: build/textdoc-server build/test_textdoc ../build/textdoc-server

build:
	mkdir -p build build/debug build/common ../build

build/%.o: %.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/debug/%.o: %.cpp | build
	$(CXX) $(CXXFLAGS) -DTEXTDOC_DEBUG_SLOW -c $< -o $@

build/common/%.o: ../src/%.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/textdoc-server: $(MOD_OBJS) $(COMMON_OBJS) ../src/server.cpp | build
	$(CXX) $(CXXFLAGS) $(MOD_OBJS) $(COMMON_OBJS) ../src/server.cpp -o $@ $(LDFLAGS)

../build/textdoc-server: build/textdoc-server
	cp build/textdoc-server ../build/textdoc-server

build/test_textdoc: $(MOD_DEBUG_OBJS) $(COMMON_OBJS) ../test/test_textdoc.cpp ../test/test_main.cpp | build
	$(CXX) $(CXXFLAGS) -DTEXTDOC_DEBUG_SLOW $(GTEST_CFLAGS) $(MOD_DEBUG_OBJS) $(COMMON_OBJS) ../test/test_textdoc.cpp ../test/test_main.cpp -o $@ $(GTEST_LIBS) -lgtest

test: all
	bash ../harness/run-gtest-isolated.sh ./build/test_textdoc
	cd .. && node harness/client.mjs --server textdoc
	cd .. && node harness/client.mjs --compare
	cd .. && node harness/data-driven.mjs
	cd .. && node harness/utf8-edge.mjs
	cd .. && node harness/fuzz-matrix.mjs

clean:
	rm -rf build
