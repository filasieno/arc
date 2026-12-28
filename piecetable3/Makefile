CXX ?= clang++
CXXFLAGS ?= -std=c++20 -O2 -g -Wall -Wextra -fno-exceptions -fno-rtti -Iinclude -Isrc -I../pe/include -I../pe/src -DTEXTDOC_DEBUG_SLOW -DPE_DEBUG=1
GTEST_CFLAGS := $(shell pkgconf gtest --cflags 2>/dev/null)
GTEST_LIBS := $(shell pkgconf gtest --libs 2>/dev/null)
SIMDUTF_CFLAGS := $(shell pkgconf simdutf --cflags 2>/dev/null)
SIMDUTF_LIBS := $(shell pkgconf simdutf --libs 2>/dev/null)
CXXFLAGS += $(SIMDUTF_CFLAGS)

PE_SRCS = ../pe/src/ecs/arena.cpp ../pe/src/mem.cpp
LIB_SRCS = src/state.cpp src/store.cpp src/text_rec.cpp src/text_doc.cpp src/text_doc_root.cpp src/segment_pool.cpp src/segment_record.cpp src/text_node_hdl_pool.cpp src/line_node.cpp src/line_vec.cpp src/line_rope.cpp src/document.cpp src/gc.cpp src/messages.cpp src/text_document_system.cpp src/text_rope.cpp $(PE_SRCS)
LIB_OBJS = $(patsubst src/%.cpp,build/%.o,$(filter src/%.cpp,$(LIB_SRCS))) build/ecs_arena.o build/pe_mem.o

.PHONY: all test test-slow coverage harness clean

all: build/test_piecetable3 build/test_piecetable3_slow build/piecetable3-server

build:
	mkdir -p build

HDRS = include/piecetable3/state.hpp include/piecetable3/types.hpp include/piecetable3/document.hpp include/piecetable3/messages.hpp include/piecetable3/text_document_system.hpp src/text_rec.hpp src/text_doc.hpp src/text_rope.hpp src/segment_pool.hpp src/segment_record.hpp src/text_node_hdl_pool.hpp src/line_node.hpp src/text_rec_store.hpp src/text_doc_store.hpp src/text_rope_store.hpp src/segment_pool_store.hpp src/segment_record_store.hpp src/text_node_hdl_pool_store.hpp src/line_node_store.hpp src/text_document_system_store.hpp

build/%.o: src/%.cpp $(HDRS) | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/ecs_arena.o: ../pe/src/ecs/arena.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

build/pe_mem.o: ../pe/src/mem.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

TEST_HDRS = test/test_document_utf8.hpp
TEST_SRCS = test/test_store.cpp test/test_coverage.cpp test/test_doc.cpp test/test_doc_coverage.cpp test/test_pools.cpp test/test_segment_record.cpp test/test_segment_fuzz.cpp test/test_line_node.cpp test/test_line_vec.cpp test/test_line_node_coverage.cpp test/test_node_coverage.cpp test/test_document.cpp test/test_document_utf8.cpp test/test_gc.cpp test/test_rope.cpp test/test_main.cpp
SLOW_TEST_SRCS = test/test_document_utf8_slow.cpp test/test_document_open_slow.cpp test/test_main.cpp

build/test_piecetable3: $(LIB_OBJS) $(TEST_SRCS) $(TEST_HDRS) | build
	$(CXX) $(CXXFLAGS) $(GTEST_CFLAGS) $(LIB_OBJS) $(TEST_SRCS) -o $@ $(GTEST_LIBS) -lgtest $(SIMDUTF_LIBS)

build/test_piecetable3_slow: $(LIB_OBJS) $(SLOW_TEST_SRCS) $(TEST_HDRS) | build
	$(CXX) $(CXXFLAGS) $(GTEST_CFLAGS) $(LIB_OBJS) $(SLOW_TEST_SRCS) -o $@ $(GTEST_LIBS) -lgtest $(SIMDUTF_LIBS)

build/piecetable3-server: $(LIB_OBJS) src/server.cpp | build
	$(CXX) $(CXXFLAGS) $(LIB_OBJS) src/server.cpp -o $@ $(SIMDUTF_LIBS)

define run_gtest_isolated
	@fail=0; \
	$(1) --gtest_list_tests | awk 'BEGIN{suite=""} /^[A-Za-z0-9_]+[.]$$/{suite=$$0; next} /^[[:space:]]/{name=$$1; if (suite != "" && name != "") print suite name}' | while read -r t; do \
		$(1) --gtest_filter="$$t" --gtest_brief=1 || exit 1; \
	done || fail=1; \
	exit $$fail
endef

test: build/test_piecetable3
	$(call run_gtest_isolated,./build/test_piecetable3)

test-slow: build/test_piecetable3_slow
	$(call run_gtest_isolated,./build/test_piecetable3_slow)

oracle-deps:
	cd ../textdoc/oracle && npm install --omit=dev

HARNESS_FLAGS = -std=c++20 -O2 -g -Wall -Wextra -fno-exceptions -fno-rtti -Iinclude -Isrc -I../pe/include -I../pe/src -DPE_DEBUG=1 $(SIMDUTF_CFLAGS)

build/harness:
	mkdir -p build/harness

build/piecetable3-server-harness: $(LIB_SRCS) src/server.cpp $(HDRS) | build/harness
	$(CXX) $(HARNESS_FLAGS) -c src/state.cpp -o build/harness/state.o
	$(CXX) $(HARNESS_FLAGS) -c src/store.cpp -o build/harness/store.o
	$(CXX) $(HARNESS_FLAGS) -c src/text_rec.cpp -o build/harness/text_rec.o
	$(CXX) $(HARNESS_FLAGS) -c src/text_doc.cpp -o build/harness/text_doc.o
	$(CXX) $(HARNESS_FLAGS) -c src/text_doc_root.cpp -o build/harness/text_doc_root.o
	$(CXX) $(HARNESS_FLAGS) -c src/segment_pool.cpp -o build/harness/segment_pool.o
	$(CXX) $(HARNESS_FLAGS) -c src/segment_record.cpp -o build/harness/segment_record.o
	$(CXX) $(HARNESS_FLAGS) -c src/text_node_hdl_pool.cpp -o build/harness/text_node_hdl_pool.o
	$(CXX) $(HARNESS_FLAGS) -c src/line_node.cpp -o build/harness/line_node.o
	$(CXX) $(HARNESS_FLAGS) -c src/line_vec.cpp -o build/harness/line_vec.o
	$(CXX) $(HARNESS_FLAGS) -c src/line_rope.cpp -o build/harness/line_rope.o
	$(CXX) $(HARNESS_FLAGS) -c src/document.cpp -o build/harness/document.o
	$(CXX) $(HARNESS_FLAGS) -c src/gc.cpp -o build/harness/gc.o
	$(CXX) $(HARNESS_FLAGS) -c src/messages.cpp -o build/harness/messages.o
	$(CXX) $(HARNESS_FLAGS) -c src/text_document_system.cpp -o build/harness/text_document_system.o
	$(CXX) $(HARNESS_FLAGS) -c src/text_rope.cpp -o build/harness/text_rope.o
	$(CXX) $(HARNESS_FLAGS) -c ../pe/src/ecs/arena.cpp -o build/harness/ecs_arena.o
	$(CXX) $(HARNESS_FLAGS) -c ../pe/src/mem.cpp -o build/harness/pe_mem.o
	$(CXX) $(HARNESS_FLAGS) build/harness/state.o build/harness/store.o build/harness/text_rec.o build/harness/text_doc.o build/harness/text_doc_root.o build/harness/segment_pool.o build/harness/segment_record.o build/harness/text_node_hdl_pool.o build/harness/line_node.o build/harness/line_vec.o build/harness/line_rope.o build/harness/document.o build/harness/gc.o build/harness/messages.o build/harness/text_document_system.o build/harness/text_rope.o build/harness/ecs_arena.o build/harness/pe_mem.o src/server.cpp -o $@ $(SIMDUTF_LIBS)

harness: build/piecetable3-server-harness oracle-deps
	node harness/oracle.mjs
	node harness/fuzz-600.mjs
	node harness/live-compare.mjs

COV_FLAGS = -std=c++20 -O0 -g -Wall -Wextra -fno-exceptions -fno-rtti -Iinclude -Isrc -I../pe/include -I../pe/src -DTEXTDOC_DEBUG_SLOW -DPE_DEBUG=1 -DPIECETABLE3_COVERAGE -fprofile-instr-generate -fcoverage-mapping -U_FORTIFY_SOURCE $(SIMDUTF_CFLAGS)

coverage:
	mkdir -p build/cov
	$(CXX) $(COV_FLAGS) -c src/state.cpp -o build/cov/state.o
	$(CXX) $(COV_FLAGS) -c src/store.cpp -o build/cov/store.o
	$(CXX) $(COV_FLAGS) -c src/text_rec.cpp -o build/cov/text_rec.o
	$(CXX) $(COV_FLAGS) -c src/text_doc.cpp -o build/cov/text_doc.o
	$(CXX) $(COV_FLAGS) -c src/text_doc_root.cpp -o build/cov/text_doc_root.o
	$(CXX) $(COV_FLAGS) -c src/segment_pool.cpp -o build/cov/segment_pool.o
	$(CXX) $(COV_FLAGS) -c src/segment_record.cpp -o build/cov/segment_record.o
	$(CXX) $(COV_FLAGS) -c src/text_node_hdl_pool.cpp -o build/cov/text_node_hdl_pool.o
	$(CXX) $(COV_FLAGS) -c src/line_node.cpp -o build/cov/line_node.o
	$(CXX) $(COV_FLAGS) -c src/line_vec.cpp -o build/cov/line_vec.o
	$(CXX) $(COV_FLAGS) -c src/line_rope.cpp -o build/cov/line_rope.o
	$(CXX) $(COV_FLAGS) -c src/document.cpp -o build/cov/document.o
	$(CXX) $(COV_FLAGS) -c src/gc.cpp -o build/cov/gc.o
	$(CXX) $(COV_FLAGS) -c src/messages.cpp -o build/cov/messages.o
	$(CXX) $(COV_FLAGS) -c src/text_document_system.cpp -o build/cov/text_document_system.o
	$(CXX) $(COV_FLAGS) -c src/text_rope.cpp -o build/cov/text_rope.o
	$(CXX) $(COV_FLAGS) -c ../pe/src/ecs/arena.cpp -o build/cov/ecs_arena.o
	$(CXX) $(COV_FLAGS) -c ../pe/src/mem.cpp -o build/cov/pe_mem.o
	$(CXX) $(COV_FLAGS) $(GTEST_CFLAGS) build/cov/state.o build/cov/store.o build/cov/text_rec.o build/cov/text_doc.o build/cov/text_doc_root.o build/cov/segment_pool.o build/cov/segment_record.o build/cov/text_node_hdl_pool.o build/cov/line_node.o build/cov/line_vec.o build/cov/line_rope.o build/cov/document.o build/cov/gc.o build/cov/messages.o build/cov/text_document_system.o build/cov/text_rope.o build/cov/ecs_arena.o build/cov/pe_mem.o $(TEST_SRCS) -o build/cov/test_piecetable3 $(GTEST_LIBS) -lgtest $(SIMDUTF_LIBS)
	$(CXX) $(COV_FLAGS) $(GTEST_CFLAGS) build/cov/state.o build/cov/store.o build/cov/text_rec.o build/cov/text_doc.o build/cov/text_doc_root.o build/cov/segment_pool.o build/cov/segment_record.o build/cov/text_node_hdl_pool.o build/cov/line_node.o build/cov/line_vec.o build/cov/line_rope.o build/cov/document.o build/cov/gc.o build/cov/messages.o build/cov/text_document_system.o build/cov/text_rope.o build/cov/ecs_arena.o build/cov/pe_mem.o $(SLOW_TEST_SRCS) -o build/cov/test_piecetable3_slow $(GTEST_LIBS) -lgtest $(SIMDUTF_LIBS)
	LLVM_PROFILE_FILE=build/cov/%p.profraw ./build/cov/test_piecetable3
	LLVM_PROFILE_FILE=build/cov/%p.profraw ./build/cov/test_piecetable3_slow
	llvm-profdata merge -sparse build/cov/*.profraw -o build/cov/test.profdata
	llvm-cov report build/cov/test_piecetable3 -instr-profile=build/cov/test.profdata src/state.cpp src/store.cpp src/text_rec.cpp src/text_doc.cpp src/text_doc_root.cpp src/segment_pool.cpp src/segment_record.cpp src/text_node_hdl_pool.cpp src/line_node.cpp src/line_vec.cpp src/line_rope.cpp src/document.cpp src/gc.cpp src/messages.cpp src/text_document_system.cpp src/text_rope.cpp

clean:
	rm -rf build
