#include "piecetable3/document.hpp"
#include "piecetable3/state.hpp"
#include "text_doc.hpp"
#include "text_rec_store.hpp"
#include "segment_pool.hpp"
#include "segment_pool_store.hpp"
#include "segment_record.hpp"
#include "segment_record_store.hpp"
#include "line_node.hpp"
#include "text_node_hdl_pool.hpp"
#include "piecetable3/text_document_system.hpp"
#include "text_document_system_store.hpp"

#include <gtest/gtest.h>

using namespace piecetable3;

static U32 word_at(const U8* p) {
    return (U32)p[0] | ((U32)p[1] << 8) | ((U32)p[2] << 16) | ((U32)p[3] << 24);
}

TEST(SegmentRecord, WildAndFreeShareKindAndWildBit) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    SegmentId seg = segment_first(&sys);
    U8* wild = segment_record_first(&sys, seg);
    ASSERT_NE(wild, nullptr);
    EXPECT_EQ(wild[-4], (U8)SegmentRecordFree);
    EXPECT_TRUE(segment_record_is_wild(wild));
    EXPECT_EQ(segment_record_kind(wild), SegmentRecordFree);
    EXPECT_TRUE(segment_record_is_wild(wild));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId id = line_vec_leaf_create(&sys, 2, links, 2);
    ASSERT_TRUE(line_vec_leaf_delete(&sys, id));
    U8* body = segment_record_first(&sys, seg);
    EXPECT_EQ(segment_record_kind(body), SegmentRecordFree);
    EXPECT_TRUE(segment_record_is_wild(body));
    EXPECT_EQ(body[-4], (U8)SegmentRecordFree);
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, InitWritesOneWildBlock) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    SegmentId seg = segment_first(&sys);
    U8* body = segment_record_first(&sys, seg);
    ASSERT_NE(body, nullptr);
    EXPECT_EQ(segment_record_kind(body), SegmentRecordFree);
    EXPECT_TRUE(segment_record_is_wild(body));
    EXPECT_EQ(wild_seg_block_bytes(body), kSegmentPayloadBytes);
    EXPECT_NE(wild_seg_block_bytes(body), 0u);
    EXPECT_EQ(segment_record_bytes(body), kSegmentPayloadBytes);
    EXPECT_EQ(segment_record_next(&sys, seg, body), nullptr);
    char err[80];
    EXPECT_TRUE(segment_check(&sys, err, 80)) << err;
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, HandlePointsAtFirstBodyByte) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolLf)};
    LineVecId id = line_vec_leaf_create(&sys, 2, links, 2);
    ASSERT_NE(id.v, 0u);
    TextNodeHdl hdl = segment_record_hdl(&sys, id.v);
    U8* body = segment_record_body(&sys, id.v);
    ASSERT_NE(body, nullptr);
    EXPECT_EQ(text_node_hdl_offset(sys.hdls, hdl), 68u);
    EXPECT_EQ(segment_at(&sys, text_node_hdl_segment(sys.hdls, hdl), 68u), body);
    EXPECT_EQ(segment_record_kind(body), SegmentRecordLineVecLeaf2);
    EXPECT_EQ(body[-4], (U8)SegmentRecordLineVecLeaf2);
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, LiveHeaderAndFooterAgree) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId id = line_vec_leaf_create(&sys, 2, links, 2);
    U8* body = segment_record_body(&sys, id.v);
    U32 body_bytes = segment_record_body_bytes(SegmentRecordLineVecLeaf2);
    EXPECT_EQ(word_at(body - 4), word_at(body + body_bytes));
    EXPECT_EQ(segment_record_self(body), id.v);
    EXPECT_EQ((U8)(word_at(body - 4) & 0xffu), (U8)SegmentRecordLineVecLeaf2);
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, FreeSegBlockCreateReadDelete) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId a = line_vec_leaf_create(&sys, 2, links, 2);
    LineVecId b = line_vec_leaf_create(&sys, 2, links, 2);
    ASSERT_TRUE(line_vec_leaf_delete(&sys, a));
    SegmentId seg = segment_first(&sys);
    U8* body = segment_record_first(&sys, seg);
    EXPECT_EQ(segment_record_kind(body), SegmentRecordFree);
    EXPECT_FALSE(segment_record_is_wild(body));
    EXPECT_EQ(free_seg_block_bytes(body), kLineVecLeafBody2 + 8u);
    EXPECT_NE(b.v, 0u);
    char err[80];
    EXPECT_TRUE(segment_check(&sys, err, 80)) << err;
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, WildSegBlockHasNoFooter) {
    U8 rec[32];
    for (U32 i = 0; i < 32u; i++) rec[i] = 0xA5u;
    U8* body = rec + 4;
    wild_seg_block_init(body, 24);
    EXPECT_EQ(segment_record_kind(body), SegmentRecordFree);
    EXPECT_TRUE(segment_record_is_wild(body));
    EXPECT_EQ(wild_seg_block_bytes(body), 24u);
    EXPECT_EQ(rec[20], 0xA5u);
    EXPECT_EQ(rec[21], 0xA5u);
    EXPECT_EQ(rec[22], 0xA5u);
    EXPECT_EQ(rec[23], 0xA5u);
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    SegmentId seg = segment_first(&sys);
    U8* raw = segment_at(&sys, seg, 0);
    ASSERT_NE(raw, nullptr);
    raw[kSegmentBytes - 4u] = 0x5Au;
    raw[kSegmentBytes - 3u] = 0x5Au;
    raw[kSegmentBytes - 2u] = 0x5Au;
    raw[kSegmentBytes - 1u] = 0x5Au;
    char err[80];
    EXPECT_TRUE(segment_check(&sys, err, 80)) << err;
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, WildSegBlockShrinksOnSplit) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    SegmentId seg = segment_first(&sys);
    U8* wild = segment_record_first(&sys, seg);
    U32 before = wild_seg_block_bytes(wild);
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId id = line_vec_leaf_create(&sys, 2, links, 2);
    ASSERT_NE(id.v, 0u);
    U8* live = segment_record_first(&sys, seg);
    U8* next = segment_record_next(&sys, seg, live);
    ASSERT_NE(next, nullptr);
    EXPECT_EQ(segment_record_kind(next), SegmentRecordFree);
    EXPECT_TRUE(segment_record_is_wild(next));
    EXPECT_EQ(wild_seg_block_bytes(next), before - (kLineVecLeafBody2 + 8u));
    EXPECT_NE(wild_seg_block_bytes(next), 0u);
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, LineVecLeaf2CreateReadDelete) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolLf), line_link_empty(LineEolCr)};
    LineVecId id = line_vec_leaf_create(&sys, 2, links, 2);
    LineLink got[2];
    U32 count = 0;
    ASSERT_TRUE(line_vec_leaf_read(&sys, id, got, 2, &count));
    EXPECT_EQ(count, 2u);
    EXPECT_EQ(line_link_eol(got[0]), LineEolLf);
    ASSERT_TRUE(line_vec_leaf_delete(&sys, id));
    EXPECT_EQ(segment_record_body(&sys, id.v), nullptr);
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, LineVecLeaf4CreateReadDelete) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[4];
    for (U32 i = 0; i < 4u; i++) links[i] = line_link_empty(LineEolLf);
    LineVecId id = line_vec_leaf_create(&sys, 4, links, 4);
    EXPECT_EQ(segment_record_kind(segment_record_body(&sys, id.v)), SegmentRecordLineVecLeaf4);
    ASSERT_TRUE(line_vec_leaf_delete(&sys, id));
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, LineVecLeaf8CreateReadDelete) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[8];
    for (U32 i = 0; i < 8u; i++) links[i] = line_link_empty(LineEolCr);
    LineVecId id = line_vec_leaf_create(&sys, 8, links, 8);
    EXPECT_EQ(segment_record_kind(segment_record_body(&sys, id.v)), SegmentRecordLineVecLeaf8);
    ASSERT_TRUE(line_vec_leaf_delete(&sys, id));
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, LineVecLeaf16CreateReadDelete) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[16];
    for (U32 i = 0; i < 16u; i++) links[i] = line_link_empty(LineEolCrLf);
    LineVecId id = line_vec_leaf_create(&sys, 16, links, 16);
    EXPECT_EQ(segment_record_kind(segment_record_body(&sys, id.v)), SegmentRecordLineVecLeaf16);
    ASSERT_TRUE(line_vec_leaf_delete(&sys, id));
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, LineVecInner2CreateReadDelete) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId a = line_vec_leaf_create(&sys, 2, links, 2);
    LineVecId b = line_vec_leaf_create(&sys, 2, links, 2);
    LineVecId kids[2] = {a, b};
    LineVecId id = line_vec_inner_create(&sys, 2, kids, 2, 0, 0, 4);
    LineVecId got[2];
    U32 count = 0;
    U32 size = 0;
    U32 units = 0;
    U32 lines = 0;
    ASSERT_TRUE(line_vec_inner_read(&sys, id, got, 2, &count, &size, &units, &lines));
    EXPECT_EQ(count, 2u);
    EXPECT_EQ(lines, 4u);
    EXPECT_EQ(got[0].v, a.v);
    ASSERT_TRUE(line_vec_inner_delete(&sys, id));
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, LineVecInner4CreateReadDelete) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId kids[4];
    for (U32 i = 0; i < 4u; i++) kids[i] = line_vec_leaf_create(&sys, 2, links, 2);
    LineVecId id = line_vec_inner_create(&sys, 4, kids, 4, 0, 0, 8);
    EXPECT_EQ(segment_record_kind(segment_record_body(&sys, id.v)), SegmentRecordLineVecInner4);
    ASSERT_TRUE(line_vec_inner_delete(&sys, id));
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, LineVecInner8CreateReadDelete) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId kids[8];
    for (U32 i = 0; i < 8u; i++) kids[i] = line_vec_leaf_create(&sys, 2, links, 2);
    LineVecId id = line_vec_inner_create(&sys, 8, kids, 8, 0, 0, 16);
    EXPECT_EQ(segment_record_kind(segment_record_body(&sys, id.v)), SegmentRecordLineVecInner8);
    ASSERT_TRUE(line_vec_inner_delete(&sys, id));
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, LineVecInner16CreateReadDelete) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId kids[16];
    for (U32 i = 0; i < 16u; i++) kids[i] = line_vec_leaf_create(&sys, 2, links, 2);
    LineVecId id = line_vec_inner_create(&sys, 16, kids, 16, 0, 0, 32);
    EXPECT_EQ(segment_record_kind(segment_record_body(&sys, id.v)), SegmentRecordLineVecInner16);
    ASSERT_TRUE(line_vec_inner_delete(&sys, id));
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, LineVecLeafRewriteRelocatesWhenCapGrows) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolLf), line_link_empty(LineEolNone)};
    LineVecId id = line_vec_leaf_create(&sys, 2, links, 2);
    ASSERT_NE(id.v, 0u);
    TextNodeHdl hdl = segment_record_hdl(&sys, id.v);
    SegmentId seg = text_node_hdl_segment(sys.hdls, hdl);
    U32 off = text_node_hdl_offset(sys.hdls, hdl);
    LineLink next[3] = {line_link_empty(LineEolLf), line_link_empty(LineEolCr), line_link_empty(LineEolNone)};
    ASSERT_TRUE(line_vec_leaf_rewrite(&sys, id, 4, next, 3));
    EXPECT_EQ(segment_record_hdl(&sys, id.v).v, hdl.v);
    EXPECT_NE(text_node_hdl_offset(sys.hdls, hdl), off);
    EXPECT_EQ(segment_record_kind(segment_record_body(&sys, id.v)), SegmentRecordLineVecLeaf4);
    SegmentRecord old_kind = segment_record_kind(segment_at(&sys, seg, off));
    EXPECT_EQ(old_kind, SegmentRecordFree);
    LineLink got[4];
    U32 count = 0;
    ASSERT_TRUE(line_vec_leaf_read(&sys, id, got, 4, &count));
    EXPECT_EQ(count, 3u);
    EXPECT_EQ(line_link_eol(got[1]), LineEolCr);
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, LineVecLeafRewriteKeepsRecordWhenCapUnchanged) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[3] = {line_link_empty(LineEolLf), line_link_empty(LineEolLf), line_link_empty(LineEolNone)};
    LineVecId id = line_vec_leaf_create(&sys, 4, links, 3);
    ASSERT_NE(id.v, 0u);
    TextNodeHdl hdl = segment_record_hdl(&sys, id.v);
    U32 off = text_node_hdl_offset(sys.hdls, hdl);
    LineLink next[3] = {line_link_empty(LineEolCr), line_link_empty(LineEolLf), line_link_empty(LineEolNone)};
    ASSERT_TRUE(line_vec_leaf_rewrite(&sys, id, 4, next, 3));
    EXPECT_EQ(text_node_hdl_offset(sys.hdls, hdl), off);
    EXPECT_EQ(segment_record_kind(segment_record_body(&sys, id.v)), SegmentRecordLineVecLeaf4);
    LineLink got[4];
    U32 count = 0;
    ASSERT_TRUE(line_vec_leaf_read(&sys, id, got, 4, &count));
    EXPECT_EQ(line_link_eol(got[0]), LineEolCr);
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, LineVecLeafRewriteRelocatesWhenCapShrinks) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[5];
    for (U32 i = 0; i < 5u; i++) links[i] = line_link_empty(i + 1u == 5u ? LineEolNone : LineEolLf);
    LineVecId id = line_vec_leaf_create(&sys, 8, links, 5);
    ASSERT_NE(id.v, 0u);
    TextNodeHdl hdl = segment_record_hdl(&sys, id.v);
    SegmentId seg = text_node_hdl_segment(sys.hdls, hdl);
    U32 off = text_node_hdl_offset(sys.hdls, hdl);
    ASSERT_TRUE(line_vec_leaf_rewrite(&sys, id, 2, links, 2));
    EXPECT_NE(text_node_hdl_offset(sys.hdls, hdl), off);
    EXPECT_EQ(segment_record_kind(segment_record_body(&sys, id.v)), SegmentRecordLineVecLeaf2);
    SegmentRecord old_kind = segment_record_kind(segment_at(&sys, seg, off));
    EXPECT_EQ(old_kind, SegmentRecordFree);
    LineLink got[2];
    U32 count = 0;
    ASSERT_TRUE(line_vec_leaf_read(&sys, id, got, 2, &count));
    EXPECT_EQ(count, 2u);
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, LineVecInnerRewriteRelocatesWhenCapGrows) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId kids[3];
    for (U32 i = 0; i < 3u; i++) kids[i] = line_vec_leaf_create(&sys, 2, links, 2);
    LineVecId id = line_vec_inner_create(&sys, 2, kids, 2, 0, 0, 4);
    ASSERT_NE(id.v, 0u);
    TextNodeHdl hdl = segment_record_hdl(&sys, id.v);
    SegmentId seg = text_node_hdl_segment(sys.hdls, hdl);
    U32 off = text_node_hdl_offset(sys.hdls, hdl);
    ASSERT_TRUE(line_vec_inner_rewrite(&sys, id, 4, kids, 3, 0, 0, 6));
    EXPECT_EQ(segment_record_hdl(&sys, id.v).v, hdl.v);
    EXPECT_NE(text_node_hdl_offset(sys.hdls, hdl), off);
    EXPECT_EQ(segment_record_kind(segment_record_body(&sys, id.v)), SegmentRecordLineVecInner4);
    SegmentRecord old_kind = segment_record_kind(segment_at(&sys, seg, off));
    EXPECT_EQ(old_kind, SegmentRecordFree);
    LineVecId got[4];
    U32 count = 0;
    U32 lines = 0;
    ASSERT_TRUE(line_vec_inner_read(&sys, id, got, 4, &count, nullptr, nullptr, &lines));
    EXPECT_EQ(count, 3u);
    EXPECT_EQ(lines, 6u);
    EXPECT_EQ(got[2].v, kids[2].v);
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, LineVecInnerRewriteRelocatesWhenCapShrinks) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId kids[3];
    for (U32 i = 0; i < 3u; i++) kids[i] = line_vec_leaf_create(&sys, 2, links, 2);
    LineVecId id = line_vec_inner_create(&sys, 4, kids, 3, 0, 0, 6);
    ASSERT_NE(id.v, 0u);
    TextNodeHdl hdl = segment_record_hdl(&sys, id.v);
    SegmentId seg = text_node_hdl_segment(sys.hdls, hdl);
    U32 off = text_node_hdl_offset(sys.hdls, hdl);
    ASSERT_TRUE(line_vec_inner_rewrite(&sys, id, 2, kids, 2, 0, 0, 4));
    EXPECT_NE(text_node_hdl_offset(sys.hdls, hdl), off);
    EXPECT_EQ(segment_record_kind(segment_record_body(&sys, id.v)), SegmentRecordLineVecInner2);
    SegmentRecord old_kind = segment_record_kind(segment_at(&sys, seg, off));
    EXPECT_EQ(old_kind, SegmentRecordFree);
    LineVecId got[2];
    U32 count = 0;
    ASSERT_TRUE(line_vec_inner_read(&sys, id, got, 2, &count, nullptr, nullptr, nullptr));
    EXPECT_EQ(count, 2u);
    EXPECT_EQ(got[1].v, kids[1].v);
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, LineVecInnerRewriteKeepsRecordWhenCapUnchanged) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId a = line_vec_leaf_create(&sys, 2, links, 2);
    LineVecId b = line_vec_leaf_create(&sys, 2, links, 2);
    LineVecId c = line_vec_leaf_create(&sys, 2, links, 2);
    LineVecId kids[3] = {a, b, c};
    LineVecId id = line_vec_inner_create(&sys, 4, kids, 3, 0, 0, 6);
    ASSERT_NE(id.v, 0u);
    TextNodeHdl hdl = segment_record_hdl(&sys, id.v);
    U32 off = text_node_hdl_offset(sys.hdls, hdl);
    LineVecId next[3] = {c, b, a};
    ASSERT_TRUE(line_vec_inner_rewrite(&sys, id, 4, next, 3, 0, 0, 6));
    EXPECT_EQ(text_node_hdl_offset(sys.hdls, hdl), off);
    LineVecId got[4];
    U32 count = 0;
    ASSERT_TRUE(line_vec_inner_read(&sys, id, got, 4, &count, nullptr, nullptr, nullptr));
    EXPECT_EQ(got[0].v, c.v);
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, SealedLineCreateReadDelete) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    SliceLink slice{};
    slice.rec.v = 1;
    slice.rec.gen = 1;
    slice.size = 3;
    LineRopeId id = line_rope_leaf_create(&sys, 1, &slice, 1);
    EXPECT_EQ(segment_record_kind(segment_record_body(&sys, id.v)), SegmentRecordSealedLine);
    SliceLink got{};
    U32 count = 0;
    ASSERT_TRUE(line_rope_leaf_read(&sys, id, &got, 1, &count));
    EXPECT_EQ(count, 1u);
    EXPECT_EQ(got.size, 3u);
    ASSERT_TRUE(line_rope_leaf_delete(&sys, id));
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, LineRopeLeaf2CreateReadDelete) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    SliceLink links[2]{};
    links[0].size = 1;
    links[1].size = 2;
    LineRopeId id = line_rope_leaf_create(&sys, 2, links, 2);
    EXPECT_EQ(segment_record_kind(segment_record_body(&sys, id.v)), SegmentRecordLineRopeLeaf2);
    ASSERT_TRUE(line_rope_leaf_delete(&sys, id));
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, LineRopeLeaf3CreateReadDelete) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    SliceLink links[3]{};
    links[0].size = 1;
    links[1].size = 1;
    links[2].size = 1;
    LineRopeId id = line_rope_leaf_create(&sys, 3, links, 3);
    EXPECT_EQ(segment_record_kind(segment_record_body(&sys, id.v)), SegmentRecordLineRopeLeaf3);
    ASSERT_TRUE(line_rope_leaf_delete(&sys, id));
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, LineRopeInner2CreateReadDelete) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    SliceLink slice{};
    slice.size = 1;
    LineRopeId a = line_rope_leaf_create(&sys, 1, &slice, 1);
    LineRopeId b = line_rope_leaf_create(&sys, 1, &slice, 1);
    LineRopeId kids[2] = {a, b};
    LineRopeId id = line_rope_inner_create(&sys, 2, kids, 2, 2, 2);
    LineRopeId got[2];
    U32 count = 0;
    U32 size = 0;
    U32 units = 0;
    ASSERT_TRUE(line_rope_inner_read(&sys, id, got, 2, &count, &size, &units));
    EXPECT_EQ(count, 2u);
    EXPECT_EQ(size, 2u);
    ASSERT_TRUE(line_rope_inner_delete(&sys, id));
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, LineRopeInner3CreateReadDelete) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    SliceLink slice{};
    slice.size = 1;
    LineRopeId kids[3];
    for (U32 i = 0; i < 3u; i++) kids[i] = line_rope_leaf_create(&sys, 1, &slice, 1);
    LineRopeId id = line_rope_inner_create(&sys, 3, kids, 3, 3, 3);
    EXPECT_EQ(segment_record_kind(segment_record_body(&sys, id.v)), SegmentRecordLineRopeInner3);
    ASSERT_TRUE(line_rope_inner_delete(&sys, id));
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, DeleteCoalescesAdjacentFreeBlocks) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId a = line_vec_leaf_create(&sys, 2, links, 2);
    LineVecId b = line_vec_leaf_create(&sys, 2, links, 2);
    LineVecId c = line_vec_leaf_create(&sys, 2, links, 2);
    ASSERT_TRUE(line_vec_leaf_delete(&sys, b));
    ASSERT_TRUE(line_vec_leaf_delete(&sys, a));
    SegmentId seg = segment_first(&sys);
    U8* body = segment_record_first(&sys, seg);
    EXPECT_EQ(segment_record_kind(body), SegmentRecordFree);
    EXPECT_FALSE(segment_record_is_wild(body));
    EXPECT_EQ(free_seg_block_bytes(body), 2u * (kLineVecLeafBody2 + 8u));
    EXPECT_NE(c.v, 0u);
    char err[80];
    EXPECT_TRUE(segment_check(&sys, err, 80)) << err;
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, DeleteLastLiveCoalescesIntoWild) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId id = line_vec_leaf_create(&sys, 2, links, 2);
    ASSERT_TRUE(line_vec_leaf_delete(&sys, id));
    SegmentId seg = segment_first(&sys);
    U8* body = segment_record_first(&sys, seg);
    EXPECT_EQ(segment_record_kind(body), SegmentRecordFree);
    EXPECT_TRUE(segment_record_is_wild(body));
    EXPECT_EQ(wild_seg_block_bytes(body), kSegmentPayloadBytes);
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, SegmentIteratorWalksUsedList) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[16];
    for (U32 i = 0; i < 16u; i++) links[i] = line_link_empty(LineEolLf);
    U32 guard = 0;
    while (segment_count(&sys) < 2u && guard < 20000u) {
        ASSERT_NE(line_vec_leaf_create(&sys, 16, links, 16).v, 0u);
        guard += 1u;
    }
    U32 seen = 0;
    for (SegmentId seg = segment_first(&sys); seg.v != 0; seg = segment_next(&sys, seg)) seen += 1u;
    EXPECT_EQ(seen, segment_used_count(&sys));
    EXPECT_EQ(seen, 2u);
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, RecordIteratorWalksHeaderBytes) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    ASSERT_NE(line_vec_leaf_create(&sys, 2, links, 2).v, 0u);
    ASSERT_NE(line_vec_leaf_create(&sys, 2, links, 2).v, 0u);
    SegmentId seg = segment_first(&sys);
    U32 live = 0;
    U32 wild = 0;
    for (U8* body = segment_record_first(&sys, seg); body != nullptr; body = segment_record_next(&sys, seg, body)) {
        SegmentRecord kind = segment_record_kind(body);
        if (segment_record_is_wild(body)) wild += 1u;
        if (segment_record_is_live(kind)) live += 1u;
    }
    EXPECT_EQ(live, 2u);
    EXPECT_EQ(wild, 1u);
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, InitFiniWriteHeaderOnBodyBuffer) {
    U8 rec[64];
    U8* body = rec + 4;
    line_vec_leaf_init(body, 7, 2);
    EXPECT_EQ(segment_record_kind(body), SegmentRecordLineVecLeaf2);
    EXPECT_EQ(segment_record_self(body), 7u);
    EXPECT_EQ(segment_node_version(body), 1u);
    EXPECT_EQ(segment_node_count(body), 0u);
    line_vec_leaf_fini(body);
    EXPECT_EQ(segment_record_kind(body), SegmentRecordNone);
    free_seg_block_init(body, 16);
    EXPECT_EQ(free_seg_block_bytes(body), 16u);
    free_seg_block_fini(body);
    rec[20] = 0xA5u;
    rec[21] = 0xA5u;
    rec[22] = 0xA5u;
    rec[23] = 0xA5u;
    wild_seg_block_init(body, 24);
    EXPECT_EQ(wild_seg_block_bytes(body), 24u);
    EXPECT_EQ(rec[20], 0xA5u);
    wild_seg_block_fini(body);
}

TEST(SegmentRecord, CreateWritesVersionTagOnLiveNode) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId id = line_vec_leaf_create(&sys, 2, links, 2);
    ASSERT_NE(id.v, 0u);
    U8* body = segment_record_body(&sys, id.v);
    ASSERT_NE(body, nullptr);
    EXPECT_NE(segment_node_version(body), 0u);
    EXPECT_EQ(segment_node_version(body), text_node_hdl_stamp(sys.hdls, segment_record_hdl(&sys, id.v)));
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, AllocExceptSkipsTheAvoidedSegment) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[16];
    for (U32 i = 0; i < 16u; i++) links[i] = line_link_empty(LineEolLf);
    U32 guard = 0;
    while (segment_count(&sys) < 2u && guard < 20000u) {
        ASSERT_NE(line_vec_leaf_create(&sys, 16, links, 16).v, 0u);
        guard += 1u;
    }
    SegmentId avoid{};
    avoid.v = 1;
    SegmentId dest{};
    U32 off = 0;
    ASSERT_TRUE(segment_alloc_record_except(&sys, 48, avoid, &dest, &off));
    EXPECT_NE(dest.v, avoid.v);
    text_document_system_shutdown(&sys);
}

TEST(SegmentRecord, GcSweepUsesHeaderByte) {
    ArcState* state = arc_state_create();
    ASSERT_NE(state, nullptr);
    TextDocId id = text_system_open(state, (const U8*)"abcd", 4, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId extra = line_vec_leaf_create(&state->text, 2, links, 2);
    ASSERT_NE(extra.v, 0u);
    text_system_collect(state);
    EXPECT_EQ(segment_record_body(&state->text, extra.v), nullptr);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    EXPECT_TRUE(segment_check(&state->text, err, 80)) << err;
    arc_state_destroy(state);
}
