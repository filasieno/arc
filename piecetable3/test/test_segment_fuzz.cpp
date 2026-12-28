#include "line_node.hpp"
#include "segment_pool.hpp"
#include "segment_record.hpp"
#include "segment_record_store.hpp"
#include "text_node_hdl_pool.hpp"
#include "piecetable3/text_document_system.hpp"
#include "text_document_system_store.hpp"
#include "text_rec.hpp"
#include "text_rec_store.hpp"

#include <gtest/gtest.h>
#include <string.h>

using namespace piecetable3;

static U32 next_rand(U32* seed) {
    *seed = *seed * 1664525u + 1013904223u;
    return *seed;
}

TEST(SegmentFuzz, AllocCollectAndFreeLineVecAndRopeNodes) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    ArcState state{};
    state.text = sys;
    state.text.table.arena = &state.text.recs;
    TextRecId rec = text_rec_alloc(&state, 8);
    ASSERT_FALSE(text_rec_is_none(rec));
    ASSERT_EQ(text_rec_write(&state, rec, 0, (const U8*)"abcdefgh", 8), 8u);
    sys = state.text;
    sys.table.arena = &sys.recs;

    LineVecId vecs[48];
    LineRopeId ropes[48];
    U32 vec_n = 0;
    U32 rope_n = 0;
    U32 seed = 7;
    for (U32 i = 0; i < 48u; i++) {
        U32 pick = next_rand(&seed) % 8u;
        if (pick < 4u) {
            U8 cap = pick == 0 ? 2 : pick == 1 ? 4 : pick == 2 ? 8 : 16;
            U32 count = next_rand(&seed) % (cap + 1u);
            LineLink links[16];
            for (U32 k = 0; k < count; k++) links[k] = line_link_empty(LineEolNone);
            LineVecId id = line_vec_leaf_create(&sys, cap, count == 0 ? nullptr : links, count);
            ASSERT_NE(id.v, 0u);
            vecs[vec_n++] = id;
        } else if (pick < 6u) {
            U8 cap = pick == 4 ? 2 : 3;
            U32 count = next_rand(&seed) % (cap + 1u);
            SliceLink links[3];
            for (U32 k = 0; k < count; k++) {
                links[k] = SliceLink{};
                links[k].rec = rec;
                links[k].off = 0;
                links[k].size = 1;
            }
            LineRopeId id = line_rope_leaf_create(&sys, cap, count == 0 ? nullptr : links, count);
            ASSERT_NE(id.v, 0u);
            ropes[rope_n++] = id;
        } else if (pick == 6u) {
            LineVecId id = line_vec_inner_create(&sys, 2, nullptr, 0, 0, 0, 0);
            ASSERT_NE(id.v, 0u);
            vecs[vec_n++] = id;
        } else {
            LineRopeId id = line_rope_inner_create(&sys, 2, nullptr, 0, 0, 0);
            ASSERT_NE(id.v, 0u);
            ropes[rope_n++] = id;
        }
    }

    U32 live = 0;
    for (SegmentId seg = segment_first(&sys); seg.v != 0; seg = segment_next(&sys, seg)) {
        for (U8* body = segment_record_first(&sys, seg); body != nullptr; body = segment_record_next(&sys, seg, body)) {
            if (!segment_record_is_live(segment_record_kind(body))) continue;
            U32 self = segment_record_self(body);
            EXPECT_NE(segment_node_version(body), 0u);
            EXPECT_TRUE(text_node_hdl_live(sys.hdls, segment_record_hdl(&sys, self)));
            live += 1u;
        }
    }
    EXPECT_EQ(live, vec_n + rope_n);
    for (U32 i = 0; i < vec_n; i++) {
        EXPECT_NE(segment_record_body(&sys, vecs[i].v), nullptr);
    }
    for (U32 i = 0; i < rope_n; i++) {
        EXPECT_NE(segment_record_body(&sys, ropes[i].v), nullptr);
    }

    for (U32 i = 0; i < vec_n; i++) {
        char err[80];
        EXPECT_TRUE(line_vec_check(&sys, vecs[i], true, err, 80)) << err;
        ASSERT_TRUE(segment_live_delete(&sys, vecs[i].v));
    }
    for (U32 i = 0; i < rope_n; i++) {
        char err[80];
        EXPECT_TRUE(line_rope_check(&sys, ropes[i], err, 80)) << err;
        ASSERT_TRUE(segment_live_delete(&sys, ropes[i].v));
    }
    char err[80];
    EXPECT_TRUE(segment_check(&sys, err, 80)) << err;
    EXPECT_EQ(text_node_hdl_pool_live_count(sys.hdls), 0u);
    state.text = sys;
    text_document_system_shutdown(&sys);
}
