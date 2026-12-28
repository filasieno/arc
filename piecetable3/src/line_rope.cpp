#include "line_node.hpp"
#include "line_node_store.hpp"
#include "segment_record.hpp"
#include "segment_record_store.hpp"
#include "text_rec.hpp"
#include "text_rec_store.hpp"

namespace piecetable3 {

static LineRopeId none_rope() {
    LineRopeId none{};
    return none;
}

static bool rope_is_leaf(TextDocumentSystem* sys, LineRopeId id) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return false;
    SegmentRecord kind = segment_record_kind(body);
    return kind >= SegmentRecordLineRopeLeaf1 && kind <= SegmentRecordLineRopeLeaf3;
}

static bool rope_is_inner(TextDocumentSystem* sys, LineRopeId id) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return false;
    SegmentRecord kind = segment_record_kind(body);
    return kind == SegmentRecordLineRopeInner2 || kind == SegmentRecordLineRopeInner3;
}

static LineRopeId make_leaf(TextDocumentSystem* sys, const SliceLink* slices, U32 count) {
    if (count == 0 || count > 3u) return none_rope();
    return line_rope_leaf_create(sys, (U8)count, slices, count);
}

static LineRopeId make_inner(TextDocumentSystem* sys, const LineRopeId* kids, U32 count) {
    if (count < 2u || count > 3u) return none_rope();
    U32 size = 0;
    U32 units = 0;
    for (U32 i = 0; i < count; i++) {
        size += line_rope_size(sys, kids[i]);
        units += line_rope_units(sys, kids[i]);
    }
    return line_rope_inner_create(sys, (U8)count, kids, count, size, units);
}

LineRopeId line_rope_build(TextDocumentSystem* sys, const SliceLink* slices, U32 count) {
    if (sys == nullptr || slices == nullptr || count == 0) return none_rope();
    if (count <= 3u) return make_leaf(sys, slices, count);
    LineRopeId level[256];
    U32 n = 0;
    U32 i = 0;
    while (i < count && n < 256u) {
        U32 take = 3;
        if (count - i == 4u) take = 2;
        if (count - i < take) take = count - i;
        level[n] = make_leaf(sys, slices + i, take);
        if (level[n].v == 0) return none_rope();
        n += 1u;
        i += take;
    }
    if (i < count) return none_rope();
    U32 guard = 0;
    while (n > 1u && guard < kLineTreeMaxDepth) {
        guard += 1u;
        LineRopeId parents[256];
        U32 parent_n = 0;
        U32 at = 0;
        while (at < n && parent_n < 256u) {
            U32 take = 3;
            if (n - at == 4u) take = 2;
            if (n - at < take) take = n - at;
            if (take == 1u && parent_n > 0) {
                take = 2;
                parents[parent_n - 1u] = make_inner(sys, level + at - 1u, 2);
                at += 1u;
                continue;
            }
            if (take < 2u) take = 2;
            parents[parent_n] = make_inner(sys, level + at, take);
            if (parents[parent_n].v == 0) return none_rope();
            parent_n += 1u;
            at += take;
        }
        n = parent_n;
        for (U32 k = 0; k < n; k++) level[k] = parents[k];
    }
    return n == 1u ? level[0] : none_rope();
}

U32 line_rope_collect(TextDocumentSystem* sys, LineRopeId id, SliceLink* out, U32 cap) {
    if (sys == nullptr || id.v == 0) return 0;
    U32 stack_id[kLineTreeMaxDepth];
    U32 stack_i[kLineTreeMaxDepth];
    U32 sp = 0;
    stack_id[sp] = id.v;
    stack_i[sp] = 0;
    sp += 1u;
    U32 n = 0;
    while (sp > 0) {
        LineRopeId cur{};
        cur.v = stack_id[sp - 1u];
        if (rope_is_leaf(sys, cur)) {
            SliceLink links[3];
            U32 count = 0;
            if (!line_rope_leaf_read(sys, cur, links, 3, &count)) return n;
            for (U32 i = 0; i < count; i++) {
                if (out != nullptr && n < cap) out[n] = links[i];
                n += 1u;
            }
            sp -= 1u;
            continue;
        }
        if (!rope_is_inner(sys, cur)) return n;
        LineRopeId kids[3];
        U32 count = 0;
        if (!line_rope_inner_read(sys, cur, kids, 3, &count, nullptr, nullptr)) return n;
        if (stack_i[sp - 1u] >= count) {
            sp -= 1u;
            continue;
        }
        U32 child = kids[stack_i[sp - 1u]].v;
        stack_i[sp - 1u] += 1u;
        if (sp >= kLineTreeMaxDepth) return n;
        stack_id[sp] = child;
        stack_i[sp] = 0;
        sp += 1u;
    }
    return n;
}

U32 line_rope_read(TextDocumentSystem* sys, LineRopeId id, U32 off, U8* out, U32 cap) {
    U32 size = line_rope_size(sys, id);
    if (off >= size) return 0;
    U32 want = size - off;
    if (want > cap) want = cap;
    SliceLink slices[256];
    U32 n = line_rope_collect(sys, id, slices, 256);
    U32 seen = 0;
    U32 wrote = 0;
    ArcState state{};
    state.text = *sys;
    state.text.table.arena = &state.text.recs;
    for (U32 i = 0; i < n && wrote < want; i++) {
        if (seen + slices[i].size <= off) {
            seen += slices[i].size;
            continue;
        }
        U32 skip = off > seen ? off - seen : 0;
        U32 take = slices[i].size - skip;
        if (take > want - wrote) take = want - wrote;
        if (out != nullptr) {
            U64 got = text_rec_read(&state, slices[i].rec, slices[i].off + skip, out + wrote, take);
            if (got != take) return wrote;
        }
        wrote += take;
        seen += slices[i].size;
    }
    return wrote;
}

}
