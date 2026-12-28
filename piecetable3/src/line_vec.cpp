#include "line_node.hpp"
#include "line_node_store.hpp"
#include "segment_record.hpp"
#include "text_node_hdl_pool.hpp"
#include "text_rec_store.hpp"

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

static U32 line_vec_min() {
    return kLineVecCap / 2u;
}

static bool vec_is_leaf(TextDocumentSystem* sys, LineVecId id) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return false;
    SegmentRecord kind = segment_record_kind(body);
    return kind == SegmentRecordLineVecLeaf2 || kind == SegmentRecordLineVecLeaf4 || kind == SegmentRecordLineVecLeaf8 || kind == SegmentRecordLineVecLeaf16;
}

static bool vec_is_inner(TextDocumentSystem* sys, LineVecId id) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return false;
    SegmentRecord kind = segment_record_kind(body);
    return kind == SegmentRecordLineVecInner2 || kind == SegmentRecordLineVecInner4 || kind == SegmentRecordLineVecInner8 || kind == SegmentRecordLineVecInner16;
}

static bool vec_ok(TextDocumentSystem* sys, LineVecId id) {
    return vec_is_leaf(sys, id) || vec_is_inner(sys, id);
}

static bool vec_owned(TextDocumentSystem* sys, LineVecId id) {
    if (sys->write_version == 0) return false;
    TextNodeHdl hdl = segment_record_hdl(sys, id.v);
    return text_node_hdl_stamp(sys->hdls, hdl) == sys->write_version;
}

static LineVecId make_leaf(TextDocumentSystem* sys, const LineLink* links, U32 count) {
    return line_vec_leaf_create(sys, cap_for_count(count), links, count);
}

static LineVecId rewrite_leaf(TextDocumentSystem* sys, LineVecId id, const LineLink* links, U32 count) {
    if (!vec_owned(sys, id)) return make_leaf(sys, links, count);
    if (!line_vec_leaf_rewrite(sys, id, cap_for_count(count), links, count)) return none_vec();
    return id;
}

static void inner_sums(TextDocumentSystem* sys, const LineVecId* kids, U32 count, U32* size, U32* units, U32* lines) {
    *size = 0;
    *units = 0;
    *lines = 0;
    for (U32 i = 0; i < count; i++) {
        *size += line_vec_size(sys, kids[i]);
        *units += line_vec_units(sys, kids[i]);
        *lines += line_vec_lines(sys, kids[i]);
    }
}

static LineVecId make_inner_keep(TextDocumentSystem* sys, const LineVecId* kids, U32 count) {
    U32 size = 0;
    U32 units = 0;
    U32 lines = 0;
    inner_sums(sys, kids, count, &size, &units, &lines);
    return line_vec_inner_create(sys, cap_for_count(count), kids, count, size, units, lines);
}

static LineVecId rewrite_inner_keep(TextDocumentSystem* sys, LineVecId id, const LineVecId* kids, U32 count) {
    if (!vec_owned(sys, id)) return make_inner_keep(sys, kids, count);
    U32 size = 0;
    U32 units = 0;
    U32 lines = 0;
    inner_sums(sys, kids, count, &size, &units, &lines);
    if (!line_vec_inner_rewrite(sys, id, cap_for_count(count), kids, count, size, units, lines)) return none_vec();
    return id;
}

static LineVecId make_inner(TextDocumentSystem* sys, const LineVecId* kids, U32 count) {
    if (count == 1u) return kids[0];
    return make_inner_keep(sys, kids, count);
}

static void read_leaf(TextDocumentSystem* sys, LineVecId id, LineLink* links, U32* count) {
    line_vec_leaf_read(sys, id, links, kLineVecCap, count);
}

static void read_inner(TextDocumentSystem* sys, LineVecId id, LineVecId* kids, U32* count) {
    line_vec_inner_read(sys, id, kids, kLineVecCap, count, nullptr, nullptr, nullptr);
}

static U32 vec_height(TextDocumentSystem* sys, LineVecId id) {
    U32 height = 0;
    LineVecId cur = id;
    while (vec_is_inner(sys, cur)) {
        LineVecId kids[16];
        U32 n = 0;
        read_inner(sys, cur, kids, &n);
        cur = kids[0];
        height += 1u;
    }
    return height;
}

static LineVecId collapse_root(TextDocumentSystem* sys, LineVecId root) {
    while (vec_is_inner(sys, root)) {
        LineVecId kids[16];
        U32 n = 0;
        read_inner(sys, root, kids, &n);
        if (n != 1u) break;
        root = kids[0];
    }
    return root;
}

static U32 balanced_groups(U32 count, U32 cap) {
    return (count + cap - 1u) / cap;
}

static LineVecId concat_same(TextDocumentSystem* sys, LineVecId left, LineVecId right);

static void seek_line(TextDocumentSystem* sys, LineVecId root, U32 line, LineVecPath* path, LineVecId* leaf, U32* local) {
    path->depth = 0;
    LineVecId cur = root;
    while (vec_is_inner(sys, cur)) {
        path->node[path->depth] = cur.v;
        LineVecId kids[16];
        U32 n = 0;
        read_inner(sys, cur, kids, &n);
        U32 seen = 0;
        U32 chosen = 0;
        while (chosen + 1u < n && line >= seen + line_vec_lines(sys, kids[chosen])) {
            seen += line_vec_lines(sys, kids[chosen]);
            chosen += 1u;
        }
        path->child[path->depth] = chosen;
        path->depth += 1u;
        line -= seen;
        cur = kids[chosen];
    }
    path->node[path->depth] = cur.v;
    path->child[path->depth] = line;
    path->depth += 1u;
    *leaf = cur;
    *local = line;
}

static LineVecId rewrite_path(TextDocumentSystem* sys, const LineVecPath* path, LineVecId leaf) {
    LineVecId cur = leaf;
    for (U32 d = path->depth - 1u; d > 0; d--) {
        LineVecId parent{};
        parent.v = path->node[d - 1u];
        LineVecId kids[16];
        U32 n = 0;
        read_inner(sys, parent, kids, &n);
        kids[path->child[d - 1u]] = cur;
        cur = rewrite_inner_keep(sys, parent, kids, n);
    }
    return cur;
}

static void split_leaf_at(TextDocumentSystem* sys, LineVecId leaf, U32 line, LineVecId* left, LineVecId* right) {
    LineLink links[16];
    U32 count = 0;
    read_leaf(sys, leaf, links, &count);
    *left = none_vec();
    *right = none_vec();
    if (line == 0) {
        *right = leaf;
        return;
    }
    *left = make_leaf(sys, links, line);
    *right = make_leaf(sys, links + line, count - line);
}

static LineVecId side_from_kids(TextDocumentSystem* sys, const LineVecId* kids, U32 n) {
    if (n == 0) return none_vec();
    return make_inner(sys, kids, n);
}

static void split_inner_path(TextDocumentSystem* sys, const LineVecPath* path, LineVecId left_leaf, LineVecId right_leaf, LineVecId* left, LineVecId* right) {
    LineVecId left_part = left_leaf;
    LineVecId right_part = right_leaf;
    for (U32 d = path->depth - 1u; d > 0; d--) {
        LineVecId parent{};
        parent.v = path->node[d - 1u];
        LineVecId kids[16];
        U32 n = 0;
        read_inner(sys, parent, kids, &n);
        U32 child = path->child[d - 1u];
        LineVecId left_side = side_from_kids(sys, kids, child);
        LineVecId right_side = side_from_kids(sys, kids + child + 1u, n - child - 1u);
        if (left_part.v == 0) left_part = left_side;
        else if (left_side.v != 0) left_part = concat_same(sys, left_side, left_part);
        if (right_side.v != 0) right_part = concat_same(sys, right_part, right_side);
    }
    *left = collapse_root(sys, left_part);
    *right = collapse_root(sys, right_part);
}

static LineVecId merge_leaves(TextDocumentSystem* sys, LineVecId left, LineVecId right) {
    LineLink links[32];
    U32 na = 0;
    U32 nb = 0;
    read_leaf(sys, left, links, &na);
    read_leaf(sys, right, links + na, &nb);
    return make_leaf(sys, links, na + nb);
}

static LineVecId merge_inners(TextDocumentSystem* sys, LineVecId left, LineVecId right) {
    LineVecId kids[32];
    U32 na = 0;
    U32 nb = 0;
    read_inner(sys, left, kids, &na);
    read_inner(sys, right, kids + na, &nb);
    return make_inner(sys, kids, na + nb);
}

static LineVecId replace_edge(TextDocumentSystem* sys, LineVecId node, U32 index, LineVecId child) {
    LineVecId kids[16];
    U32 n = 0;
    read_inner(sys, node, kids, &n);
    kids[index] = child;
    return make_inner(sys, kids, n);
}

static LineVecId insert_split_child(TextDocumentSystem* sys, LineVecId node, U32 index, LineVecId left, LineVecId right) {
    LineVecId kids[16];
    U32 n = 0;
    read_inner(sys, node, kids, &n);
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
    LineVecId roots[2] = {a, b};
    return make_inner(sys, roots, 2);
}

static LineVecId join_equal_height(TextDocumentSystem* sys, LineVecId left, LineVecId right) {
    if (vec_is_leaf(sys, left)) {
        U32 sum = line_vec_lines(sys, left) + line_vec_lines(sys, right);
        if (sum <= kLineVecCap) return merge_leaves(sys, left, right);
        LineVecId kids[2] = {left, right};
        return make_inner(sys, kids, 2);
    }
    U32 sum = line_vec_count(sys, left) + line_vec_count(sys, right);
    if (sum <= kLineVecCap) return merge_inners(sys, left, right);
    LineVecId kids[2] = {left, right};
    return make_inner(sys, kids, 2);
}

static LineVecId attach_joined(TextDocumentSystem* sys, LineVecId node, U32 index, LineVecId joined, U32 old_h) {
    if (vec_height(sys, joined) == old_h) return replace_edge(sys, node, index, joined);
    LineVecId split_kids[16];
    U32 sn = 0;
    read_inner(sys, joined, split_kids, &sn);
    return insert_split_child(sys, node, index, split_kids[0], split_kids[1]);
}

static LineVecId concat_same(TextDocumentSystem* sys, LineVecId left, LineVecId right) {
    U32 hl = vec_height(sys, left);
    U32 hr = vec_height(sys, right);
    if (hl == hr) return join_equal_height(sys, left, right);
    bool extra_on_right = hl > hr;
    LineVecId tall = extra_on_right ? left : right;
    LineVecId extra = extra_on_right ? right : left;
    U32 extra_h = extra_on_right ? hr : hl;
    LineVecId path_node[kLineTreeMaxDepth];
    LineVecId path_child[kLineTreeMaxDepth];
    U32 path_index[kLineTreeMaxDepth];
    U32 sp = 0;
    LineVecId cur = tall;
    while (vec_height(sys, cur) > extra_h + 1u) {
        LineVecId kids[16];
        U32 n = 0;
        read_inner(sys, cur, kids, &n);
        U32 index = extra_on_right ? n - 1u : 0;
        path_node[sp] = cur;
        path_child[sp] = kids[index];
        path_index[sp] = index;
        sp += 1u;
        cur = kids[index];
    }
    LineVecId kids[16];
    U32 n = 0;
    read_inner(sys, cur, kids, &n);
    U32 index = extra_on_right ? n - 1u : 0;
    LineVecId edge = kids[index];
    LineVecId joined = extra_on_right ? join_equal_height(sys, edge, extra) : join_equal_height(sys, extra, edge);
    LineVecId rebuilt = attach_joined(sys, cur, index, joined, vec_height(sys, edge));
    while (sp > 0) {
        sp -= 1u;
        rebuilt = attach_joined(sys, path_node[sp], path_index[sp], rebuilt, vec_height(sys, path_child[sp]));
    }
    return rebuilt;
}

static LineVecId borrow_leaf_right(TextDocumentSystem* sys, LineVecId left, LineVecId right, LineVecId* new_right) {
    LineLink a[17];
    LineLink b[16];
    U32 na = 0;
    U32 nb = 0;
    read_leaf(sys, left, a, &na);
    read_leaf(sys, right, b, &nb);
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
    read_leaf(sys, left, a, &na);
    read_leaf(sys, right, b, &nb);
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
    read_inner(sys, left, a, &na);
    read_inner(sys, right, b, &nb);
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
    read_inner(sys, left, a, &na);
    read_inner(sys, right, b, &nb);
    for (U32 i = nb; i > 0; i--) b[i] = b[i - 1u];
    b[0] = a[na - 1u];
    *new_left = make_inner(sys, a, na - 1u);
    return make_inner(sys, b, nb + 1u);
}

static LineVecId merge_nodes(TextDocumentSystem* sys, LineVecId left, LineVecId right) {
    if (vec_is_leaf(sys, left)) return merge_leaves(sys, left, right);
    return merge_inners(sys, left, right);
}

static LineVecId rebalance_at(TextDocumentSystem* sys, LineVecId root, U32 line) {
    bool changed = true;
    while (changed) {
        if (vec_is_leaf(sys, root)) return root;
        LineVecPath path{};
        LineVecId leaf{};
        U32 local = 0;
        U32 lines = line_vec_lines(sys, root);
        if (line >= lines) line = lines - 1u;
        seek_line(sys, root, line, &path, &leaf, &local);
        changed = false;
        for (U32 d = path.depth - 1u; d > 0; d--) {
            LineVecId node{};
            node.v = path.node[d];
            LineVecId parent{};
            parent.v = path.node[d - 1u];
            U32 index = path.child[d - 1u];
            LineVecId kids[16];
            U32 n = 0;
            read_inner(sys, parent, kids, &n);
            if (line_vec_count(sys, node) >= line_vec_min()) continue;
            U32 min = line_vec_min();
            if (index + 1u < n) {
                LineVecId right = kids[index + 1u];
                U32 rc = line_vec_count(sys, right);
                if (rc > min) {
                    LineVecId new_right{};
                    LineVecId new_left = vec_is_leaf(sys, node) ? borrow_leaf_right(sys, node, right, &new_right) : borrow_inner_right(sys, node, right, &new_right);
                    kids[index] = new_left;
                    kids[index + 1u] = new_right;
                    LineVecPath up = path;
                    up.depth = d;
                    root = rewrite_path(sys, &up, make_inner_keep(sys, kids, n));
                    changed = true;
                    break;
                }
                LineVecId merged = merge_nodes(sys, node, right);
                LineVecId next[16];
                U32 m = 0;
                for (U32 i = 0; i < n; i++) {
                    if (i == index + 1u) continue;
                    next[m++] = i == index ? merged : kids[i];
                }
                LineVecPath up = path;
                up.depth = d;
                root = rewrite_path(sys, &up, make_inner_keep(sys, next, m));
                changed = true;
                break;
            }
            if (index > 0) {
                LineVecId left = kids[index - 1u];
                U32 lc = line_vec_count(sys, left);
                if (lc > min) {
                    LineVecId new_left{};
                    LineVecId new_right = vec_is_leaf(sys, node) ? borrow_leaf_left(sys, left, node, &new_left) : borrow_inner_left(sys, left, node, &new_left);
                    kids[index - 1u] = new_left;
                    kids[index] = new_right;
                    LineVecPath up = path;
                    up.depth = d;
                    root = rewrite_path(sys, &up, make_inner_keep(sys, kids, n));
                    changed = true;
                    break;
                }
                LineVecId merged = merge_nodes(sys, left, node);
                LineVecId next[16];
                U32 m = 0;
                for (U32 i = 0; i < n; i++) {
                    if (i == index) continue;
                    next[m++] = i == index - 1u ? merged : kids[i];
                }
                LineVecPath up = path;
                up.depth = d;
                root = rewrite_path(sys, &up, make_inner_keep(sys, next, m));
                changed = true;
                break;
            }
        }
        root = collapse_root(sys, root);
        if (vec_is_leaf(sys, root)) return root;
    }
    return collapse_root(sys, root);
}

LineVecId line_vec_build(TextDocumentSystem* sys, const LineLink* links, U32 count) {
    if (sys == nullptr || count == 0 || count > kLineVecMaxLines || links == nullptr) return none_vec();
    if (count <= kLineVecCap) return make_leaf(sys, links, count);
    U32 leaf_count = balanced_groups(count, kLineVecCap);
    U32 begin = 0;
    LineVecId root = none_vec();
    for (U32 i = 0; i < leaf_count; i++) {
        U32 n = (count - begin) / (leaf_count - i);
        LineVecId leaf = make_leaf(sys, links + begin, n);
        root = root.v == 0 ? leaf : concat_same(sys, root, leaf);
        begin += n;
    }
    return collapse_root(sys, root);
}

bool line_vec_line_at(TextDocumentSystem* sys, LineVecId id, U32 line, LineLink* out, U32* start_units) {
    if (out == nullptr || !vec_ok(sys, id)) return false;
    U32 lines = line_vec_lines(sys, id);
    if (line >= lines) return false;
    LineVecId cur = id;
    U32 units = 0;
    while (!vec_is_leaf(sys, cur)) {
        LineVecId kids[16];
        U32 n = 0;
        read_inner(sys, cur, kids, &n);
        U32 i = 0;
        while (i + 1u < n && line >= line_vec_lines(sys, kids[i])) {
            line -= line_vec_lines(sys, kids[i]);
            units += line_vec_units(sys, kids[i]);
            i += 1u;
        }
        cur = kids[i];
    }
    LineLink links[16];
    U32 count = 0;
    read_leaf(sys, cur, links, &count);
    for (U32 i = 0; i < line; i++) units += links[i].units;
    *out = links[line];
    if (start_units != nullptr) *start_units = units;
    return true;
}

U32 line_vec_line_of_units(TextDocumentSystem* sys, LineVecId id, U32 units, U32* line_start) {
    if (!vec_ok(sys, id) || line_vec_lines(sys, id) == 0) {
        if (line_start != nullptr) *line_start = 0;
        return 0;
    }
    LineVecId cur = id;
    U32 line = 0;
    U32 start = 0;
    while (!vec_is_leaf(sys, cur)) {
        LineVecId kids[16];
        U32 n = 0;
        read_inner(sys, cur, kids, &n);
        U32 i = 0;
        while (i + 1u < n && units >= line_vec_units(sys, kids[i])) {
            U32 cu = line_vec_units(sys, kids[i]);
            units -= cu;
            start += cu;
            line += line_vec_lines(sys, kids[i]);
            i += 1u;
        }
        cur = kids[i];
    }
    LineLink links[16];
    U32 count = 0;
    read_leaf(sys, cur, links, &count);
    U32 local = 0;
    U32 i = 0;
    while (i + 1u < count && units >= local + links[i].units) {
        local += links[i].units;
        i += 1u;
    }
    if (line_start != nullptr) *line_start = start + local;
    return line + i;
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
            read_leaf(sys, cur, links, &count);
            for (U32 i = 0; i < count; i++) {
                if (out != nullptr && n < cap) out[n] = links[i];
                n += 1u;
            }
            sp -= 1u;
            continue;
        }
        LineVecId kids[16];
        U32 count = 0;
        read_inner(sys, cur, kids, &count);
        if (stack_i[sp - 1u] >= count) {
            sp -= 1u;
            continue;
        }
        LineVecId child = kids[stack_i[sp - 1u]];
        stack_i[sp - 1u] += 1u;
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
    seek_line(sys, root, line, &path, &leaf, &local);
    LineVecId left_leaf{};
    LineVecId right_leaf{};
    split_leaf_at(sys, leaf, local, &left_leaf, &right_leaf);
    if (path.depth == 1u) {
        *left = left_leaf;
        *right = right_leaf;
        return true;
    }
    split_inner_path(sys, &path, left_leaf, right_leaf, left, right);
    *left = rebalance_at(sys, *left, line - 1u);
    *right = rebalance_at(sys, *right, 0);
    return true;
}

LineVecId line_vec_concat(TextDocumentSystem* sys, LineVecId left, LineVecId right) {
    if (sys == nullptr) return none_vec();
    if (left.v == 0) return right;
    if (right.v == 0) return left;
    U32 left_lines = line_vec_lines(sys, left);
    return rebalance_at(sys, concat_same(sys, left, right), left_lines == 0 ? 0 : left_lines - 1u);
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
    if (start_line < n && end_line >= start_line) {
        LineVecPath start_path{};
        LineVecPath end_path{};
        LineVecId start_leaf{};
        LineVecId end_leaf{};
        U32 start_local = 0;
        U32 end_local = 0;
        seek_line(sys, root, start_line, &start_path, &start_leaf, &start_local);
        seek_line(sys, root, end_line, &end_path, &end_leaf, &end_local);
        if (start_leaf.v == end_leaf.v) {
            LineLink old_links[16];
            LineLink next[32];
            U32 old_count = 0;
            read_leaf(sys, start_leaf, old_links, &old_count);
            U32 next_count = 0;
            for (U32 i = 0; i < start_local; i++) next[next_count++] = old_links[i];
            for (U32 i = 0; i < count; i++) next[next_count++] = links[i];
            for (U32 i = end_local + 1u; i < old_count; i++) next[next_count++] = old_links[i];
            if (next_count <= kLineVecCap) {
                if (next_count == 0) {
                    if (start_path.depth == 1u) return none_vec();
                    LineVecId parent{};
                    parent.v = start_path.node[start_path.depth - 2u];
                    LineVecId kids[16];
                    U32 kn = 0;
                    read_inner(sys, parent, kids, &kn);
                    U32 index = start_path.child[start_path.depth - 2u];
                    LineVecId kept[16];
                    U32 m = 0;
                    for (U32 i = 0; i < kn; i++) {
                        if (i != index) kept[m++] = kids[i];
                    }
                    LineVecPath up = start_path;
                    up.depth = start_path.depth - 1u;
                    if (m == 0) return none_vec();
                    LineVecId rewritten = rewrite_path(sys, &up, rewrite_inner_keep(sys, parent, kept, m));
                    U32 at = start_line == 0 ? 0 : start_line - 1u;
                    return rebalance_at(sys, rewritten, at);
                }
                LineVecId rewritten = rewrite_path(sys, &start_path, rewrite_leaf(sys, start_leaf, next, next_count));
                return rebalance_at(sys, rewritten, start_line);
            }
        }
    }
    LineVecId left{};
    LineVecId rest{};
    if (start_line == n) {
        left = root;
        rest = none_vec();
    } else {
        line_vec_split(sys, root, start_line, &left, &rest);
    }
    LineVecId mid{};
    LineVecId right{};
    if (rest.v == 0) {
        right = none_vec();
    } else if (end_line < start_line) {
        right = rest;
    } else {
        U32 drop = end_line - start_line + 1u;
        line_vec_split(sys, rest, drop, &mid, &right);
    }
    LineVecId repl = count == 0 ? none_vec() : line_vec_build(sys, links, count);
    LineVecId joined = line_vec_concat(sys, left, repl);
    LineVecId out = line_vec_concat(sys, joined, right);
    if (out.v == 0) return none_vec();
    U32 out_lines = line_vec_lines(sys, out);
    return rebalance_at(sys, out, start_line < out_lines ? start_line : out_lines - 1u);
}

}
