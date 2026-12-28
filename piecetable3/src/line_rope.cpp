#include "line_node.hpp"
#include "line_node_store.hpp"
#include "segment_record.hpp"
#include "segment_record_store.hpp"
#include "text_node_hdl_pool.hpp"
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

static bool rope_owned(TextDocumentSystem* sys, LineRopeId id) {
    if (sys == nullptr || sys->write_version == 0 || id.v == 0) return false;
    TextNodeHdl hdl = segment_record_hdl(sys, id.v);
    return text_node_hdl_stamp(sys->hdls, hdl) == sys->write_version;
}

static LineRopeId make_leaf(TextDocumentSystem* sys, const SliceLink* slices, U32 count) {
    if (count == 0 || count > 3u) return none_rope();
    return line_rope_leaf_create(sys, (U8)count, slices, count);
}

static LineRopeId make_inner(TextDocumentSystem* sys, const LineRopeId* kids, U32 count) {
    if (count == 1u) return kids[0];
    if (count < 2u || count > 3u) return none_rope();
    U32 size = 0;
    U32 units = 0;
    for (U32 i = 0; i < count; i++) {
        size += line_rope_size(sys, kids[i]);
        units += line_rope_code_point_size(sys, kids[i]);
    }
    return line_rope_inner_create(sys, (U8)count, kids, count, size, units);
}

static LineRopeId keep_leaf(TextDocumentSystem* sys, LineRopeId id, const SliceLink* slices, U32 count) {
    if (count == 0) return none_rope();
    if (id.v != 0 && rope_owned(sys, id) && line_rope_leaf_rewrite(sys, id, (U8)count, slices, count)) return id;
    return make_leaf(sys, slices, count);
}

static LineRopeId keep_inner(TextDocumentSystem* sys, LineRopeId id, const LineRopeId* kids, U32 count) {
    if (count == 1u) return kids[0];
    if (count < 2u || count > 3u) return none_rope();
    U32 size = 0;
    U32 units = 0;
    for (U32 i = 0; i < count; i++) {
        size += line_rope_size(sys, kids[i]);
        units += line_rope_code_point_size(sys, kids[i]);
    }
    if (id.v != 0 && rope_owned(sys, id) && line_rope_inner_rewrite(sys, id, (U8)count, kids, count, size, units)) return id;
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
            cur = keep_inner(sys, parent, next, n);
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
    if (n <= 3u) return keep_leaf(sys, leaf, next, n);
    U32 left_n = 2u;
    LineRopeId left = keep_leaf(sys, leaf, next, left_n);
    *extra = make_leaf(sys, next + left_n, n - left_n);
    if (left.v == 0 || extra->v == 0) return none_rope();
    return left;
}

static void split_leaf_at(TextDocumentSystem* sys, LineRopeId leaf, U32 local, LineRopeId* left, LineRopeId* right) {
    *left = none_rope();
    *right = none_rope();
    SliceLink have[3];
    U32 count = 0;
    if (!line_rope_leaf_read(sys, leaf, have, 3, &count)) return;
    SliceLink left_slices[4];
    SliceLink right_slices[4];
    U32 left_n = 0;
    U32 right_n = 0;
    U32 seen = 0;
    for (U32 i = 0; i < count; i++) {
        U32 end = seen + have[i].size;
        if (end <= local) {
            left_slices[left_n++] = have[i];
        } else if (seen >= local) {
            right_slices[right_n++] = have[i];
        } else {
            U32 prefix = local - seen;
            U32 suffix = have[i].size - prefix;
            if (prefix != 0) {
                left_slices[left_n] = have[i];
                left_slices[left_n].size = prefix;
                left_slices[left_n].code_point_size = 0;
                left_n += 1u;
            }
            if (suffix != 0) {
                right_slices[right_n] = have[i];
                right_slices[right_n].off = have[i].off + prefix;
                right_slices[right_n].size = suffix;
                right_slices[right_n].code_point_size = 0;
                right_n += 1u;
            }
        }
        seen = end;
    }
    if (left_n != 0) *left = keep_leaf(sys, leaf, left_slices, left_n);
    if (right_n != 0) *right = left_n == 0 ? keep_leaf(sys, leaf, right_slices, right_n) : make_leaf(sys, right_slices, right_n);
}

static LineRopeId collapse_root(TextDocumentSystem* sys, LineRopeId root) {
    while (rope_is_inner(sys, root)) {
        LineRopeId kids[3];
        U32 n = 0;
        if (!line_rope_inner_read(sys, root, kids, 3, &n, nullptr, nullptr) || n != 1u) break;
        root = kids[0];
    }
    return root;
}

static LineRopeId side_from_kids(TextDocumentSystem* sys, const LineRopeId* kids, U32 n) {
    if (n == 0) return none_rope();
    return make_inner(sys, kids, n);
}

static LineRopeId merge_leaves(TextDocumentSystem* sys, LineRopeId left, LineRopeId right) {
    SliceLink links[6];
    U32 na = 0;
    U32 nb = 0;
    if (!line_rope_leaf_read(sys, left, links, 3, &na) || !line_rope_leaf_read(sys, right, links + na, 3, &nb)) return none_rope();
    return make_leaf(sys, links, na + nb);
}

static LineRopeId merge_inners(TextDocumentSystem* sys, LineRopeId left, LineRopeId right) {
    LineRopeId kids[6];
    U32 na = 0;
    U32 nb = 0;
    if (!line_rope_inner_read(sys, left, kids, 3, &na, nullptr, nullptr) || !line_rope_inner_read(sys, right, kids + na, 3, &nb, nullptr, nullptr)) return none_rope();
    return make_inner(sys, kids, na + nb);
}

static LineRopeId replace_edge(TextDocumentSystem* sys, LineRopeId node, U32 index, LineRopeId child) {
    LineRopeId kids[3];
    U32 n = 0;
    if (!line_rope_inner_read(sys, node, kids, 3, &n, nullptr, nullptr) || index >= n) return none_rope();
    kids[index] = child;
    return keep_inner(sys, node, kids, n);
}

static LineRopeId insert_split_child(TextDocumentSystem* sys, LineRopeId node, U32 index, LineRopeId left, LineRopeId right) {
    LineRopeId kids[3];
    U32 n = 0;
    if (!line_rope_inner_read(sys, node, kids, 3, &n, nullptr, nullptr) || index >= n) return none_rope();
    LineRopeId next[4];
    U32 m = 0;
    for (U32 i = 0; i < index; i++) next[m++] = kids[i];
    next[m++] = left;
    next[m++] = right;
    for (U32 i = index + 1u; i < n; i++) next[m++] = kids[i];
    if (m <= 3u) return keep_inner(sys, node, next, m);
    LineRopeId a = make_inner(sys, next, 2);
    LineRopeId b = make_inner(sys, next + 2, 2);
    if (a.v == 0 || b.v == 0) return none_rope();
    LineRopeId roots[2] = {a, b};
    return make_inner(sys, roots, 2);
}

static LineRopeId join_equal_height(TextDocumentSystem* sys, LineRopeId left, LineRopeId right) {
    if (rope_is_leaf(sys, left) && rope_is_leaf(sys, right)) {
        SliceLink a[3];
        SliceLink b[3];
        U32 na = 0;
        U32 nb = 0;
        if (!line_rope_leaf_read(sys, left, a, 3, &na) || !line_rope_leaf_read(sys, right, b, 3, &nb)) return none_rope();
        if (na + nb <= 3u) return merge_leaves(sys, left, right);
        LineRopeId kids[2] = {left, right};
        return make_inner(sys, kids, 2);
    }
    if (rope_is_inner(sys, left) && rope_is_inner(sys, right)) {
        U32 sum = 0;
        U32 na = 0;
        U32 nb = 0;
        LineRopeId kids[3];
        if (!line_rope_inner_read(sys, left, kids, 3, &na, nullptr, nullptr) || !line_rope_inner_read(sys, right, kids, 3, &nb, nullptr, nullptr)) return none_rope();
        sum = na + nb;
        if (sum <= 3u) return merge_inners(sys, left, right);
        LineRopeId pair[2] = {left, right};
        return make_inner(sys, pair, 2);
    }
    return none_rope();
}

static LineRopeId attach_joined(TextDocumentSystem* sys, LineRopeId node, U32 index, LineRopeId joined, U32 old_h) {
    if (joined.v == 0) return none_rope();
    if (line_rope_height(sys, joined) == old_h) return replace_edge(sys, node, index, joined);
    LineRopeId split_kids[3];
    U32 sn = 0;
    if (!rope_is_inner(sys, joined) || !line_rope_inner_read(sys, joined, split_kids, 3, &sn, nullptr, nullptr) || sn != 2u) return none_rope();
    return insert_split_child(sys, node, index, split_kids[0], split_kids[1]);
}

static LineRopeId rope_concat(TextDocumentSystem* sys, LineRopeId left, LineRopeId right) {
    if (left.v == 0) return right;
    if (right.v == 0) return left;
    U32 hl = line_rope_height(sys, left);
    U32 hr = line_rope_height(sys, right);
    if (hl == hr) return join_equal_height(sys, left, right);
    bool extra_on_right = hl > hr;
    LineRopeId tall = extra_on_right ? left : right;
    LineRopeId extra = extra_on_right ? right : left;
    U32 extra_h = extra_on_right ? hr : hl;
    LineRopeId path_node[kLineTreeMaxDepth];
    LineRopeId path_child[kLineTreeMaxDepth];
    U32 path_index[kLineTreeMaxDepth];
    U32 sp = 0;
    LineRopeId cur = tall;
    while (line_rope_height(sys, cur) > extra_h + 1u) {
        LineRopeId kids[3];
        U32 n = 0;
        if (!line_rope_inner_read(sys, cur, kids, 3, &n, nullptr, nullptr) || n == 0) return none_rope();
        U32 index = extra_on_right ? n - 1u : 0;
        if (sp >= kLineTreeMaxDepth) return none_rope();
        path_node[sp] = cur;
        path_child[sp] = kids[index];
        path_index[sp] = index;
        sp += 1u;
        cur = kids[index];
    }
    LineRopeId kids[3];
    U32 n = 0;
    if (!line_rope_inner_read(sys, cur, kids, 3, &n, nullptr, nullptr) || n == 0) return none_rope();
    U32 index = extra_on_right ? n - 1u : 0;
    LineRopeId edge = kids[index];
    LineRopeId joined = extra_on_right ? join_equal_height(sys, edge, extra) : join_equal_height(sys, extra, edge);
    LineRopeId rebuilt = attach_joined(sys, cur, index, joined, line_rope_height(sys, edge));
    while (sp > 0) {
        sp -= 1u;
        rebuilt = attach_joined(sys, path_node[sp], path_index[sp], rebuilt, line_rope_height(sys, path_child[sp]));
    }
    return collapse_root(sys, rebuilt);
}

static LineRopeId rope_join(TextDocumentSystem* sys, LineRopeId left, LineRopeId right) {
    return rope_concat(sys, left, right);
}

static LineRopeId rope_append(TextDocumentSystem* sys, LineRopeId rope, SliceLink slice) {
    LineRopeId leaf = make_leaf(sys, &slice, 1);
    if (leaf.v == 0) return none_rope();
    return rope_concat(sys, rope, leaf);
}

static void split_inner_path(TextDocumentSystem* sys, const LineRopePath* path, LineRopeId left_leaf, LineRopeId right_leaf, LineRopeId* left, LineRopeId* right) {
    LineRopeId left_part = left_leaf;
    LineRopeId right_part = right_leaf;
    for (U32 d = path->depth - 1u; d > 0; d--) {
        LineRopeId parent{};
        parent.v = path->node[d - 1u];
        LineRopeId kids[3];
        U32 n = 0;
        if (!line_rope_inner_read(sys, parent, kids, 3, &n, nullptr, nullptr)) {
            *left = none_rope();
            *right = none_rope();
            return;
        }
        U32 child = path->child[d - 1u];
        LineRopeId left_side = side_from_kids(sys, kids, child);
        LineRopeId right_side = side_from_kids(sys, kids + child + 1u, n - child - 1u);
        if (left_part.v == 0) left_part = left_side;
        else if (left_side.v != 0) left_part = rope_join(sys, left_side, left_part);
        if (right_side.v != 0) right_part = rope_join(sys, right_part, right_side);
    }
    *left = collapse_root(sys, left_part);
    *right = collapse_root(sys, right_part);
}

static bool rope_split(TextDocumentSystem* sys, LineRopeId root, U32 off, LineRopeId* left, LineRopeId* right) {
    if (left == nullptr || right == nullptr) return false;
    *left = none_rope();
    *right = none_rope();
    if (root.v == 0) return off == 0;
    U32 size = line_rope_size(sys, root);
    if (off == 0) {
        *right = root;
        return true;
    }
    if (off >= size) {
        *left = root;
        return true;
    }
    LineRopePath path{};
    LineRopeId leaf{};
    U32 local = 0;
    if (!rope_seek(sys, root, off, &path, &leaf, &local)) return false;
    LineRopeId left_leaf{};
    LineRopeId right_leaf{};
    split_leaf_at(sys, leaf, local, &left_leaf, &right_leaf);
    if (path.depth == 1u) {
        *left = left_leaf;
        *right = right_leaf;
        return true;
    }
    split_inner_path(sys, &path, left_leaf, right_leaf, left, right);
    return left->v != 0 || right->v != 0;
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
    if (off == line_rope_size(sys, rope)) return rope_append(sys, rope, slice);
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
    if (off == 0 && len == size) return none_rope();
    LineRopeId left{};
    LineRopeId mid{};
    LineRopeId right{};
    LineRopeId rest{};
    if (!rope_split(sys, rope, off, &left, &rest)) return none_rope();
    if (!rope_split(sys, rest, len, &mid, &right)) return none_rope();
    return rope_join(sys, left, right);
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
    U32 stack_id[kLineTreeMaxDepth];
    U32 stack_i[kLineTreeMaxDepth];
    U32 sp = 0;
    stack_id[sp] = id.v;
    stack_i[sp] = 0;
    sp += 1u;
    U32 seen = 0;
    U32 wrote = 0;
    ArcState state{};
    state.text = *sys;
    state.text.table.arena = &state.text.recs;
    while (sp > 0 && wrote < want) {
        LineRopeId cur{};
        cur.v = stack_id[sp - 1u];
        if (rope_is_leaf(sys, cur)) {
            SliceLink links[3];
            U32 count = 0;
            if (!line_rope_leaf_read(sys, cur, links, 3, &count)) return wrote;
            for (U32 i = 0; i < count && wrote < want; i++) {
                if (seen + links[i].size <= off) {
                    seen += links[i].size;
                    continue;
                }
                U32 skip = off > seen ? off - seen : 0;
                U32 take = links[i].size - skip;
                if (take > want - wrote) take = want - wrote;
                if (out != nullptr) {
                    U64 got = text_rec_read(&state, links[i].rec, links[i].off + skip, out + wrote, take);
                    if (got != take) return wrote;
                }
                wrote += take;
                seen += links[i].size;
            }
            sp -= 1u;
            continue;
        }
        if (!rope_is_inner(sys, cur)) return wrote;
        LineRopeId kids[3];
        U32 count = 0;
        if (!line_rope_inner_read(sys, cur, kids, 3, &count, nullptr, nullptr)) return wrote;
        if (stack_i[sp - 1u] >= count) {
            sp -= 1u;
            continue;
        }
        U32 child = kids[stack_i[sp - 1u]].v;
        stack_i[sp - 1u] += 1u;
        if (sp >= kLineTreeMaxDepth) return wrote;
        stack_id[sp] = child;
        stack_i[sp] = 0;
        sp += 1u;
    }
    return wrote;
}

}
