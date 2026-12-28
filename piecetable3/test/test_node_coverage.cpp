#include "line_node.hpp"
#include "segment_pool.hpp"
#include "segment_record.hpp"
#include "segment_record_store.hpp"
#include "text_node_hdl_pool.hpp"
#include "piecetable3/state.hpp"
#include "text_rec.hpp"
#include "text_rec_store.hpp"
#include "piecetable3/text_document_system.hpp"
#include "text_document_system_store.hpp"

#include <gtest/gtest.h>
#include <string.h>

using namespace piecetable3;

struct Fixture {
    ArcState* state;
};

static Fixture fresh() {
    Fixture f{};
    f.state = arc_state_create();
    EXPECT_NE(f.state, nullptr);
    return f;
}

static void drop(Fixture* f) {
    arc_state_destroy(f->state);
}

static TextDocumentSystem* sys_of(Fixture* f) {
    return &f->state->text;
}

static TextRecId rec_with_bytes(ArcState* state, const U8* bytes, U32 n) {
    TextRecId rec = text_rec_alloc(state, n);
    EXPECT_FALSE(text_rec_is_none(rec));
    EXPECT_EQ(text_rec_write(state, rec, 0, bytes, n), n);
    return rec;
}

TEST(NodeCoverage, Utf16CountsTwoByteSequence) {
    const U8 s[] = {0xC3u, 0xA9u};
    EXPECT_EQ(text_utf16_units(s, 2), 1u);
}

TEST(NodeCoverage, Utf16CountsThreeByteSequence) {
    const U8 s[] = {0xE2u, 0x82u, 0xACu};
    EXPECT_EQ(text_utf16_units(s, 3), 1u);
}

TEST(NodeCoverage, Utf16CountsFourByteSequenceAsTwoUnits) {
    const U8 s[] = {0xF0u, 0x9Fu, 0x98u, 0x80u};
    EXPECT_EQ(text_utf16_units(s, 4), 2u);
}

TEST(NodeCoverage, Utf16TreatsInvalidLeadAsOneUnit) {
    const U8 s[] = {0xFFu};
    EXPECT_EQ(text_utf16_units(s, 1), 1u);
}

TEST(NodeCoverage, Utf16TreatsTruncatedSequenceAsOneUnit) {
    const U8 s[] = {0xC3u};
    EXPECT_EQ(text_utf16_units(s, 1), 1u);
}

TEST(NodeCoverage, Utf16TreatsBadContinuationAsOneUnit) {
    const U8 s[] = {0xC3u, 0x28u};
    EXPECT_EQ(text_utf16_units(s, 2), 2u);
}

TEST(NodeCoverage, Utf16TreatsSurrogateAsOneUnit) {
    const U8 s[] = {0xEDu, 0xA0u, 0x80u};
    EXPECT_EQ(text_utf16_units(s, 3), 1u);
}

TEST(NodeCoverage, Utf16TreatsOverlongTwoByteAsOneUnit) {
    const U8 s[] = {0xC1u, 0x81u};
    EXPECT_EQ(text_utf16_units(s, 2), 2u);
}

TEST(NodeCoverage, Utf16TreatsOverlongThreeByteAsOneUnit) {
    const U8 s[] = {0xE0u, 0x80u, 0x80u};
    EXPECT_EQ(text_utf16_units(s, 3), 3u);
}

TEST(NodeCoverage, Utf16TreatsOverlongFourByteAsOneUnit) {
    const U8 s[] = {0xF0u, 0x80u, 0x80u, 0x80u};
    EXPECT_EQ(text_utf16_units(s, 4), 4u);
}

TEST(NodeCoverage, Utf16TreatsOutOfRangeCodePointAsOneUnit) {
    const U8 s[] = {0xF4u, 0x90u, 0x80u, 0x80u};
    EXPECT_EQ(text_utf16_units(s, 4), 4u);
}

TEST(NodeCoverage, Utf16NullInputIsZero) {
    EXPECT_EQ(text_utf16_units(nullptr, 4), 0u);
}

TEST(NodeCoverage, SliceScanKeepsSplitTwoByteAcrossChunk) {
    Fixture f = fresh();
    U8 bytes[258];
    memset(bytes, 'a', 255);
    bytes[255] = 0xC3u;
    bytes[256] = 0xA9u;
    bytes[257] = 'z';
    TextRecId rec = rec_with_bytes(f.state, bytes, 258);
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 258);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(line_rope_code_point_size(sys_of(&f), rope), 257u);
    drop(&f);
}

TEST(NodeCoverage, SliceScanKeepsSplitThreeByteAcrossChunk) {
    Fixture f = fresh();
    U8 bytes[258];
    memset(bytes, 'a', 254);
    bytes[254] = 0xE2u;
    bytes[255] = 0x82u;
    bytes[256] = 0xACu;
    bytes[257] = 'z';
    TextRecId rec = rec_with_bytes(f.state, bytes, 258);
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 258);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(line_rope_code_point_size(sys_of(&f), rope), 256u);
    drop(&f);
}

TEST(NodeCoverage, SliceScanKeepsSplitFourByteAcrossChunk) {
    Fixture f = fresh();
    U8 bytes[259];
    memset(bytes, 'a', 254);
    bytes[254] = 0xF0u;
    bytes[255] = 0x9Fu;
    bytes[256] = 0x98u;
    bytes[257] = 0x80u;
    bytes[258] = 'z';
    TextRecId rec = rec_with_bytes(f.state, bytes, 259);
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 259);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(line_rope_code_point_size(sys_of(&f), rope), 257u);
    drop(&f);
}

TEST(NodeCoverage, SliceFromNullSystemIsRejected) {
    EXPECT_EQ(line_rope_from_slice(nullptr, TextRecId{}, 0, 1).v, 0u);
}

TEST(NodeCoverage, SliceFromMissingRecordIsRejected) {
    Fixture f = fresh();
    EXPECT_EQ(line_rope_from_slice(sys_of(&f), text_rec_none(), 0, 1).v, 0u);
    drop(&f);
}

TEST(NodeCoverage, InnerFromNullKidsIsRejected) {
    Fixture f = fresh();
    EXPECT_EQ(line_vec_inner_from_kids(sys_of(&f), nullptr, 2).v, 0u);
    drop(&f);
}

TEST(NodeCoverage, QueryMissingIdsReturnZero) {
    Fixture f = fresh();
    LineVecId vec{};
    LineRopeId rope{};
    EXPECT_EQ(line_vec_size(sys_of(&f), vec), 0u);
    EXPECT_EQ(line_vec_code_point_size(sys_of(&f), vec), 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), vec), 0u);
    EXPECT_EQ(line_vec_count(sys_of(&f), vec), 0u);
    EXPECT_EQ(line_vec_cap(sys_of(&f), vec), 0);
    EXPECT_EQ(line_rope_size(sys_of(&f), rope), 0u);
    EXPECT_EQ(line_rope_code_point_size(sys_of(&f), rope), 0u);
    drop(&f);
}

TEST(NodeCoverage, QueryWrongKindReturnsZero) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId vec = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineRopeId rope{};
    rope.v = vec.v;
    LineVecId as_vec{};
    as_vec.v = vec.v;
    EXPECT_EQ(line_rope_size(sys_of(&f), rope), 0u);
    EXPECT_EQ(line_rope_code_point_size(sys_of(&f), rope), 0u);
    TextRecId rec = rec_with_bytes(f.state, (const U8*)"ab", 2);
    LineRopeId leaf = line_rope_from_slice(sys_of(&f), rec, 0, 2);
    as_vec.v = leaf.v;
    EXPECT_EQ(line_vec_size(sys_of(&f), as_vec), 0u);
    EXPECT_EQ(line_vec_code_point_size(sys_of(&f), as_vec), 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), as_vec), 0u);
    drop(&f);
}

TEST(NodeCoverage, EmitWalksInnerRopeAndHonorsCap) {
    Fixture f = fresh();
    TextRecId rec = rec_with_bytes(f.state, (const U8*)"abcdefgh", 8);
    LineRopeId a = line_rope_from_slice(sys_of(&f), rec, 0, 4);
    LineRopeId b = line_rope_from_slice(sys_of(&f), rec, 4, 4);
    LineRopeId kids[2] = {a, b};
    LineRopeId inner = line_rope_inner_create(sys_of(&f), 2, kids, 2, 8, 8);
    U8 out[4];
    EXPECT_EQ(line_rope_emit(sys_of(&f), inner, out, 4), 8u);
    EXPECT_EQ(memcmp(out, "abcd", 4), 0);
    EXPECT_EQ(line_rope_emit(nullptr, inner, out, 4), 0u);
    EXPECT_EQ(line_rope_emit(sys_of(&f), LineRopeId{}, out, 4), 0u);
    drop(&f);
}

TEST(NodeCoverage, EmitMissingNodeReturnsZero) {
    Fixture f = fresh();
    LineRopeId missing{};
    missing.v = 99;
    EXPECT_EQ(line_rope_emit(sys_of(&f), missing, nullptr, 0), 0u);
    drop(&f);
}

TEST(NodeCoverage, CheckRejectsRopeWrongKind) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId vec = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineRopeId rope{};
    rope.v = vec.v;
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), rope, err, 80));
    EXPECT_STREQ(err, "rope kind");
    drop(&f);
}

TEST(NodeCoverage, CheckRejectsVecWrongKind) {
    Fixture f = fresh();
    TextRecId rec = rec_with_bytes(f.state, (const U8*)"ab", 2);
    LineRopeId leaf = line_rope_from_slice(sys_of(&f), rec, 0, 2);
    LineVecId vec{};
    vec.v = leaf.v;
    char err[80];
    EXPECT_FALSE(line_vec_check(sys_of(&f), vec, true, err, 80));
    EXPECT_STREQ(err, "type");
    drop(&f);
}

TEST(NodeCoverage, CheckRejectsMissingVecNode) {
    Fixture f = fresh();
    LineVecId missing{};
    missing.v = 99;
    char err[80];
    EXPECT_FALSE(line_vec_check(sys_of(&f), missing, true, err, 80));
    EXPECT_STREQ(err, "node");
    drop(&f);
}

TEST(NodeCoverage, CheckRejectsUnusedRopeSlice) {
    Fixture f = fresh();
    TextRecId rec = rec_with_bytes(f.state, (const U8*)"ab", 2);
    SliceLink links[2]{};
    links[0].rec = rec;
    links[0].size = 1;
    LineRopeId rope = line_rope_leaf_create(sys_of(&f), 2, links, 1);
    SliceLink* slot = segment_line_rope_leaf_links(segment_record_body(sys_of(&f), rope.v));
    slot[1].size = 1;
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), rope, err, 80));
    EXPECT_STREQ(err, "unused slice");
    drop(&f);
}

TEST(NodeCoverage, CheckRejectsUnusedRopeChild) {
    Fixture f = fresh();
    TextRecId rec = rec_with_bytes(f.state, (const U8*)"abcd", 4);
    LineRopeId a = line_rope_from_slice(sys_of(&f), rec, 0, 2);
    LineRopeId b = line_rope_from_slice(sys_of(&f), rec, 2, 2);
    LineRopeId kids[2] = {a, b};
    LineRopeId inner = line_rope_inner_create(sys_of(&f), 2, kids, 2, 4, 4);
    segment_node_set_count(segment_record_body(sys_of(&f), inner.v), 0);
    segment_line_rope_inner_set_sums(segment_record_body(sys_of(&f), inner.v), 0, 0);
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), inner, err, 80));
    EXPECT_STREQ(err, "unused child");
    drop(&f);
}

TEST(NodeCoverage, CheckRejectsEmptyRopeInnerSums) {
    Fixture f = fresh();
    LineRopeId inner = line_rope_inner_create(sys_of(&f), 2, nullptr, 0, 1, 0);
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), inner, err, 80));
    EXPECT_STREQ(err, "empty sums");
    drop(&f);
}

TEST(NodeCoverage, CheckRejectsRopeZeroVersion) {
    Fixture f = fresh();
    TextRecId rec = rec_with_bytes(f.state, (const U8*)"ab", 2);
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 2);
    U8* body = segment_record_body(sys_of(&f), rope.v);
    U32 version = segment_node_version(body);
    segment_node_set_version(body, 0);
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), rope, err, 80));
    EXPECT_STREQ(err, "version");
    segment_node_set_version(body, version);
    drop(&f);
}

TEST(NodeCoverage, CheckRejectsRopeStampMismatch) {
    Fixture f = fresh();
    TextRecId rec = rec_with_bytes(f.state, (const U8*)"ab", 2);
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 2);
    segment_node_set_version(segment_record_body(sys_of(&f), rope.v), 9);
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), rope, err, 80));
    EXPECT_STREQ(err, "stamp");
    drop(&f);
}

TEST(NodeCoverage, CheckRejectsUnusedVecChild) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId a = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineVecId b = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineVecId kids[2] = {a, b};
    LineVecId inner = line_vec_inner_create(sys_of(&f), 2, kids, 2, 0, 0, 4);
    segment_node_set_count(segment_record_body(sys_of(&f), inner.v), 0);
    segment_line_vec_inner_set_sums(segment_record_body(sys_of(&f), inner.v), 0, 0, 0);
    char err[80];
    EXPECT_FALSE(line_vec_check(sys_of(&f), inner, true, err, 80));
    EXPECT_STREQ(err, "unused child");
    drop(&f);
}

TEST(NodeCoverage, CheckRejectsZeroVecChild) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId a = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineVecId b = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineVecId kids[2] = {a, b};
    LineVecId inner = line_vec_inner_create(sys_of(&f), 2, kids, 2, 0, 0, 4);
    segment_line_vec_inner_kids(segment_record_body(sys_of(&f), inner.v))[1] = 0;
    char err[80];
    EXPECT_FALSE(line_vec_check(sys_of(&f), inner, true, err, 80));
    EXPECT_STREQ(err, "inner child");
    drop(&f);
}

TEST(NodeCoverage, OccupancyMinRejectsSparseInnerFour) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId kids[4];
    for (U32 i = 0; i < 4u; i++) kids[i] = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineVecId inner = line_vec_inner_create(sys_of(&f), 4, kids, 4, 0, 0, 8);
    LineVecId sibling = line_vec_inner_create(sys_of(&f), 4, kids, 4, 0, 0, 8);
    LineVecId parent[2] = {inner, sibling};
    LineVecId top = line_vec_inner_from_kids(sys_of(&f), parent, 2);
    segment_node_set_count(segment_record_body(sys_of(&f), inner.v), 1);
    char err[80];
    TextNodeHdl hdl = segment_record_hdl(sys_of(&f), top.v);
    EXPECT_FALSE(line_tree_check(sys_of(&f), hdl, err, 80));
    EXPECT_STREQ(err, "occupancy min");
    drop(&f);
}

TEST(NodeCoverage, AccessorsAcceptNullBodies) {
    EXPECT_EQ(segment_node_version(nullptr), 0u);
    segment_node_set_version(nullptr, 1);
    EXPECT_EQ(segment_node_count(nullptr), 0u);
    segment_node_set_count(nullptr, 1);
    EXPECT_EQ(segment_line_vec_leaf_links(nullptr), nullptr);
    EXPECT_EQ(segment_line_vec_leaf_links_c(nullptr), nullptr);
    EXPECT_EQ(segment_line_rope_leaf_links(nullptr), nullptr);
    EXPECT_EQ(segment_line_rope_leaf_links_c(nullptr), nullptr);
    EXPECT_EQ(segment_line_vec_inner_kids(nullptr), nullptr);
    EXPECT_EQ(segment_line_vec_inner_kids_c(nullptr), nullptr);
    EXPECT_EQ(segment_line_rope_inner_kids(nullptr), nullptr);
    EXPECT_EQ(segment_line_rope_inner_kids_c(nullptr), nullptr);
    EXPECT_EQ(segment_line_vec_inner_size(nullptr), 0u);
    EXPECT_EQ(segment_line_vec_inner_code_point_size(nullptr), 0u);
    EXPECT_EQ(segment_line_vec_inner_lines(nullptr), 0u);
    EXPECT_EQ(segment_line_rope_inner_size(nullptr), 0u);
    EXPECT_EQ(segment_line_rope_inner_code_point_size(nullptr), 0u);
    segment_line_vec_inner_set_sums(nullptr, 0, 0, 0);
    segment_line_rope_inner_set_sums(nullptr, 0, 0);
    EXPECT_EQ(segment_record_kind(nullptr), SegmentRecordNone);
    EXPECT_EQ(segment_record_self(nullptr), 0u);
    EXPECT_EQ(segment_record_bytes(nullptr), 0u);
}

TEST(NodeCoverage, InitAndFiniCoverEveryNodeKind) {
    U8 rec[280];
    U8* body = rec + 4;
    line_vec_leaf_init(nullptr, 1, 2);
    line_vec_leaf_init(body, 1, 0);
    line_vec_leaf_fini(nullptr);
    line_vec_inner_init(body, 2, 2);
    EXPECT_EQ(segment_record_kind(body), SegmentRecordLineVecInner2);
    EXPECT_EQ(segment_node_version(body), 1u);
    line_vec_inner_init(nullptr, 2, 2);
    line_vec_inner_init(body, 2, 0);
    line_vec_inner_fini(body);
    line_vec_inner_fini(nullptr);
    line_rope_leaf_init(body, 3, 1);
    EXPECT_EQ(segment_record_kind(body), SegmentRecordSealedLine);
    line_rope_leaf_init(nullptr, 3, 1);
    line_rope_leaf_init(body, 3, 0);
    line_rope_leaf_fini(body);
    line_rope_leaf_fini(nullptr);
    line_rope_inner_init(body, 4, 3);
    EXPECT_EQ(segment_record_kind(body), SegmentRecordLineRopeInner3);
    line_rope_inner_init(nullptr, 4, 2);
    line_rope_inner_init(body, 4, 0);
    line_rope_inner_fini(body);
    line_rope_inner_fini(nullptr);
    line_vec_leaf_init(body, 5, 4);
    EXPECT_EQ(segment_node_count(body), 0u);
}

TEST(NodeCoverage, CreateRejectsBadCapsAndNullInputs) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    EXPECT_EQ(line_vec_leaf_create(sys_of(&f), 3, links, 1).v, 0u);
    EXPECT_EQ(line_vec_leaf_create(sys_of(&f), 2, nullptr, 1).v, 0u);
    EXPECT_EQ(line_vec_inner_create(sys_of(&f), 3, nullptr, 0, 0, 0, 0).v, 0u);
    EXPECT_EQ(line_vec_inner_create(sys_of(&f), 2, nullptr, 1, 0, 0, 0).v, 0u);
    EXPECT_EQ(line_rope_leaf_create(sys_of(&f), 4, nullptr, 0).v, 0u);
    EXPECT_EQ(line_rope_leaf_create(sys_of(&f), 1, nullptr, 1).v, 0u);
    EXPECT_EQ(line_rope_inner_create(sys_of(&f), 4, nullptr, 0, 0, 0).v, 0u);
    EXPECT_EQ(line_rope_inner_create(sys_of(&f), 2, nullptr, 1, 0, 0).v, 0u);
    EXPECT_EQ(line_vec_leaf_create(nullptr, 2, links, 2).v, 0u);
    drop(&f);
}

TEST(NodeCoverage, ReadRejectsWrongKindAndShortBuffers) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId vec = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineVecId inner = line_vec_inner_create(sys_of(&f), 2, nullptr, 0, 0, 0, 0);
    TextRecId rec = rec_with_bytes(f.state, (const U8*)"ab", 2);
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 2);
    LineRopeId rinner = line_rope_inner_create(sys_of(&f), 2, nullptr, 0, 0, 0);
    U32 count = 0;
    LineLink got_links[2];
    LineVecId got_kids[2];
    SliceLink got_slices[2];
    LineRopeId got_ropes[2];
    EXPECT_FALSE(line_vec_leaf_read(sys_of(&f), inner, got_links, 2, &count));
    EXPECT_FALSE(line_vec_leaf_read(sys_of(&f), vec, got_links, 1, &count));
    EXPECT_FALSE(line_vec_leaf_read(sys_of(&f), vec, nullptr, 2, &count));
    EXPECT_FALSE(line_vec_inner_read(sys_of(&f), vec, got_kids, 2, &count, nullptr, nullptr, nullptr));
    EXPECT_FALSE(line_rope_leaf_read(sys_of(&f), rinner, got_slices, 2, &count));
    EXPECT_FALSE(line_rope_inner_read(sys_of(&f), rope, got_ropes, 2, &count, nullptr, nullptr));
    EXPECT_TRUE(line_vec_inner_read(sys_of(&f), inner, nullptr, 2, &count, nullptr, nullptr, nullptr));
    EXPECT_EQ(count, 0u);
    EXPECT_TRUE(line_rope_leaf_read(sys_of(&f), line_rope_leaf_create(sys_of(&f), 1, nullptr, 0), nullptr, 1, &count));
    EXPECT_TRUE(line_rope_inner_read(sys_of(&f), rinner, nullptr, 2, &count, nullptr, nullptr));
    drop(&f);
}

TEST(NodeCoverage, CreateFailsWhenHandlePoolIsMissing) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextNodeHdlPool* saved = sys.hdls;
    sys.hdls = nullptr;
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    EXPECT_EQ(line_vec_leaf_create(&sys, 2, links, 2).v, 0u);
    sys.hdls = saved;
    text_document_system_shutdown(&sys);
}

TEST(NodeCoverage, RecordHelpersRejectNullAndTinyBlocks) {
    EXPECT_EQ(segment_record_body_bytes((SegmentRecord)16), 0u);
    free_seg_block_init(nullptr, 16);
    free_seg_block_fini(nullptr);
    EXPECT_EQ(free_seg_block_bytes(nullptr), 0u);
    wild_seg_block_init(nullptr, 8);
    wild_seg_block_fini(nullptr);
    EXPECT_EQ(wild_seg_block_bytes(nullptr), 0u);
    EXPECT_EQ(segment_record_body(nullptr, 1), nullptr);
    EXPECT_TRUE(text_node_hdl_is_none(segment_record_hdl(nullptr, 1)));
    EXPECT_FALSE(segment_live_delete(nullptr, 1));
    U8 rec[16];
    U8* body = rec + 4;
    memset(rec, 0, sizeof(rec));
    rec[0] = 99;
    EXPECT_EQ(segment_record_bytes(body), 0u);
}

TEST(NodeCoverage, CapOfUnknownKindIsZero) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId id = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    U8* body = segment_record_body(sys_of(&f), id.v);
    U8 kind = body[-4];
    body[-4] = 16;
    EXPECT_EQ(line_vec_cap(sys_of(&f), id), 0);
    body[-4] = kind;
    drop(&f);
}

TEST(NodeCoverage, CheckWritesNothingWhenErrorBufferIsMissing) {
    Fixture f = fresh();
    EXPECT_FALSE(line_rope_check(nullptr, LineRopeId{}, nullptr, 0));
    EXPECT_FALSE(line_vec_check(nullptr, LineVecId{}, true, nullptr, 0));
    EXPECT_FALSE(line_link_check(nullptr, line_link_empty(LineEolNone), nullptr, 8));
    EXPECT_FALSE(line_tree_check(nullptr, text_node_hdl_none(), nullptr, 0));
    drop(&f);
}

TEST(NodeCoverage, Utf16RejectsPartialSurrogateLead) {
    const U8 s[] = {0xEDu, 0xA0u, 0x20u};
    EXPECT_EQ(text_utf16_units(s, 3), 3u);
}

TEST(NodeCoverage, SliceScanWalksContinuationToStart) {
    Fixture f = fresh();
    U8 bytes[257];
    memset(bytes, 0x80, 257);
    TextRecId rec = rec_with_bytes(f.state, bytes, 257);
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 257);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(line_rope_code_point_size(sys_of(&f), rope), 257u);
    drop(&f);
}

TEST(NodeCoverage, SliceScanLeavesCompleteAsciiAtChunkEnd) {
    Fixture f = fresh();
    U8 bytes[257];
    memset(bytes, 'a', 257);
    TextRecId rec = rec_with_bytes(f.state, bytes, 257);
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 257);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(line_rope_code_point_size(sys_of(&f), rope), 257u);
    drop(&f);
}

TEST(NodeCoverage, SliceUnitsKeepStoredSizeWhenSpanIsBroken) {
    Fixture f = fresh();
    TextRecId rec = rec_with_bytes(f.state, (const U8*)"ab", 2);
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 2);
    segment_line_rope_leaf_links(segment_record_body(sys_of(&f), rope.v))[0].size = 8;
    EXPECT_EQ(line_rope_code_point_size(sys_of(&f), rope), 2u);
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), rope, err, 80));
    drop(&f);
}

TEST(NodeCoverage, EmitCountsBytesWhenOutputIsNull) {
    Fixture f = fresh();
    TextRecId rec = rec_with_bytes(f.state, (const U8*)"abcd", 4);
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 4);
    EXPECT_EQ(line_rope_emit(sys_of(&f), rope, nullptr, 0), 4u);
    drop(&f);
}

TEST(NodeCoverage, EmitStopsOnWrongKind) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId vec = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineRopeId rope{};
    rope.v = vec.v;
    EXPECT_EQ(line_rope_emit(sys_of(&f), rope, nullptr, 0), 0u);
    drop(&f);
}

TEST(NodeCoverage, CheckRejectsMissingRopeNode) {
    Fixture f = fresh();
    LineRopeId missing{};
    missing.v = 99;
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), missing, err, 80));
    EXPECT_STREQ(err, "rope");
    drop(&f);
}

TEST(NodeCoverage, CheckRejectsRopeSelfMismatch) {
    Fixture f = fresh();
    TextRecId rec = rec_with_bytes(f.state, (const U8*)"ab", 2);
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 2);
    U8* body = segment_record_body(sys_of(&f), rope.v);
    U8 self0 = body[-3];
    U8 self1 = body[-2];
    U8 self2 = body[-1];
    body[-3] = 0;
    body[-2] = 0;
    body[-1] = 0;
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), rope, err, 80));
    EXPECT_STREQ(err, "self");
    body[-3] = self0;
    body[-2] = self1;
    body[-1] = self2;
    drop(&f);
}

TEST(NodeCoverage, CheckRejectsRopeLeafCountPastCap) {
    Fixture f = fresh();
    TextRecId rec = rec_with_bytes(f.state, (const U8*)"ab", 2);
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 2);
    segment_node_set_count(segment_record_body(sys_of(&f), rope.v), 2);
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), rope, err, 80));
    EXPECT_STREQ(err, "leaf count");
    drop(&f);
}

TEST(NodeCoverage, CheckRejectsRopeSliceRecordNone) {
    Fixture f = fresh();
    TextRecId rec = rec_with_bytes(f.state, (const U8*)"ab", 2);
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 2);
    segment_line_rope_leaf_links(segment_record_body(sys_of(&f), rope.v))[0].rec = text_rec_none();
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), rope, err, 80));
    EXPECT_STREQ(err, "slice record");
    drop(&f);
}

TEST(NodeCoverage, CheckRejectsRopeInnerCountPastCap) {
    Fixture f = fresh();
    LineRopeId inner = line_rope_inner_create(sys_of(&f), 2, nullptr, 0, 0, 0);
    segment_node_set_count(segment_record_body(sys_of(&f), inner.v), 3);
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), inner, err, 80));
    EXPECT_STREQ(err, "inner count");
    drop(&f);
}

TEST(NodeCoverage, CheckRejectsZeroRopeChild) {
    Fixture f = fresh();
    TextRecId rec = rec_with_bytes(f.state, (const U8*)"abcd", 4);
    LineRopeId a = line_rope_from_slice(sys_of(&f), rec, 0, 2);
    LineRopeId b = line_rope_from_slice(sys_of(&f), rec, 2, 2);
    LineRopeId kids[2] = {a, b};
    LineRopeId inner = line_rope_inner_create(sys_of(&f), 2, kids, 2, 4, 4);
    segment_line_rope_inner_kids(segment_record_body(sys_of(&f), inner.v))[1] = 0;
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), inner, err, 80));
    EXPECT_STREQ(err, "inner child");
    drop(&f);
}

TEST(NodeCoverage, CheckRejectsLinkSizeMismatch) {
    Fixture f = fresh();
    TextRecId rec = rec_with_bytes(f.state, (const U8*)"ab", 2);
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 2);
    LineLink link = line_link_make(LineEolNone, rope, 1, 2);
    char err[80];
    EXPECT_FALSE(line_link_check(sys_of(&f), link, err, 80));
    EXPECT_STREQ(err, "link size");
    drop(&f);
}

TEST(NodeCoverage, OccupancyMinRejectsSparseInnerEight) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId kids[8];
    for (U32 i = 0; i < 8u; i++) kids[i] = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineVecId inner = line_vec_inner_create(sys_of(&f), 8, kids, 8, 0, 0, 16);
    LineVecId sibling = line_vec_inner_create(sys_of(&f), 8, kids, 8, 0, 0, 16);
    LineVecId parent[2] = {inner, sibling};
    LineVecId top = line_vec_inner_from_kids(sys_of(&f), parent, 2);
    segment_node_set_count(segment_record_body(sys_of(&f), inner.v), 3);
    char err[80];
    EXPECT_FALSE(line_tree_check(sys_of(&f), segment_record_hdl(sys_of(&f), top.v), err, 80));
    EXPECT_STREQ(err, "occupancy min");
    drop(&f);
}

TEST(NodeCoverage, OccupancyMinRejectsSparseInnerSixteen) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId kids[16];
    for (U32 i = 0; i < 16u; i++) kids[i] = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineVecId inner = line_vec_inner_create(sys_of(&f), 16, kids, 16, 0, 0, 32);
    LineVecId sibling = line_vec_inner_create(sys_of(&f), 16, kids, 16, 0, 0, 32);
    LineVecId parent[2] = {inner, sibling};
    LineVecId top = line_vec_inner_from_kids(sys_of(&f), parent, 2);
    segment_node_set_count(segment_record_body(sys_of(&f), inner.v), 7);
    char err[80];
    EXPECT_FALSE(line_tree_check(sys_of(&f), segment_record_hdl(sys_of(&f), top.v), err, 80));
    EXPECT_STREQ(err, "occupancy min");
    drop(&f);
}

TEST(NodeCoverage, ReadRejectsMissingBodyAndNullCount) {
    Fixture f = fresh();
    LineVecId missing{};
    missing.v = 99;
    U32 count = 0;
    LineLink links[2];
    EXPECT_FALSE(line_vec_leaf_read(sys_of(&f), missing, links, 2, &count));
    LineLink src[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId id = line_vec_leaf_create(sys_of(&f), 2, src, 2);
    EXPECT_FALSE(line_vec_leaf_read(sys_of(&f), id, links, 2, nullptr));
    drop(&f);
}

TEST(NodeCoverage, InnerReadRejectsCountPastCallerCap) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId a = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineVecId b = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineVecId kids[2] = {a, b};
    LineVecId inner = line_vec_inner_create(sys_of(&f), 2, kids, 2, 0, 0, 4);
    LineVecId got[1];
    U32 count = 0;
    EXPECT_FALSE(line_vec_inner_read(sys_of(&f), inner, got, 1, &count, nullptr, nullptr, nullptr));
    drop(&f);
}

TEST(NodeCoverage, RewriteRejectsBadCapsAndNullInputs) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId leaf = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineVecId kids[2] = {leaf, leaf};
    LineVecId inner = line_vec_inner_create(sys_of(&f), 2, kids, 2, 0, 0, 4);
    EXPECT_FALSE(line_vec_leaf_rewrite(nullptr, leaf, 2, links, 2));
    EXPECT_FALSE(line_vec_leaf_rewrite(sys_of(&f), leaf, 3, links, 1));
    EXPECT_FALSE(line_vec_leaf_rewrite(sys_of(&f), leaf, 2, nullptr, 1));
    EXPECT_FALSE(line_vec_leaf_rewrite(sys_of(&f), leaf, 2, links, 3));
    EXPECT_FALSE(line_vec_leaf_rewrite(sys_of(&f), inner, 2, links, 2));
    LineVecId missing{};
    missing.v = 99;
    EXPECT_FALSE(line_vec_leaf_rewrite(sys_of(&f), missing, 2, links, 2));
    EXPECT_FALSE(line_vec_inner_rewrite(nullptr, inner, 2, kids, 2, 0, 0, 4));
    EXPECT_FALSE(line_vec_inner_rewrite(sys_of(&f), inner, 3, kids, 2, 0, 0, 4));
    EXPECT_FALSE(line_vec_inner_rewrite(sys_of(&f), inner, 2, nullptr, 1, 0, 0, 4));
    EXPECT_FALSE(line_vec_inner_rewrite(sys_of(&f), inner, 2, kids, 3, 0, 0, 4));
    EXPECT_FALSE(line_vec_inner_rewrite(sys_of(&f), leaf, 2, kids, 2, 0, 0, 4));
    EXPECT_FALSE(line_vec_inner_rewrite(sys_of(&f), missing, 2, kids, 2, 0, 0, 4));
    drop(&f);
}

TEST(NodeCoverage, LeafRewriteCopiesAliasedSlotsBeforeRelocate) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolLf), line_link_empty(LineEolNone)};
    LineVecId id = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineLink* slot = segment_line_vec_leaf_links(segment_record_body(sys_of(&f), id.v));
    LineLink grown[3] = {slot[0], slot[1], line_link_empty(LineEolCr)};
    ASSERT_TRUE(line_vec_leaf_rewrite(sys_of(&f), id, 4, grown, 3));
    LineLink got[4];
    U32 count = 0;
    ASSERT_TRUE(line_vec_leaf_read(sys_of(&f), id, got, 4, &count));
    EXPECT_EQ(count, 3u);
    EXPECT_EQ(line_link_eol(got[0]), LineEolLf);
    EXPECT_EQ(line_link_eol(got[2]), LineEolCr);
    drop(&f);
}

TEST(NodeCoverage, InnerRewriteCopiesAliasedSlotsBeforeRelocate) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId a = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineVecId b = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineVecId c = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineVecId kids[2] = {a, b};
    LineVecId id = line_vec_inner_create(sys_of(&f), 2, kids, 2, 0, 0, 4);
    U32* slot = segment_line_vec_inner_kids(segment_record_body(sys_of(&f), id.v));
    LineVecId grown[3]{};
    grown[0].v = slot[0];
    grown[1].v = slot[1];
    grown[2] = c;
    ASSERT_TRUE(line_vec_inner_rewrite(sys_of(&f), id, 4, grown, 3, 0, 0, 6));
    LineVecId got[4];
    U32 count = 0;
    ASSERT_TRUE(line_vec_inner_read(sys_of(&f), id, got, 4, &count, nullptr, nullptr, nullptr));
    EXPECT_EQ(count, 3u);
    EXPECT_EQ(got[0].v, a.v);
    EXPECT_EQ(got[2].v, c.v);
    drop(&f);
}

TEST(NodeCoverage, CreateRejectsCountPastCap) {
    Fixture f = fresh();
    LineLink links[3] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    EXPECT_EQ(line_vec_leaf_create(sys_of(&f), 2, links, 3).v, 0u);
    drop(&f);
}

TEST(NodeCoverage, FreeAndWildBytesRejectWrongKind) {
    U8 rec[64];
    U8* body = rec + 4;
    memset(rec, 0, sizeof(rec));
    line_vec_leaf_init(body, 1, 2);
    EXPECT_EQ(free_seg_block_bytes(body), 0u);
    EXPECT_EQ(wild_seg_block_bytes(body), 0u);
    EXPECT_EQ(segment_record_bytes(body), kLineVecLeafBody2 + 8u);
}

TEST(NodeCoverage, RecordBodyRejectsMissingHandle) {
    Fixture f = fresh();
    EXPECT_EQ(segment_record_body(sys_of(&f), 99), nullptr);
    EXPECT_TRUE(text_node_hdl_is_none(segment_record_hdl(sys_of(&f), 99)));
    EXPECT_FALSE(segment_live_delete(sys_of(&f), 99));
    drop(&f);
}

TEST(NodeCoverage, TinyFreeAndWildInitAreIgnored) {
    U8 rec[16];
    U8* body = rec + 4;
    memset(rec, 0x5A, sizeof(rec));
    free_seg_block_init(body, 4);
    wild_seg_block_init(body, 2);
    EXPECT_EQ(rec[0], 0x5Au);
}

