#include "piecetable3/document.hpp"
#include "piecetable3/state.hpp"
#include "text_doc.hpp"
#include "text_document_system_store.hpp"
#include "text_rec.hpp"

#include <gtest/gtest.h>
#include <string.h>
#include <sys/mman.h>

using namespace piecetable3;

TEST(DocumentOpen, FortyMegabyteFile) {
    const U64 target = 40ull * 1024ull * 1024ull;
    const U32 line_chars = 4096;
    void* mem = mmap(nullptr, target, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    ASSERT_NE(mem, MAP_FAILED);
    U8* text = (U8*)mem;
    U64 n = 0;
    U32 rng = 20261228u;
    while (n + line_chars + 1u <= target) {
        for (U32 i = 0; i < line_chars; i++) {
            rng = rng * 1664525u + 1013904223u;
            text[n + i] = (U8)('a' + (rng % 26u));
        }
        text[n + line_chars] = (U8)'\n';
        n += line_chars + 1u;
    }
    ArcState* state = arc_state_create();
    ASSERT_NE(state, nullptr);
    TextDocId id = text_system_open(state, text, n, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_bytes(state, id), n);
    EXPECT_EQ(text_system_line_count(state, id), (U32)(n / (line_chars + 1u) + 1u));
    EXPECT_EQ(text_system_offset_at(state, id, TextPos{0, 0}), 0);
    EXPECT_EQ(text_system_offset_at(state, id, TextPos{1, 0}), (I64)(line_chars + 1u));
    TextRecId rec = text_system_record(state, id);
    EXPECT_FALSE(text_rec_is_none(rec));
    EXPECT_EQ(text_rec_size(state, rec), n);
    char err[80];
    EXPECT_TRUE(text_system_check_invariants(state, err, 80)) << err;
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    void* out_mem = mmap(nullptr, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    ASSERT_NE(out_mem, MAP_FAILED);
    EXPECT_EQ(text_system_get_text(state, id, (U8*)out_mem, n), n);
    EXPECT_EQ(memcmp(out_mem, text, n), 0);
    munmap(out_mem, n);
    munmap(mem, target);
    arc_state_destroy(state);
}
