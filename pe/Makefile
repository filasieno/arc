CXX := clang++
CXXFLAGS := -Wall -Wextra -std=c++2c -fno-exceptions -fno-rtti -g -O1
CPPFLAGS := -Iinclude -Isrc -DPE_DEBUG=1 $(shell pkgconf gtest --cflags 2>/dev/null)
LDFLAGS := $(shell pkgconf gtest --libs 2>/dev/null)

SRCS := src/mem.cpp src/id.cpp src/env.cpp src/piece.cpp src/num.cpp src/ast_num.cpp src/sym.cpp src/ir.cpp src/ir_access.cpp src/scope.cpp src/scope_access.cpp src/ast.cpp src/ast_access.cpp src/frontend.cpp src/ir_gen.cpp src/parse.cpp src/bta.cpp src/print.cpp src/step.cpp src/cesk.cpp src/peval.cpp src/mix.cpp src/api.cpp src/ecs/arena.cpp src/ecs/id.cpp src/ecs/entity.cpp src/ecs/var.cpp src/ecs/comp.cpp src/ecs/sparse.cpp src/ecs/multi.cpp src/ecs/ecs.cpp
OBJS := $(SRCS:.cpp=.o)
HDRS := $(wildcard include/pe/*.hpp) $(wildcard src/ecs/*.hpp)

.PHONY: all test clean

all: build/pe build/test_pe

build/pe: $(OBJS) src/main.cpp | build
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) -o $@ $(OBJS) src/main.cpp

build/test_pe: $(OBJS) test/test_parse.cpp test/test_cesk.cpp test/test_peval.cpp test/test_persist.cpp test/test_bta.cpp test/test_bta_ops.cpp test/test_num.cpp test/test_mix.cpp test/test_step.cpp test/test_compress.cpp test/test_frame_bind.cpp test/test_worklist.cpp test/test_book.cpp test/test_buffer.cpp test/test_main.cpp test/test_sym.cpp test/test_ecs.cpp | build
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) -o $@ $(OBJS) test/test_parse.cpp test/test_cesk.cpp test/test_peval.cpp test/test_persist.cpp test/test_bta.cpp test/test_bta_ops.cpp test/test_num.cpp test/test_mix.cpp test/test_step.cpp test/test_compress.cpp test/test_frame_bind.cpp test/test_worklist.cpp test/test_book.cpp test/test_buffer.cpp test/test_main.cpp test/test_sym.cpp test/test_ecs.cpp $(LDFLAGS) -lgtest

build:
	mkdir -p build

src/%.o: src/%.cpp $(HDRS)
	$(CXX) $(CXXFLAGS) $(CPPFLAGS) -c -o $@ $<

test: build/test_pe
	./build/test_pe

clean:
	rm -rf build src/*.o src/ecs/*.o
