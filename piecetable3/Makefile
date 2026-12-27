CXX ?= clang++
CXXFLAGS ?= -std=c++20 -O2 -g -Wall -Wextra -fno-exceptions -fno-rtti -Iinclude -Isrc -I../pe/include -I../pe/src
GTEST_CFLAGS := $(shell pkgconf gtest --cflags 2>/dev/null)
GTEST_LIBS := $(shell pkgconf gtest --libs 2>/dev/null)

PE_SRCS = ../pe/src/ecs/arena.cpp ../pe/src/mem.cpp
LIB_SRCS = src/state.cpp src/store.cpp src/text_rec.cpp $(PE_SRCS)
LIB_OBJS = $(patsubst src/%.cpp,build/%.o,$(filter src/%.cpp,$(LIB_SRCS))) build/ecs_arena.o build/pe_mem.o

.PHONY: all test clean

all: build/test_piecetable3

build:
	mkdir -p build

build/%.o: src/%.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/ecs_arena.o: ../pe/src/ecs/arena.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/pe_mem.o: ../pe/src/mem.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/test_piecetable3: $(LIB_OBJS) test/test_store.cpp test/test_main.cpp | build
	$(CXX) $(CXXFLAGS) $(GTEST_CFLAGS) $(LIB_OBJS) test/test_store.cpp test/test_main.cpp -o $@ $(GTEST_LIBS) -lgtest

test: all
	./build/test_piecetable3

clean:
	rm -rf build
