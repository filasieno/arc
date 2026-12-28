#include "line_node.hpp"
#include "line_node_store.hpp"
#include "segment_record.hpp"

namespace piecetable3 {

static LineVecId none_vec() {
    LineVecId none{};
    return none;
}

static U8 cap_for_count(U32 count) {
    if (count <= 2u) return 2;
    if (count <= 4u) return 4;
    if (count <= 8u) return 8;
    return 16;
}

static U32 min_for_cap(U8 cap) {
    if (cap <= 2) return 1;
    return (U32)cap / 2u;
}

static bool vec_is_leaf(TextDocumentSystem* sys, LineVecId id) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return false;
    SegmentRecord kind = segment_record_kind(body);
    return kind >= SegmentRecordLineVecLeaf2 && kind <= SegmentRecordLineVecLeaf16;
}

static bool vec_is_inner(TextDocumentSystem* sys, LineVecId id) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return false;
    SegmentRecord kind = segment_record_kind(body);
    return kind >= SegmentRecordLineVecInner2 && kind <= SegmentRecordLineVecInner16;
}

static bool vec_ok(TextDocumentSystem* sys, LineVecId id) {
    return vec_is_leaf(sys, id) || vec_is_inner(sys, id);
}

static LineVecId make_leaf(TextDocumentSystem* sys, const LineLink* links, U32 count) {
    if (sys == nullptr || count == 0 || count > kLineVecCap || links == nullptr) return none_vec();
    return line_vec_leaf_create(sys, cap_for_count(count), links, count);
}

static LineVecId make_inner(TextDocumentSystem* sys, const LineVecId* kids, U32 count) {
    if (sys == nullptr || kids == nullptr || count == 0) return none_vec();
    if (count == 1u) return kids[0];
    if (count > kLineVecCap) return none_vec();
    U32 size = 0;
    U32 units = 0;
    U32 lines = 0;
    for (U32 i = 0; i < count; i++) {
        if (!vec_ok(sys, kids[i])) return none_vec();
        size += line_vec_size(sys, kids[i]);
        units += line_vec_units(sys, kids[i]);
        lines += line_vec_lines(sys, kids[i]);
    }
    return line_vec_inner_create(sys, cap_for_count(count), kids, count, size, units, lines);
}

static bool read_leaf(TextDocumentSystem* sys, LineVecId id, LineLink* links, U32* count) {
    return line_vec_leaf_read(sys, id, links, kLineVecCap, count);
}

static bool read_inner(TextDocumentSystem* sys, LineVecId id, LineVecId* kids, U32* count) {
    return line_vec_inner_read(sys, id, kids, kLineVecCap, count, nullptr, nullptr, nullptr);
}

static U32 vec_height(TextDocumentSystem* sys, LineVecId id) {
    U32 height = 0;
    LineVecId cur = id;
    while (vec_is_inner(sys, cur) && height < kLineTreeMaxDepth) {
        LineVecId kids[16];
        U32 n = 0;
        if (!read_inner(sys, cur, kids, &n) || n == 0) return height;
        cur = kids[0];
        height += 1u;
    }
    return height;
}

static LineVecId collapse_root(TextDocumentSystem* sys, LineVecId root) {
    U32 guard = 0;
    while (vec_is_inner(sys, root) && guard < kLineTreeMaxDepth) {
        guard += 1u;
        LineVecId kids[16];
        U32 n = 0;
        if (!read_inner(sys, root, kids, &n)) return none_vec();
        if (n != 1u) break;
        root = kids[0];
    }
    return root;
}

static U32 balanced_groups(U32 count, U32 cap, U32 min) {
    if (count <= cap) return 1;
    U32 groups = (count + cap - 1u) / cap;
    while (groups > 1u && count < groups * min) groups -= 1u;
    return groups;
}

static LineVecId build_level(TextDocumentSystem* sys, const LineVecId* nodes, U32 count) {
    if (sys == nullptr || nodes == nullptr || count == 0) return none_vec();
    if (count == 1u) return nodes[0];
    LineVecId level[kLineVecMaxLines];
    if (count > kLineVecMaxLines) return none_vec();
    for (U32 i = 0; i < count; i++) level[i] = nodes[i];
    U32 n = count;
    U32 guard = 0;
    while (n > 1u && guard < kLineTreeMaxDepth) {
        guard += 1u;
        U32 groups = balanced_groups(n, kLineVecCap, 2);
        LineVecId parents[kLineVecMaxLines];
        U32 begin = 0;
        for (U32 g = 0; g < groups; g++) {
            U32 take = (n - begin) / (groups - g);
            if (take < 2u) take = 2;
            if (take > kLineVecCap) take = kLineVecCap;
            U32 remain_groups = groups - g - 1u;
            if (remain_groups > 0 && n - begin - take < remain_groups * 2u) {
                take = n - begin - remain_groups * 2u;
            }
            if (take < 2u || begin + take > n) return none_vec();
            parents[g] = make_inner(sys, level + begin, take);
            if (parents[g].v == 0) return none_vec();
            begin += take;
        }
        if (begin != n) return none_vec();
        n = groups;
        for (U32 i = 0; i < n; i++) level[i] = parents[i];
    }
    return n == 1u ? collapse_root(sys, level[0]) : none_vec();
}

static bool seek_line(TextDocumentSystem* sys, LineVecId root, U32 line, LineVecPath* path, LineVecId* leaf, U32* local) {
    if (path == nullptr || leaf == nullptr || local == nullptr || !vec_ok(sys, root)) return false;
    path->depth = 0;
    LineVecId cur = root;
    U32 guard = 0;
    while (guard < kLineTreeMaxDepth) {
        guard += 1u;
        if (path->depth >= kLineTreeMaxDepth) return false;
        path->node[path->depth] = cur.v;
        if (vec_is_leaf(sys, cur)) {
            U32 count = line_vec_lines(sys, cur);
            U32 at = line < count ? line : (count == 0 ? 0 : count - 1u);
            path->child[path->depth] = at;
            path->depth += 1u;
            *leaf = cur;
            *local = at;
            return count != 0;
        }
        LineVecId kids[16];
        U32 n = 0;
        if (!read_inner(sys, cur, kids, &n) || n == 0) return false;
        U32 seen = 0;
        U32 chosen = n - 1u;
        for (U32 i = 0; i < n; i++) {
            U32 cl = line_vec_lines(sys, kids[i]);
            if (i + 1u == n || line < seen + cl) {
                chosen = i;
                line -= seen;
                break;
            }
            seen += cl;
        }
        path->child[path->depth] = chosen;
        path->depth += 1u;
        cur = kids[chosen];
    }
    return false;
}

static LineVecId rewrite_path(TextDocumentSystem* sys, const LineVecPath* path, LineVecId leaf) {
    if (path == nullptr || path->depth == 0 || leaf.v == 0) return none_vec();
    LineVecId cur = leaf;
    for (U32 d = path->depth - 1u; d > 0; d--) {
        LineVecId parent{};
        parent.v = path->node[d - 1u];
        LineVecId kids[16];
        U32 n = 0;
        if (!read_inner(sys, parent, kids, &n) || path->child[d - 1u] >= n) return none_vec();
        kids[path->child[d - 1u]] = cur;
        cur = make_inner(sys, kids, n);
        if (cur.v == 0) return none_vec();
    }
    return collapse_root(sys, cur);
}

static bool split_leaf_at(TextDocumentSystem* sys, LineVecId leaf, U32 line, LineVecId* left, LineVecId* right) {
    LineLink links[16];
    U32 count = 0;
    if (!read_leaf(sys, leaf, links, &count)) return false;
    *left = none_vec();
    *right = none_vec();
    if (line == 0) {
        *right = leaf;
        return true;
    }
    if (line >= count) {
        *left = leaf;
        return true;
    }
    *left = make_leaf(sys, links, line);
    *right = make_leaf(sys, links + line, count - line);
    return left->v != 0 && right->v != 0;
}

static LineVecId side_from_kids(TextDocumentSystem* sys, const LineVecId* kids, U32 n) {
    if (n == 0) return none_vec();
    return make_inner(sys, kids, n);
}

static bool split_inner_path(TextDocumentSystem* sys, const LineVecPath* path, LineVecId left_leaf, LineVecId right_leaf, LineVecId* left, LineVecId* right) {
    LineVecId left_part = left_leaf;
    LineVecId right_part = right_leaf;
    for (U32 d = path->depth - 1u; d > 0; d--) {
        LineVecId parent{};
        parent.v = path->node[d - 1u];
        LineVecId kids[16];
        U32 n = 0;
        if (!read_inner(sys, parent, kids, &n)) return false;
        U32 child = path->child[d - 1u];
        if (child >= n) return false;
        LineVecId left_kids[16];
        LineVecId right_kids[16];
        U32 ln = 0;
        U32 rn = 0;
        for (U32 i = 0; i < child; i++) left_kids[ln++] = kids[i];
        if (left_part.v != 0) left_kids[ln++] = left_part;
        if (right_part.v != 0) right_kids[rn++] = right_part;
        for (U32 i = child + 1u; i < n; i++) right_kids[rn++] = kids[i];
        left_part = side_from_kids(sys, left_kids, ln);
        right_part = side_from_kids(sys, right_kids, rn);
        if (ln != 0 && left_part.v == 0) return false;
        if (rn != 0 && right_part.v == 0) return false;
    }
    *left = collapse_root(sys, left_part);
    *right = collapse_root(sys, right_part);
    return true;
}

static LineVecId merge_leaves(TextDocumentSystem* sys, LineVecId left, LineVecId right) {
    LineLink links[32];
    U32 na = 0;
    U32 nb = 0;
    if (!read_leaf(sys, left, links, &na) || !read_leaf(sys, right, links + na, &nb)) return none_vec();
    if (na + nb == 0 || na + nb > kLineVecCap) return none_vec();
    return make_leaf(sys, links, na + nb);
}

static LineVecId merge_inners(TextDocumentSystem* sys, LineVecId left, LineVecId right) {
    LineVecId kids[32];
    U32 na = 0;
    U32 nb = 0;
    if (!read_inner(sys, left, kids, &na) || !read_inner(sys, right, kids + na, &nb)) return none_vec();
    if (na + nb == 0 || na + nb > kLineVecCap) return none_vec();
    return make_inner(sys, kids, na + nb);
}

static LineVecId concat_same(TextDocumentSystem* sys, LineVecId left, LineVecId right);

static LineVecId replace_edge(TextDocumentSystem* sys, LineVecId node, U32 index, LineVecId child) {
    LineVecId kids[16];
    U32 n = 0;
    if (!read_inner(sys, node, kids, &n) || index >= n || child.v == 0) return none_vec();
    kids[index] = child;
    return make_inner(sys, kids, n);
}

static LineVecId insert_split_child(TextDocumentSystem* sys, LineVecId node, U32 index, LineVecId left, LineVecId right) {
    LineVecId kids[16];
    U32 n = 0;
    if (!read_inner(sys, node, kids, &n) || index >= n) return none_vec();
    if (n + 1u <= kLineVecCap) {
        LineVecId next[16];
        U32 m = 0;
        for (U32 i = 0; i < index; i++) next[m++] = kids[i];
        next[m++] = left;
        next[m++] = right;
        for (U32 i = index + 1u; i < n; i++) next[m++] = kids[i];
        return make_inner(sys, next, m);
    }
    LineVecId all[17];
    U32 m = 0;
    for (U32 i = 0; i < index; i++) all[m++] = kids[i];
    all[m++] = left;
    all[m++] = right;
    for (U32 i = index + 1u; i < n; i++) all[m++] = kids[i];
    U32 mid = m / 2u;
    LineVecId a = make_inner(sys, all, mid);
    LineVecId b = make_inner(sys, all + mid, m - mid);
    if (a.v == 0 || b.v == 0) return none_vec();
    LineVecId roots[2] = {a, b};
    return make_inner(sys, roots, 2);
}

static LineVecId concat_into(TextDocumentSystem* sys, LineVecId tall, LineVecId extra, bool extra_on_right) {
    if (!vec_is_inner(sys, tall) || extra.v == 0) return none_vec();
    LineVecId kids[16];
    U32 n = 0;
    if (!read_inner(sys, tall, kids, &n) || n == 0) return none_vec();
    U32 index = extra_on_right ? n - 1u : 0;
    LineVecId edge = kids[index];
    LineVecId joined = extra_on_right ? concat_same(sys, edge, extra) : concat_same(sys, extra, edge);
    if (joined.v == 0) return none_vec();
    U32 edge_h = vec_height(sys, edge);
    U32 join_h = vec_height(sys, joined);
    if (join_h == edge_h) return replace_edge(sys, tall, index, joined);
    if (join_h != edge_h + 1u || !vec_is_inner(sys, joined)) return none_vec();
    LineVecId split_kids[16];
    U32 sn = 0;
    if (!read_inner(sys, joined, split_kids, &sn) || sn < 2u) return none_vec();
    if (sn == 2u) return insert_split_child(sys, tall, index, split_kids[0], split_kids[1]);
    LineVecId rebuilt[16];
    U32 m = 0;
    for (U32 i = 0; i < index; i++) rebuilt[m++] = kids[i];
    for (U32 i = 0; i < sn; i++) {
        if (m >= kLineVecCap) return none_vec();
        rebuilt[m++] = split_kids[i];
    }
    for (U32 i = index + 1u; i < n; i++) {
        if (m >= kLineVecCap) return none_vec();
        rebuilt[m++] = kids[i];
    }
    return make_inner(sys, rebuilt, m);
}

static LineVecId concat_same(TextDocumentSystem* sys, LineVecId left, LineVecId right) {
    if (left.v == 0) return right;
    if (right.v == 0) return left;
    if (!vec_ok(sys, left) || !vec_ok(sys, right)) return none_vec();
    U32 hl = vec_height(sys, left);
    U32 hr = vec_height(sys, right);
    if (hl == hr) {
        if (vec_is_leaf(sys, left) && vec_is_leaf(sys, right)) {
            U32 sum = line_vec_lines(sys, left) + line_vec_lines(sys, right);
            if (sum <= kLineVecCap) return merge_leaves(sys, left, right);
            LineVecId kids[2] = {left, right};
            return make_inner(sys, kids, 2);
        }
        if (vec_is_inner(sys, left) && vec_is_inner(sys, right)) {
            U32 sum = line_vec_count(sys, left) + line_vec_count(sys, right);
            if (sum <= kLineVecCap) return merge_inners(sys, left, right);
            LineVecId kids[2] = {left, right};
            return make_inner(sys, kids, 2);
        }
        return none_vec();
    }
    if (hl > hr) return concat_into(sys, left, right, true);
    return concat_into(sys, right, left, false);
}

static bool node_underfull(TextDocumentSystem* sys, LineVecId id, bool is_root) {
    if (is_root || !vec_ok(sys, id)) return false;
    U8 cap = line_vec_cap(sys, id);
    U32 count = line_vec_count(sys, id);
    return count < min_for_cap(cap);
}

static LineVecId borrow_leaf_right(TextDocumentSystem* sys, LineVecId left, LineVecId right, LineVecId* new_right) {
    LineLink a[17];
    LineLink b[16];
    U32 na = 0;
    U32 nb = 0;
    if (!read_leaf(sys, left, a, &na) || !read_leaf(sys, right, b, &nb) || nb == 0) return none_vec();
    a[na++] = b[0];
    for (U32 i = 1; i < nb; i++) b[i - 1u] = b[i];
    *new_right = make_leaf(sys, b, nb - 1u);
    return make_leaf(sys, a, na);
}

static LineVecId borrow_leaf_left(TextDocumentSystem* sys, LineVecId left, LineVecId right, LineVecId* new_left) {
    LineLink a[16];
    LineLink b[17];
    U32 na = 0;
    U32 nb = 0;
    if (!read_leaf(sys, left, a, &na) || !read_leaf(sys, right, b, &nb) || na == 0) return none_vec();
    for (U32 i = nb; i > 0; i--) b[i] = b[i - 1u];
    b[0] = a[na - 1u];
    *new_left = make_leaf(sys, a, na - 1u);
    return make_leaf(sys, b, nb + 1u);
}

static LineVecId borrow_inner_right(TextDocumentSystem* sys, LineVecId left, LineVecId right, LineVecId* new_right) {
    LineVecId a[17];
    LineVecId b[16];
    U32 na = 0;
    U32 nb = 0;
    if (!read_inner(sys, left, a, &na) || !read_inner(sys, right, b, &nb) || nb == 0) return none_vec();
    a[na++] = b[0];
    for (U32 i = 1; i < nb; i++) b[i - 1u] = b[i];
    *new_right = make_inner(sys, b, nb - 1u);
    return make_inner(sys, a, na);
}

static LineVecId borrow_inner_left(TextDocumentSystem* sys, LineVecId left, LineVecId right, LineVecId* new_left) {
    LineVecId a[16];
    LineVecId b[17];
    U32 na = 0;
    U32 nb = 0;
    if (!read_inner(sys, left, a, &na) || !read_inner(sys, right, b, &nb) || na == 0) return none_vec();
    for (U32 i = nb; i > 0; i--) b[i] = b[i - 1u];
    b[0] = a[na - 1u];
    *new_left = make_inner(sys, a, na - 1u);
    return make_inner(sys, b, nb + 1u);
}

static LineVecId merge_nodes(TextDocumentSystem* sys, LineVecId left, LineVecId right) {
    if (vec_is_leaf(sys, left) && vec_is_leaf(sys, right)) return merge_leaves(sys, left, right);
    if (vec_is_inner(sys, left) && vec_is_inner(sys, right)) return merge_inners(sys, left, right);
    return none_vec();
}

static bool can_merge(TextDocumentSystem* sys, LineVecId left, LineVecId right) {
    if (vec_is_leaf(sys, left) && vec_is_leaf(sys, right)) {
        return line_vec_lines(sys, left) + line_vec_lines(sys, right) <= kLineVecCap;
    }
    if (vec_is_inner(sys, left) && vec_is_inner(sys, right)) {
        return line_vec_count(sys, left) + line_vec_count(sys, right) <= kLineVecCap;
    }
    return false;
}

static LineVecId rebalance_at(TextDocumentSystem* sys, LineVecId root, U32 line) {
    if (root.v == 0) return none_vec();
    root = collapse_root(sys, root);
    if (vec_is_leaf(sys, root)) return root;
    for (U32 guard = 0; guard < 64u; guard++) {
        U32 lines = line_vec_lines(sys, root);
        if (lines == 0) return none_vec();
        if (line >= lines) line = lines - 1u;
        LineVecPath path{};
        LineVecId leaf{};
        U32 local = 0;
        if (!seek_line(sys, root, line, &path, &leaf, &local)) return none_vec();
        bool changed = false;
        for (U32 d = path.depth - 1u; d > 0; d--) {
            LineVecId node{};
            node.v = path.node[d];
            LineVecId parent{};
            parent.v = path.node[d - 1u];
            U32 index = path.child[d - 1u];
            LineVecId kids[16];
            U32 n = 0;
            if (!read_inner(sys, parent, kids, &n) || index >= n) return none_vec();
            if (d == 1u && n == 1u) break;
            if (!node_underfull(sys, node, false)) continue;
            U8 cap = line_vec_cap(sys, node);
            U32 min = min_for_cap(cap);
            if (index + 1u < n) {
                LineVecId right = kids[index + 1u];
                U32 rc = line_vec_count(sys, right);
                if (rc > min) {
                    LineVecId new_right{};
                    LineVecId new_left = vec_is_leaf(sys, node) ? borrow_leaf_right(sys, node, right, &new_right) : borrow_inner_right(sys, node, right, &new_right);
                    if (new_left.v == 0 || new_right.v == 0) return none_vec();
                    kids[index] = new_left;
                    kids[index + 1u] = new_right;
                    LineVecId next_parent = make_inner(sys, kids, n);
                    if (next_parent.v == 0) return none_vec();
                    LineVecPath up = path;
                    up.depth = d;
                    root = rewrite_path(sys, &up, next_parent);
                    if (root.v == 0) return none_vec();
                    changed = true;
                    break;
                }
                if (can_merge(sys, node, right)) {
                    LineVecId merged = merge_nodes(sys, node, right);
                    if (merged.v == 0) return none_vec();
                    LineVecId next[16];
                    U32 m = 0;
                    for (U32 i = 0; i < n; i++) {
                        if (i == index + 1u) continue;
                        next[m++] = i == index ? merged : kids[i];
                    }
                    LineVecId next_parent = make_inner(sys, next, m);
                    if (next_parent.v == 0) return none_vec();
                    LineVecPath up = path;
                    up.depth = d;
                    root = rewrite_path(sys, &up, next_parent);
                    if (root.v == 0) return none_vec();
                    changed = true;
                    break;
                }
            }
            if (index > 0) {
                LineVecId left = kids[index - 1u];
                U32 lc = line_vec_count(sys, left);
                if (lc > min) {
                    LineVecId new_left{};
                    LineVecId new_right = vec_is_leaf(sys, node) ? borrow_leaf_left(sys, left, node, &new_left) : borrow_inner_left(sys, left, node, &new_left);
                    if (new_left.v == 0 || new_right.v == 0) return none_vec();
                    kids[index - 1u] = new_left;
                    kids[index] = new_right;
                    LineVecId next_parent = make_inner(sys, kids, n);
                    if (next_parent.v == 0) return none_vec();
                    LineVecPath up = path;
                    up.depth = d;
                    root = rewrite_path(sys, &up, next_parent);
                    if (root.v == 0) return none_vec();
                    changed = true;
                    break;
                }
                if (can_merge(sys, left, node)) {
                    LineVecId merged = merge_nodes(sys, left, node);
                    if (merged.v == 0) return none_vec();
                    LineVecId next[16];
                    U32 m = 0;
                    for (U32 i = 0; i < n; i++) {
                        if (i == index) continue;
                        next[m++] = i == index - 1u ? merged : kids[i];
                    }
                    LineVecId next_parent = make_inner(sys, next, m);
                    if (next_parent.v == 0) return none_vec();
                    LineVecPath up = path;
                    up.depth = d;
                    root = rewrite_path(sys, &up, next_parent);
                    if (root.v == 0) return none_vec();
                    changed = true;
                    break;
                }
            }
        }
        root = collapse_root(sys, root);
        if (!changed) break;
    }
    return collapse_root(sys, root);
}

LineVecId line_vec_build(TextDocumentSystem* sys, const LineLink* links, U32 count) {
    if (sys == nullptr || count == 0 || count > kLineVecMaxLines || links == nullptr) return none_vec();
    if (count <= kLineVecCap) return make_leaf(sys, links, count);
    U32 leaf_count = balanced_groups(count, kLineVecCap, 8);
    LineVecId leaves[kLineVecMaxLines];
    U32 begin = 0;
    for (U32 i = 0; i < leaf_count; i++) {
        U32 n = (count - begin) / (leaf_count - i);
        if (n < 8u) n = 8;
        if (n > kLineVecCap) n = kLineVecCap;
        if (begin + n > count) n = count - begin;
        leaves[i] = make_leaf(sys, links + begin, n);
        if (leaves[i].v == 0) return none_vec();
        begin += n;
    }
    if (begin != count) return none_vec();
    return build_level(sys, leaves, leaf_count);
}

bool line_vec_line_at(TextDocumentSystem* sys, LineVecId id, U32 line, LineLink* out, U32* start_units) {
    if (out == nullptr || !vec_ok(sys, id)) return false;
    U32 lines = line_vec_lines(sys, id);
    if (line >= lines) return false;
    LineVecId cur = id;
    U32 units = 0;
    U32 guard = 0;
    while (guard < kLineTreeMaxDepth) {
        guard += 1u;
        if (vec_is_leaf(sys, cur)) {
            LineLink links[16];
            U32 count = 0;
            if (!read_leaf(sys, cur, links, &count) || line >= count) return false;
            for (U32 i = 0; i < line; i++) units += links[i].units;
            *out = links[line];
            if (start_units != nullptr) *start_units = units;
            return true;
        }
        LineVecId kids[16];
        U32 n = 0;
        if (!read_inner(sys, cur, kids, &n) || n == 0) return false;
        bool found = false;
        for (U32 i = 0; i < n; i++) {
            U32 cl = line_vec_lines(sys, kids[i]);
            if (i + 1u == n || line < cl) {
                cur = kids[i];
                found = true;
                break;
            }
            line -= cl;
            units += line_vec_units(sys, kids[i]);
        }
        if (!found) return false;
    }
    return false;
}

U32 line_vec_line_of_units(TextDocumentSystem* sys, LineVecId id, U32 units, U32* line_start) {
    if (!vec_ok(sys, id) || line_vec_lines(sys, id) == 0) {
        if (line_start != nullptr) *line_start = 0;
        return 0;
    }
    LineVecId cur = id;
    U32 line = 0;
    U32 start = 0;
    U32 guard = 0;
    while (guard < kLineTreeMaxDepth) {
        guard += 1u;
        if (vec_is_leaf(sys, cur)) {
            LineLink links[16];
            U32 count = 0;
            if (!read_leaf(sys, cur, links, &count) || count == 0) {
                if (line_start != nullptr) *line_start = start;
                return line;
            }
            U32 local = 0;
            for (U32 i = 0; i < count; i++) {
                if (i + 1u == count || units < local + links[i].units) {
                    if (line_start != nullptr) *line_start = start + local;
                    return line + i;
                }
                local += links[i].units;
            }
            if (line_start != nullptr) *line_start = start + local;
            return line + count - 1u;
        }
        LineVecId kids[16];
        U32 n = 0;
        if (!read_inner(sys, cur, kids, &n) || n == 0) break;
        bool found = false;
        for (U32 i = 0; i < n; i++) {
            U32 cu = line_vec_units(sys, kids[i]);
            if (i + 1u == n || units < cu) {
                cur = kids[i];
                found = true;
                break;
            }
            units -= cu;
            start += cu;
            line += line_vec_lines(sys, kids[i]);
        }
        if (!found) break;
    }
    if (line_start != nullptr) *line_start = start;
    return line;
}

U32 line_vec_collect(TextDocumentSystem* sys, LineVecId id, LineLink* out, U32 cap) {
    if (!vec_ok(sys, id)) return 0;
    U32 stack_id[kLineTreeMaxDepth];
    U32 stack_i[kLineTreeMaxDepth];
    U32 sp = 0;
    stack_id[sp] = id.v;
    stack_i[sp] = 0;
    sp += 1u;
    U32 n = 0;
    while (sp > 0) {
        LineVecId cur{};
        cur.v = stack_id[sp - 1u];
        if (vec_is_leaf(sys, cur)) {
            LineLink links[16];
            U32 count = 0;
            if (!read_leaf(sys, cur, links, &count)) return 0;
            for (U32 i = 0; i < count; i++) {
                if (out != nullptr && n < cap) out[n] = links[i];
                n += 1u;
            }
            sp -= 1u;
            continue;
        }
        LineVecId kids[16];
        U32 count = 0;
        if (!read_inner(sys, cur, kids, &count)) return 0;
        if (stack_i[sp - 1u] >= count) {
            sp -= 1u;
            continue;
        }
        LineVecId child = kids[stack_i[sp - 1u]];
        stack_i[sp - 1u] += 1u;
        if (sp >= kLineTreeMaxDepth) return n;
        stack_id[sp] = child.v;
        stack_i[sp] = 0;
        sp += 1u;
    }
    return n;
}

bool line_vec_split(TextDocumentSystem* sys, LineVecId root, U32 line, LineVecId* left, LineVecId* right) {
    if (left == nullptr || right == nullptr) return false;
    *left = none_vec();
    *right = none_vec();
    if (root.v == 0) return true;
    if (!vec_ok(sys, root)) return false;
    U32 count = line_vec_lines(sys, root);
    if (line == 0) {
        *right = root;
        return true;
    }
    if (line >= count) {
        *left = root;
        return true;
    }
    LineVecPath path{};
    LineVecId leaf{};
    U32 local = 0;
    if (!seek_line(sys, root, line, &path, &leaf, &local)) return false;
    LineVecId left_leaf{};
    LineVecId right_leaf{};
    if (!split_leaf_at(sys, leaf, local, &left_leaf, &right_leaf)) return false;
    if (path.depth == 1u) {
        *left = left_leaf;
        *right = right_leaf;
        return left->v != 0 && right->v != 0;
    }
    if (!split_inner_path(sys, &path, left_leaf, right_leaf, left, right)) return false;
    if (left->v != 0) *left = rebalance_at(sys, *left, line == 0 ? 0 : line - 1u);
    if (right->v != 0) *right = rebalance_at(sys, *right, 0);
    return left->v != 0 && right->v != 0;
}

LineVecId line_vec_concat(TextDocumentSystem* sys, LineVecId left, LineVecId right) {
    if (sys == nullptr) return none_vec();
    if (left.v == 0) return right;
    if (right.v == 0) return left;
    LineVecId joined = concat_same(sys, left, right);
    if (joined.v == 0) return none_vec();
    U32 at = line_vec_lines(sys, left);
    if (at > 0) at -= 1u;
    return rebalance_at(sys, joined, at);
}

LineVecId line_vec_replace_span(TextDocumentSystem* sys, LineVecId root, U32 start_line, U32 end_line, const LineLink* links, U32 count) {
    if (sys == nullptr) return none_vec();
    if (count != 0 && links == nullptr) return none_vec();
    if (count > kLineVecMaxLines) return none_vec();
    if (root.v == 0) return line_vec_build(sys, links, count);
    if (!vec_ok(sys, root)) return none_vec();
    U32 n = line_vec_lines(sys, root);
    if (n == 0) return line_vec_build(sys, links, count);
    if (start_line > n) start_line = n;
    if (end_line >= n) end_line = n - 1u;
    LineVecId left{};
    LineVecId rest{};
    if (start_line == n) {
        left = root;
        rest = none_vec();
    } else if (!line_vec_split(sys, root, start_line, &left, &rest)) {
        return none_vec();
    }
    LineVecId mid{};
    LineVecId right{};
    if (rest.v == 0) {
        right = none_vec();
    } else if (end_line < start_line) {
        right = rest;
    } else {
        U32 drop = end_line - start_line + 1u;
        if (!line_vec_split(sys, rest, drop, &mid, &right)) return none_vec();
    }
    LineVecId repl = count == 0 ? none_vec() : line_vec_build(sys, links, count);
    if (count != 0 && repl.v == 0) return none_vec();
    LineVecId joined = line_vec_concat(sys, left, repl);
    if (left.v != 0 && repl.v != 0 && joined.v == 0) return none_vec();
    if (left.v == 0 && repl.v == 0) joined = none_vec();
    LineVecId out = line_vec_concat(sys, joined, right);
    if ((joined.v != 0 || right.v != 0) && out.v == 0 && !(joined.v == 0 && right.v == 0)) return none_vec();
    if (out.v == 0) return none_vec();
    return rebalance_at(sys, out, start_line < line_vec_lines(sys, out) ? start_line : line_vec_lines(sys, out) - 1u);
}

}
