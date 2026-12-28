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
    return kind >= SegmentRecordSealedLine && kind <= SegmentRecordLineRopeLeaf3;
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
        units += line_rope_code_point_size(sys, kids[i]);
    }
    return line_rope_inner_create(sys, (U8)count, kids, count, size, units);
}

static bool slice_ok(TextDocumentSystem* sys, SliceLink slice) {
    LineRopeId probe = line_rope_from_slice(sys, slice.rec, slice.off, slice.size);
    return probe.v != 0;
}

static bool rope_seek(TextDocumentSystem* sys, LineRopeId root, U32 off, LineRopePath* path, LineRopeId* leaf, U32* local) {
    if (path == nullptr || leaf == nullptr || local == nullptr || root.v == 0) return false;
    U32 size = line_rope_size(sys, root);
    if (off > size) return false;
    path->depth = 0;
    LineRopeId cur = root;
    U32 remain = off;
    while (rope_is_inner(sys, cur)) {
        LineRopeId kids[3];
        U32 count = 0;
        if (!line_rope_inner_read(sys, cur, kids, 3, &count, nullptr, nullptr) || count == 0) return false;
        U32 pick = count - 1u;
        for (U32 i = 0; i < count; i++) {
            U32 sz = line_rope_size(sys, kids[i]);
            if (remain < sz || i + 1u == count) {
                pick = i;
                break;
            }
            remain -= sz;
        }
        if (path->depth >= kLineTreeMaxDepth) return false;
        path->node[path->depth] = cur.v;
        path->child[path->depth] = pick;
        path->depth += 1u;
        cur = kids[pick];
    }
    if (!rope_is_leaf(sys, cur)) return false;
    if (path->depth >= kLineTreeMaxDepth) return false;
    path->node[path->depth] = cur.v;
    path->child[path->depth] = 0;
    path->depth += 1u;
    *leaf = cur;
    *local = remain;
    return true;
}

static LineRopeId rewrite_path(TextDocumentSystem* sys, const LineRopePath* path, LineRopeId child, LineRopeId extra) {
    LineRopeId cur = child;
    LineRopeId more = extra;
    if (path->depth == 0) return none_rope();
    U32 d = path->depth - 1u;
    while (d > 0) {
        d -= 1u;
        LineRopeId parent{};
        parent.v = path->node[d];
        LineRopeId kids[3];
        U32 count = 0;
        if (!line_rope_inner_read(sys, parent, kids, 3, &count, nullptr, nullptr)) return none_rope();
        U32 at = path->child[d];
        if (at >= count) return none_rope();
        LineRopeId next[4];
        U32 n = 0;
        for (U32 i = 0; i < count; i++) {
            next[n++] = i == at ? cur : kids[i];
            if (i == at && more.v != 0) next[n++] = more;
        }
        more = none_rope();
        if (n <= 3u) {
            cur = make_inner(sys, next, n);
            if (cur.v == 0) return none_rope();
        } else {
            cur = make_inner(sys, next, 2);
            more = make_inner(sys, next + 2, 2);
            if (cur.v == 0 || more.v == 0) return none_rope();
        }
    }
    if (more.v == 0) return cur;
    LineRopeId roots[2] = {cur, more};
    return make_inner(sys, roots, 2);
}

static LineRopeId leaf_with_insert(TextDocumentSystem* sys, LineRopeId leaf, U32 local, SliceLink slice, LineRopeId* extra) {
    *extra = none_rope();
    SliceLink have[3];
    U32 count = 0;
    if (!line_rope_leaf_read(sys, leaf, have, 3, &count)) return none_rope();
    SliceLink next[6];
    U32 n = 0;
    U32 seen = 0;
    bool placed = false;
    for (U32 i = 0; i < count; i++) {
        if (!placed && local == seen) {
            next[n++] = slice;
            placed = true;
        }
        if (!placed && local > seen && local < seen + have[i].size) {
            U32 prefix = local - seen;
            U32 suffix = have[i].size - prefix;
            if (prefix != 0) {
                next[n] = have[i];
                next[n].size = prefix;
                next[n].code_point_size = 0;
                n += 1u;
            }
            next[n++] = slice;
            if (suffix != 0) {
                next[n] = have[i];
                next[n].off = have[i].off + prefix;
                next[n].size = suffix;
                next[n].code_point_size = 0;
                n += 1u;
            }
            placed = true;
        } else {
            next[n++] = have[i];
        }
        seen += have[i].size;
    }
    if (!placed) next[n++] = slice;
    if (n <= 3u) return make_leaf(sys, next, n);
    U32 left_n = n == 4u ? 2u : 2u;
    if (n == 5u) left_n = 2u;
    LineRopeId left = make_leaf(sys, next, left_n);
    *extra = make_leaf(sys, next + left_n, n - left_n);
    if (left.v == 0 || extra->v == 0) return none_rope();
    return left;
}

LineRopeId line_rope_build(TextDocumentSystem* sys, const SliceLink* slices, U32 count) {
    if (sys == nullptr || slices == nullptr || count == 0) return none_rope();
    if (count <= 3u) return make_leaf(sys, slices, count);
    LineRopeId level[kLineRopeMaxSlices];
    U32 n = 0;
    U32 i = 0;
    while (i < count && n < kLineRopeMaxSlices) {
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
        LineRopeId parents[kLineRopeMaxSlices];
        U32 parent_n = 0;
        U32 at = 0;
        while (at < n && parent_n < kLineRopeMaxSlices) {
            U32 take = 3;
            if (n - at < take) take = n - at;
            if (take == 1u && parent_n > 0) {
                parents[parent_n - 1u] = make_inner(sys, level + at - 3u, 2);
                if (parents[parent_n - 1u].v == 0) return none_rope();
                parents[parent_n] = make_inner(sys, level + at - 1u, 2);
                if (parents[parent_n].v == 0) return none_rope();
                parent_n += 1u;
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

LineRopeId line_rope_insert(TextDocumentSystem* sys, LineRopeId rope, U32 off, SliceLink slice) {
    if (sys == nullptr || !slice_ok(sys, slice)) return none_rope();
    if (rope.v == 0) {
        if (off != 0) return none_rope();
        return make_leaf(sys, &slice, 1);
    }
    LineRopePath path{};
    LineRopeId leaf{};
    U32 local = 0;
    if (!rope_seek(sys, rope, off, &path, &leaf, &local)) return none_rope();
    LineRopeId extra{};
    LineRopeId next = leaf_with_insert(sys, leaf, local, slice, &extra);
    if (next.v == 0) return none_rope();
    if (path.depth == 1u) {
        if (extra.v == 0) return next;
        LineRopeId roots[2] = {next, extra};
        return make_inner(sys, roots, 2);
    }
    return rewrite_path(sys, &path, next, extra);
}

LineRopeId line_rope_delete(TextDocumentSystem* sys, LineRopeId rope, U32 off, U32 len) {
    if (sys == nullptr) return none_rope();
    if (rope.v == 0) return none_rope();
    U32 size = line_rope_size(sys, rope);
    if (off > size || len > size - off) return none_rope();
    if (len == 0) return rope;
    SliceLink have[kLineRopeMaxSlices];
    U32 n = line_rope_collect(sys, rope, have, kLineRopeMaxSlices);
    if (n > kLineRopeMaxSlices) return none_rope();
    SliceLink next[kLineRopeMaxSlices];
    U32 m = 0;
    U32 seen = 0;
    U32 end = off + len;
    for (U32 i = 0; i < n; i++) {
        U32 slice_end = seen + have[i].size;
        if (slice_end <= off || seen >= end) {
            next[m++] = have[i];
        } else {
            if (seen < off) {
                next[m] = have[i];
                next[m].size = off - seen;
                next[m].code_point_size = 0;
                m += 1u;
            }
            if (slice_end > end) {
                next[m] = have[i];
                next[m].off = have[i].off + (end - seen);
                next[m].size = slice_end - end;
                next[m].code_point_size = 0;
                m += 1u;
            }
        }
        seen = slice_end;
    }
    if (m == 0) return none_rope();
    return line_rope_build(sys, next, m);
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
    SliceLink slices[kLineRopeMaxSlices];
    U32 n = line_rope_collect(sys, id, slices, kLineRopeMaxSlices);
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
