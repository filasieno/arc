CXX ?= clang++
CXXFLAGS ?= -std=c++20 -O2 -g -Wall -Wextra -fno-exceptions -fno-rtti -Iinclude -Isrc -I../pe/include -I../pe/src -DTEXTDOC_DEBUG_SLOW -DPE_DEBUG=1
GTEST_CFLAGS := $(shell pkgconf gtest --cflags 2>/dev/null)
GTEST_LIBS := $(shell pkgconf gtest --libs 2>/dev/null)

PE_SRCS = ../pe/src/ecs/arena.cpp ../pe/src/mem.cpp
LIB_SRCS = src/state.cpp src/store.cpp src/text_rec.cpp src/text_doc.cpp src/text_doc_root.cpp src/segment_pool.cpp src/text_node_hdl_pool.cpp src/text_rope.cpp $(PE_SRCS)
LIB_OBJS = $(patsubst src/%.cpp,build/%.o,$(filter src/%.cpp,$(LIB_SRCS))) build/ecs_arena.o build/pe_mem.o

.PHONY: all test coverage clean

all: build/test_piecetable3

build:
	mkdir -p build

HDRS = include/piecetable3/state.hpp include/piecetable3/text_rec.hpp include/piecetable3/text_doc.hpp include/piecetable3/text_rope.hpp include/piecetable3/types.hpp include/piecetable3/segment_pool.hpp include/piecetable3/text_node_hdl_pool.hpp src/text_rec_store.hpp src/text_doc_store.hpp src/text_rope_store.hpp src/segment_pool_store.hpp src/text_node_hdl_pool_store.hpp

build/%.o: src/%.cpp $(HDRS) | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/ecs_arena.o: ../pe/src/ecs/arena.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/pe_mem.o: ../pe/src/mem.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

TEST_SRCS = test/test_store.cpp test/test_coverage.cpp test/test_doc.cpp test/test_doc_coverage.cpp test/test_pools.cpp test/test_rope.cpp test/test_main.cpp

build/test_piecetable3: $(LIB_OBJS) $(TEST_SRCS) | build
	$(CXX) $(CXXFLAGS) $(GTEST_CFLAGS) $(LIB_OBJS) $(TEST_SRCS) -o $@ $(GTEST_LIBS) -lgtest

test: all
	@fail=0; \
	./build/test_piecetable3 --gtest_list_tests | awk 'BEGIN{suite=""} /^[A-Za-z0-9_]+[.]$$/{suite=$$0; next} /^[[:space:]]/{name=$$1; if (suite != "" && name != "") print suite name}' | while read -r t; do \
		./build/test_piecetable3 --gtest_filter="$$t" --gtest_brief=1 || exit 1; \
	done || fail=1; \
	exit $$fail

COV_FLAGS = -std=c++20 -O0 -g -Wall -Wextra -fno-exceptions -fno-rtti -Iinclude -Isrc -I../pe/include -I../pe/src -DTEXTDOC_DEBUG_SLOW -DPE_DEBUG=1 -DPIECETABLE3_COVERAGE -fprofile-instr-generate -fcoverage-mapping -U_FORTIFY_SOURCE

coverage:
	mkdir -p build/cov
	$(CXX) $(COV_FLAGS) -c src/state.cpp -o build/cov/state.o
	$(CXX) $(COV_FLAGS) -c src/store.cpp -o build/cov/store.o
	$(CXX) $(COV_FLAGS) -c src/text_rec.cpp -o build/cov/text_rec.o
	$(CXX) $(COV_FLAGS) -c src/text_doc.cpp -o build/cov/text_doc.o
	$(CXX) $(COV_FLAGS) -c src/text_doc_root.cpp -o build/cov/text_doc_root.o
	$(CXX) $(COV_FLAGS) -c src/segment_pool.cpp -o build/cov/segment_pool.o
	$(CXX) $(COV_FLAGS) -c src/text_node_hdl_pool.cpp -o build/cov/text_node_hdl_pool.o
	$(CXX) $(COV_FLAGS) -c src/text_rope.cpp -o build/cov/text_rope.o
	$(CXX) $(COV_FLAGS) -c ../pe/src/ecs/arena.cpp -o build/cov/ecs_arena.o
	$(CXX) $(COV_FLAGS) -c ../pe/src/mem.cpp -o build/cov/pe_mem.o
	$(CXX) $(COV_FLAGS) $(GTEST_CFLAGS) build/cov/state.o build/cov/store.o build/cov/text_rec.o build/cov/text_doc.o build/cov/text_doc_root.o build/cov/segment_pool.o build/cov/text_node_hdl_pool.o build/cov/text_rope.o build/cov/ecs_arena.o build/cov/pe_mem.o $(TEST_SRCS) -o build/cov/test_piecetable3 $(GTEST_LIBS) -lgtest
	LLVM_PROFILE_FILE=build/cov/%p.profraw ./build/cov/test_piecetable3
	llvm-profdata merge -sparse build/cov/*.profraw -o build/cov/test.profdata
	llvm-cov report build/cov/test_piecetable3 -instr-profile=build/cov/test.profdata src/state.cpp src/store.cpp src/text_rec.cpp src/text_doc.cpp src/text_doc_root.cpp src/segment_pool.cpp src/text_node_hdl_pool.cpp src/text_rope.cpp

clean:
	rm -rf build
