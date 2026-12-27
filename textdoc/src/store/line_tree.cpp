#include "store/line_tree.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"
#include <string.h>

namespace textdoc {

static void write_line_leaf(Store* store, NodeId id, const LineLeaf* lines, U32 count) {
    U8* n = node_bytes(store, id);
    n[0] = 3;
    n[1] = (U8)count;
    U64 units = 0;
    memset(n + 16, 0, kLineLeafCap * 16);
    for (U32 i = 0; i < count; i++) {
        U8* e = n + 16 + i * 16;
        set_u64(e, lines[i].content);
        e[8] = lines[i].eol_len;
        e[9] = lines[i].eol0;
        e[10] = lines[i].eol1;
        units += lines[i].content + lines[i].eol_len;
    }
    set_u64(n + 8, units);
    set_u32(n + 4, count);
}

NodeId make_line_leaf(Store* store, const LineLeaf* lines, U32 count) {
    NodeId id = alloc_node(store);
    write_line_leaf(store, id, lines, count);
    return id;
}

static void refresh_line_internal(Store* store, NodeId id) {
    U8* n = node_bytes(store, id);
    U64 units = 0;
    U32 lines = 0;
    for (U32 i = 0; i < n[1]; i++) {
        NodeId child{get_u32(n + 16 + i * 16)};
        U8* c = node_bytes(store, child);
        U32 ls = c[0] == 3 ? c[1] : get_u32(c + 4);
        U64 us = get_u64(c + 8);
        set_u32(n + 16 + i * 16 + 4, ls);
        set_u64(n + 16 + i * 16 + 8, us);
        units += us;
        lines += ls;
    }
    set_u64(n + 8, units);
    set_u32(n + 4, lines);
}

static NodeId make_line_internal(Store* store, const NodeId* children, U32 count) {
    NodeId id = alloc_node(store);
    U8* n = node_bytes(store, id);
    n[0] = 4;
    n[1] = (U8)count;
    for (U32 i = 0; i < count; i++) set_u32(n + 16 + i * 16, children[i].v);
    refresh_line_internal(store, id);
    return id;
}

bool line_leaf_at(Store* store, NodeId id, U64 line, LineLeaf* out, U64* start_units) {
    U8* n = node_bytes(store, id);
    if (n[0] == 3) {
        if (line >= n[1]) return false;
        U64 off = 0;
        for (U32 i = 0; i < n[1]; i++) {
            U8* e = n + 16 + i * 16;
            if (i == line) {
                out->content = get_u64(e);
                out->eol_len = e[8];
                out->eol0 = e[9];
                out->eol1 = e[10];
                *start_units = off;
                return true;
            }
            off += get_u64(e) + e[8];
        }
        return false;
    }
    U64 seen_lines = 0;
    U64 seen_units = 0;
    for (U32 i = 0; i < n[1]; i++) {
        U8* e = n + 16 + i * 16;
        U32 ls = get_u32(e + 4);
        U64 us = get_u64(e + 8);
        if (line < seen_lines + ls) {
            U64 local = 0;
            bool ok = line_leaf_at(store, NodeId{get_u32(e)}, line - seen_lines, out, &local);
            *start_units = seen_units + local;
            return ok;
        }
        seen_lines += ls;
        seen_units += us;
    }
    return false;
}

U64 line_tree_count(Store* store, NodeId id) {
    U8* n = node_bytes(store, id);
    if (n[0] == 3) return n[1];
    return get_u32(n + 4);
}

U64 line_of_offset(Store* store, NodeId id, U64 offset, U64* line_start) {
    U8* n = node_bytes(store, id);
    if (n[0] == 3) {
        U64 off = 0;
        U32 i = 0;
        for (U32 k = 0; k + 1 < n[1]; k++) {
            U8* e = n + 16 + k * 16;
            U64 len = get_u64(e) + e[8];
            U64 mask = 0ull - (U64)(offset >= off + len);
            off += len & mask;
            i += (U32)(mask & 1u);
        }
        *line_start = off;
        return i;
    }
    U64 seen_units = 0;
    U32 seen_lines = 0;
    U32 child = 0;
    for (U32 k = 0; k + 1 < n[1]; k++) {
        U8* slot = n + 16 + k * 16;
        U64 us = get_u64(slot + 8);
        U64 mask = 0ull - (U64)(offset >= seen_units + us);
        seen_units += us & mask;
        seen_lines += get_u32(slot + 4) & (U32)mask;
        child += (U32)(mask & 1u);
    }
    U8* e = n + 16 + child * 16;
    U64 local_start = 0;
    U64 line = line_of_offset(store, NodeId{get_u32(e)}, offset - seen_units, &local_start);
    *line_start = seen_units + local_start;
    return seen_lines + line;
}

static NodeId build_line_level_nodes(Store* store, const NodeId* nodes, U32 count) {
    if (count <= kLineFan) return make_line_internal(store, nodes, count);
    U32 groups = balanced_groups(count, kLineFan, kLineFanMin);
    NodeId* parents = (NodeId*)arena_alloc(temp_arena(store), sizeof(NodeId) * groups, 4);
    U32 begin = 0;
    for (U32 g = 0; g < groups; g++) {
        U32 n = (count - begin) / (groups - g);
        if (n < kLineFanMin) n = kLineFanMin;
        if (n > kLineFan) n = kLineFan;
        parents[g] = make_line_internal(store, nodes + begin, n);
        begin += n;
    }
    return build_line_level_nodes(store, parents, groups);
}

NodeId build_line_tree_from_leaves(Store* store, const LineLeaf* lines, U32 count) {
    if (count == 0) {
        LineLeaf empty{0, 0, 0, 0, {0, 0, 0, 0, 0}};
        return make_line_leaf(store, &empty, 1);
    }
    if (count <= kLineLeafCap) return make_line_leaf(store, lines, count);
    U32 leaf_count = balanced_groups(count, kLineLeafCap, kLineLeafMin);
    NodeId* leaves = (NodeId*)arena_alloc(temp_arena(store), sizeof(NodeId) * leaf_count, 4);
    U32 begin = 0;
    for (U32 i = 0; i < leaf_count; i++) {
        U32 n = (count - begin) / (leaf_count - i);
        if (n < kLineLeafMin) n = kLineLeafMin;
        if (n > kLineLeafCap) n = kLineLeafCap;
        leaves[i] = make_line_leaf(store, lines + begin, n);
        begin += n;
    }
    return build_line_level_nodes(store, leaves, leaf_count);
}

static void line_seek(Store* store, NodeId root, U64 line, Path* path, U32* leaf_index) {
    path->depth = 0;
    NodeId cur = root;
    while (path->depth < kPathMax) {
        path->frames[path->depth].node = cur;
        U8* n = node_bytes(store, cur);
        if (n[0] == 3) {
            *leaf_index = line < n[1] ? (U32)line : (n[1] ? n[1] - 1 : 0);
            path->frames[path->depth].child = *leaf_index;
            path->depth++;
            return;
        }
        U32 seen = 0;
        for (U32 i = 0; i < n[1]; i++) {
            U32 ls = get_u32(n + 16 + i * 16 + 4);
            if (i + 1 == n[1] || line < seen + ls) {
                path->frames[path->depth].child = i;
                cur = NodeId{get_u32(n + 16 + i * 16)};
                line -= seen;
                break;
            }
            seen += ls;
        }
        path->depth++;
    }
}

static void refresh_line_path(Store* store, Path* path) {
    for (U32 i = path->depth; i > 1; i--) {
        path->frames[i - 2].node = writable(store, path->frames[i - 2].node);
        if (i > 2) {
            U8* gp = node_bytes(store, path->frames[i - 3].node);
            set_u32(gp + 16 + path->frames[i - 3].child * 16, path->frames[i - 2].node.v);
        }
        U8* parent = node_bytes(store, path->frames[i - 2].node);
        set_u32(parent + 16 + path->frames[i - 2].child * 16, path->frames[i - 1].node.v);
        refresh_line_internal(store, path->frames[i - 2].node);
    }
}

static NodeId line_collapse_root(Store* store, NodeId root) {
    U8* n = node_bytes(store, root);
    while (n[0] == 4 && n[1] == 1) {
        root = NodeId{get_u32(n + 16)};
        n = node_bytes(store, root);
    }
    return root;
}

static U32 read_line_leaf_slots(Store* store, NodeId leaf, LineLeaf* out) {
    U8* n = node_bytes(store, leaf);
    U32 count = n[1];
    for (U32 i = 0; i < count; i++) {
        U8* e = n + 16 + i * 16;
        out[i] = LineLeaf{get_u64(e), e[8], e[9], e[10], {0, 0, 0, 0, 0}};
    }
    return count;
}

static NodeId line_child_at(Store* store, NodeId parent, U32 index) {
    return NodeId{get_u32(node_bytes(store, parent) + 16 + index * 16)};
}

static void line_set_child(Store* store, NodeId parent, U32 index, NodeId child) {
    set_u32(node_bytes(store, parent) + 16 + index * 16, child.v);
}

static void line_remove_child(Store* store, NodeId parent, U32 index) {
    U8* n = node_bytes(store, parent);
    U32 count = n[1];
    if (index >= count) return;
    for (U32 i = index; i + 1 < count; i++) memcpy(n + 16 + i * 16, n + 16 + (i + 1) * 16, 16);
    n[1] = (U8)(count - 1);
    refresh_line_internal(store, parent);
}

static U32 line_node_count(Store* store, NodeId id) { return node_bytes(store, id)[1]; }

static void line_borrow_from_right(Store* store, NodeId left, NodeId right, U8 left_is_leaf) {
    left = writable(store, left);
    right = writable(store, right);
    if (left_is_leaf) {
        LineLeaf a[kLineLeafCap + 1];
        LineLeaf b[kLineLeafCap];
        U32 na = read_line_leaf_slots(store, left, a);
        U32 nb = read_line_leaf_slots(store, right, b);
        a[na++] = b[0];
        for (U32 i = 1; i < nb; i++) b[i - 1] = b[i];
        write_line_leaf(store, left, a, na);
        write_line_leaf(store, right, b, nb - 1);
    } else {
        U8* l = node_bytes(store, left);
        U8* r = node_bytes(store, right);
        line_set_child(store, left, l[1], line_child_at(store, right, 0));
        l[1] = (U8)(l[1] + 1);
        for (U32 i = 1; i < r[1]; i++) memcpy(r + 16 + (i - 1) * 16, r + 16 + i * 16, 16);
        r[1] = (U8)(r[1] - 1);
        refresh_line_internal(store, left);
        refresh_line_internal(store, right);
    }
}

static void line_borrow_from_left(Store* store, NodeId left, NodeId right, U8 right_is_leaf) {
    left = writable(store, left);
    right = writable(store, right);
    if (right_is_leaf) {
        LineLeaf a[kLineLeafCap];
        LineLeaf b[kLineLeafCap + 1];
        U32 na = read_line_leaf_slots(store, left, a);
        U32 nb = read_line_leaf_slots(store, right, b);
        for (U32 i = nb; i > 0; i--) b[i] = b[i - 1];
        b[0] = a[na - 1];
        write_line_leaf(store, left, a, na - 1);
        write_line_leaf(store, right, b, nb + 1);
    } else {
        U8* l = node_bytes(store, left);
        U8* r = node_bytes(store, right);
        for (U32 i = r[1]; i > 0; i--) memcpy(r + 16 + i * 16, r + 16 + (i - 1) * 16, 16);
        line_set_child(store, right, 0, line_child_at(store, left, l[1] - 1));
        r[1] = (U8)(r[1] + 1);
        l[1] = (U8)(l[1] - 1);
        refresh_line_internal(store, left);
        refresh_line_internal(store, right);
    }
}

static void line_merge_into_left(Store* store, NodeId left, NodeId right, U8 leaf) {
    left = writable(store, left);
    right = writable(store, right);
    if (leaf) {
        LineLeaf a[kLineLeafCap * 2];
        U32 na = read_line_leaf_slots(store, left, a);
        U32 nb = read_line_leaf_slots(store, right, a + na);
        write_line_leaf(store, left, a, na + nb);
    } else {
        U8* l = node_bytes(store, left);
        U8* r = node_bytes(store, right);
        U32 base = l[1];
        for (U32 i = 0; i < r[1]; i++) line_set_child(store, left, base + i, line_child_at(store, right, i));
        l[1] = (U8)(base + r[1]);
        refresh_line_internal(store, left);
    }
}

static NodeId line_rebalance_at(Store* store, NodeId root, U64 line) {
    if (node_bytes(store, root)[0] == 3) return root;
    for (U32 guard = 0; guard < 64; guard++) {
        Path path{};
        U32 leaf_index = 0;
        U64 lines = line_tree_count(store, root);
        if (lines == 0) return root;
        if (line >= lines) line = lines - 1;
        line_seek(store, root, line, &path, &leaf_index);
        path_writable(store, &path);
        root = path.frames[0].node;
        U8 changed = 0;
        for (U32 d = path.depth - 1; d > 0; d--) {
            NodeId node = path.frames[d].node;
            NodeId parent = writable(store, path.frames[d - 1].node);
            path.frames[d - 1].node = parent;
            if (d > 1) line_set_child(store, path.frames[d - 2].node, path.frames[d - 2].child, parent);
            U32 index = path.frames[d - 1].child;
            U8* pn = node_bytes(store, parent);
            U8 leaf = node_bytes(store, node)[0] == 3;
            U32 min = leaf ? kLineLeafMin : kLineFanMin;
            U32 cap = leaf ? kLineLeafCap : kLineFan;
            U32 count = line_node_count(store, node);
            if (d == 1 && pn[1] == 1) break;
            if (count >= min) {
                refresh_line_internal(store, parent);
                continue;
            }
            if (index + 1 < pn[1]) {
                NodeId right = writable(store, line_child_at(store, parent, index + 1));
                line_set_child(store, parent, index + 1, right);
                U32 rc = line_node_count(store, right);
                if (rc > min) {
                    line_borrow_from_right(store, node, right, leaf);
                    refresh_line_internal(store, parent);
                    changed = 1;
                    break;
                }
                if (count + rc <= cap) {
                    line_merge_into_left(store, node, right, leaf);
                    line_remove_child(store, parent, index + 1);
                    changed = 1;
                    break;
                }
            }
            if (index > 0) {
                NodeId left = writable(store, line_child_at(store, parent, index - 1));
                line_set_child(store, parent, index - 1, left);
                U32 lc = line_node_count(store, left);
                if (lc > min) {
                    line_borrow_from_left(store, left, node, leaf);
                    refresh_line_internal(store, parent);
                    changed = 1;
                    break;
                }
                if (lc + count <= cap) {
                    line_merge_into_left(store, left, node, leaf);
                    line_remove_child(store, parent, index);
                    changed = 1;
                    break;
                }
            }
            refresh_line_internal(store, parent);
        }
        root = line_collapse_root(store, path.frames[0].node);
        if (!changed) break;
    }
    return line_collapse_root(store, root);
}

static NodeId line_install_leaf_nodes(Store* store, Path* path, const NodeId* leaves, U32 leaf_count) {
    if (path->depth == 1) {
        if (leaf_count == 1) return leaves[0];
        return build_line_level_nodes(store, leaves, leaf_count);
    }
    NodeId parent_id = writable(store, path->frames[path->depth - 2].node);
    path->frames[path->depth - 2].node = parent_id;
    U8* parent = node_bytes(store, parent_id);
    U32 child = path->frames[path->depth - 2].child;
    U32 old_count = parent[1];
    if (old_count - 1 + leaf_count <= kLineFan) {
        NodeId kids[kLineFan];
        U32 n = 0;
        for (U32 i = 0; i < child; i++) kids[n++] = NodeId{get_u32(parent + 16 + i * 16)};
        for (U32 i = 0; i < leaf_count; i++) kids[n++] = leaves[i];
        for (U32 i = child + 1; i < old_count; i++) kids[n++] = NodeId{get_u32(parent + 16 + i * 16)};
        parent[1] = (U8)n;
        for (U32 i = 0; i < n; i++) set_u32(parent + 16 + i * 16, kids[i].v);
        refresh_line_internal(store, parent_id);
        path->frames[path->depth - 1].node = leaves[0];
        refresh_line_path(store, path);
        return line_collapse_root(store, path->frames[0].node);
    }
    NodeId kids[kLineFan + 16];
    U32 n = 0;
    for (U32 i = 0; i < child; i++) kids[n++] = NodeId{get_u32(parent + 16 + i * 16)};
    for (U32 i = 0; i < leaf_count; i++) kids[n++] = leaves[i];
    for (U32 i = child + 1; i < old_count; i++) kids[n++] = NodeId{get_u32(parent + 16 + i * 16)};
    U32 mid = n / 2;
    NodeId left = make_line_internal(store, kids, mid);
    NodeId right = make_line_internal(store, kids + mid, n - mid);
    if (path->depth == 2) {
        NodeId roots[2] = {left, right};
        return make_line_internal(store, roots, 2);
    }
    Path up = *path;
    up.depth = path->depth - 1;
    NodeId extra[2] = {left, right};
    return line_install_leaf_nodes(store, &up, extra, 2);
}

static NodeId line_rewrite_one_leaf(Store* store, NodeId root, Path* path, const LineLeaf* lines, U32 count) {
    path_writable(store, path);
    NodeId leaf = path->frames[path->depth - 1].node;
    if (count == 0) {
        LineLeaf empty{0, 0, 0, 0, {0, 0, 0, 0, 0}};
        write_line_leaf(store, leaf, &empty, 1);
        refresh_line_path(store, path);
        return line_collapse_root(store, path->frames[0].node);
    }
    if (count <= kLineLeafCap) {
        write_line_leaf(store, leaf, lines, count);
        refresh_line_path(store, path);
        return line_collapse_root(store, path->frames[0].node);
    }
    U32 leaf_count = balanced_groups(count, kLineLeafCap, kLineLeafMin);
    NodeId* leaves = (NodeId*)arena_alloc(temp_arena(store), sizeof(NodeId) * leaf_count, 4);
    U32 begin = 0;
    for (U32 i = 0; i < leaf_count; i++) {
        U32 n = (count - begin) / (leaf_count - i);
        if (n < kLineLeafMin) n = kLineLeafMin;
        if (n > kLineLeafCap) n = kLineLeafCap;
        leaves[i] = make_line_leaf(store, lines + begin, n);
        begin += n;
    }
    return line_install_leaf_nodes(store, path, leaves, leaf_count);
}

NodeId line_replace_span(Store* store, NodeId root, U32 start_line, U32 end_line, const LineLeaf* lines, U32 count) {
    Path path{};
    U32 leaf_index = 0;
    line_seek(store, root, start_line, &path, &leaf_index);
    Path end_path{};
    U32 end_index = 0;
    line_seek(store, root, end_line, &end_path, &end_index);
    U8 same_leaf = path.frames[path.depth - 1].node.v == end_path.frames[end_path.depth - 1].node.v;
    if (same_leaf) {
        LineLeaf old_lines[kLineLeafCap];
        U32 old_count = read_line_leaf_slots(store, path.frames[path.depth - 1].node, old_lines);
        LineLeaf next[kLineLeafCap + 64];
        U32 next_count = 0;
        U32 span = end_line >= start_line ? end_line - start_line + 1 : 0;
        for (U32 i = 0; i < leaf_index; i++) next[next_count++] = old_lines[i];
        for (U32 i = 0; i < count; i++) next[next_count++] = lines[i];
        for (U32 i = leaf_index + span; i < old_count; i++) next[next_count++] = old_lines[i];
        return line_rebalance_at(store, line_rewrite_one_leaf(store, root, &path, next, next_count), start_line);
    }
    path_writable(store, &path);
    line_seek(store, path.frames[0].node, end_line, &end_path, &end_index);
    path_writable(store, &end_path);
    LineLeaf start_old[kLineLeafCap];
    read_line_leaf_slots(store, path.frames[path.depth - 1].node, start_old);
    LineLeaf start_next[kLineLeafCap + 64];
    U32 start_next_count = 0;
    for (U32 i = 0; i < leaf_index; i++) start_next[start_next_count++] = start_old[i];
    for (U32 i = 0; i < count; i++) start_next[start_next_count++] = lines[i];

    LineLeaf end_old[kLineLeafCap];
    U32 end_count = read_line_leaf_slots(store, end_path.frames[end_path.depth - 1].node, end_old);
    LineLeaf end_next[kLineLeafCap];
    U32 end_next_count = 0;
    for (U32 i = end_index + 1; i < end_count; i++) end_next[end_next_count++] = end_old[i];

    NodeId start_leaf = path.frames[path.depth - 1].node;
    NodeId end_leaf = end_path.frames[end_path.depth - 1].node;
    if (start_next_count + end_next_count <= kLineLeafCap) {
        LineLeaf merged[kLineLeafCap];
        U32 merged_count = 0;
        for (U32 i = 0; i < start_next_count; i++) merged[merged_count++] = start_next[i];
        for (U32 i = 0; i < end_next_count; i++) merged[merged_count++] = end_next[i];
        if (merged_count == 0) {
            LineLeaf empty{0, 0, 0, 0, {0, 0, 0, 0, 0}};
            write_line_leaf(store, start_leaf, &empty, 1);
        } else {
            write_line_leaf(store, start_leaf, merged, merged_count);
        }
        end_next_count = 0;
    } else {
        if (start_next_count == 0) {
            LineLeaf empty{0, 0, 0, 0, {0, 0, 0, 0, 0}};
            write_line_leaf(store, start_leaf, &empty, 1);
        } else if (start_next_count <= kLineLeafCap) {
            write_line_leaf(store, start_leaf, start_next, start_next_count);
        } else {
            return line_rebalance_at(store, line_rewrite_one_leaf(store, root, &path, start_next, start_next_count), start_line);
        }
        if (end_next_count == 0) {
            LineLeaf empty{0, 0, 0, 0, {0, 0, 0, 0, 0}};
            write_line_leaf(store, end_leaf, &empty, 1);
        } else {
            write_line_leaf(store, end_leaf, end_next, end_next_count);
        }
    }

    if (path.depth >= 2) {
        NodeId parent = writable(store, path.frames[path.depth - 2].node);
        path.frames[path.depth - 2].node = parent;
        U8* n = node_bytes(store, parent);
        U32 left = path.frames[path.depth - 2].child;
        if (end_path.depth >= 2 && path.frames[path.depth - 2].node.v == end_path.frames[end_path.depth - 2].node.v) {
            U32 right = end_path.frames[end_path.depth - 2].child;
            U32 drop_from = left + 1;
            U32 drop_to = (end_next_count == 0) ? right : (right > 0 ? right - 1 : 0);
            if (right > left && drop_from <= drop_to && drop_to < n[1]) {
                U32 w = 0;
                U32 old = n[1];
                for (U32 i = 0; i < old; i++) {
                    if (i >= drop_from && i <= drop_to) continue;
                    if (w != i) memcpy(n + 16 + w * 16, n + 16 + i * 16, 16);
                    w++;
                }
                n[1] = (U8)w;
                refresh_line_internal(store, parent);
            }
        } else if (left + 1 < n[1]) {
            U32 w = 0;
            U32 old = n[1];
            for (U32 i = 0; i < old; i++) {
                if (i > left) continue;
                if (w != i) memcpy(n + 16 + w * 16, n + 16 + i * 16, 16);
                w++;
            }
            n[1] = (U8)w;
            refresh_line_internal(store, parent);
        }
        refresh_line_path(store, &path);
    }
    if (end_next_count > 0 && end_path.depth >= 2) {
        NodeId end_parent = writable(store, end_path.frames[end_path.depth - 2].node);
        end_path.frames[end_path.depth - 2].node = end_parent;
        U8* n = node_bytes(store, end_parent);
        U32 right = end_path.frames[end_path.depth - 2].child;
        if (right > 0 && (path.depth < 2 || path.frames[path.depth - 2].node.v != end_parent.v)) {
            U32 w = 0;
            U32 old = n[1];
            for (U32 i = 0; i < old; i++) {
                if (i < right) continue;
                memcpy(n + 16 + w * 16, n + 16 + i * 16, 16);
                w++;
            }
            n[1] = (U8)w;
            refresh_line_internal(store, end_parent);
        }
        refresh_line_path(store, &end_path);
    }
    U32 join = 0;
    U32 limit = path.depth < end_path.depth ? path.depth : end_path.depth;
    while (join + 1 < limit && path.frames[join].node.v == end_path.frames[join].node.v) join++;
    if (join > 0 && path.frames[join].node.v != end_path.frames[join].node.v) join--;
    if (join + 1 < path.depth && join + 1 < end_path.depth) {
        NodeId join_node = writable(store, path.frames[join].node);
        U8* n = node_bytes(store, join_node);
        U32 left = path.frames[join].child;
        U32 right = end_path.frames[join].child;
        if (right > left + 1) {
            U32 w = 0;
            U32 old = n[1];
            for (U32 i = 0; i < old; i++) {
                if (i > left && i < right) continue;
                if (w != i) memcpy(n + 16 + w * 16, n + 16 + i * 16, 16);
                w++;
            }
            n[1] = (U8)w;
            refresh_line_internal(store, join_node);
        }
        path.frames[join].node = join_node;
        refresh_line_path(store, &path);
    }
    return line_rebalance_at(store, line_collapse_root(store, path.frames[0].node), start_line);
}

U32 splice_lines(Store* store, DocVer* ver, U64 start_u, U64 end_u, const U8* ins, U64 ins_bytes, LineLeaf* out, U32* start_line, U32* end_line) {
    U64 start_base = 0;
    U64 end_base = 0;
    U64 sline = 0;
    U64 eline = 0;
    if (ver->form != DocForm::Empty) {
        sline = line_of_offset(store, ver->line_root, start_u, &start_base);
        eline = line_of_offset(store, ver->line_root, end_u, &end_base);
    }
    *start_line = (U32)sline;
    *end_line = (U32)eline;
    LineLeaf start_leaf{0, 0, 0, 0, {0, 0, 0, 0, 0}};
    LineLeaf end_leaf{0, 0, 0, 0, {0, 0, 0, 0, 0}};
    U64 tmp = 0;
    if (ver->form != DocForm::Empty) {
        line_leaf_at(store, ver->line_root, sline, &start_leaf, &tmp);
        line_leaf_at(store, ver->line_root, eline, &end_leaf, &tmp);
    }
    LineLeaf* scanned = out;
    U64 ins_lc = 1;
    U64 ins_units = 0;
    if (ins_bytes) scan_text_lines(ins, ins_bytes, scanned, &ins_lc, &ins_units);
    else scanned[0] = LineLeaf{0, 0, 0, 0, {0, 0, 0, 0, 0}};
    U64 prefix = start_u - start_base;
    if (prefix > start_leaf.content) prefix = start_leaf.content;
    U64 end_col = end_u - end_base;
    if (end_col > end_leaf.content) end_col = end_leaf.content;
    U64 suffix = end_leaf.content - end_col;
    U8 prev[4] = {0, 0, 0, 0};
    U8 nextb[4] = {0, 0, 0, 0};
    U8 prev_n = start_u > 0 ? unit_byte_at(store, ver, start_u - 1, prev) : 0;
    U8 next_n = unit_byte_at(store, ver, end_u, nextb);
    if (ins_bytes == 1 && ins[0] == '\n' && prev_n && prev[0] == '\r' && prefix == 0 && sline > 0 && start_u == end_u) {
        *start_line = (U32)sline - 1;
        *end_line = (U32)sline - 1;
        LineLeaf joined{};
        line_leaf_at(store, ver->line_root, sline - 1, &joined, &tmp);
        joined.eol_len = 2;
        joined.eol0 = '\r';
        joined.eol1 = '\n';
        out[0] = joined;
        return 1;
    }
    U8 join_leading_lf = 0;
    if (prefix == 0 && sline > 0 && prev_n && prev[0] == '\r' && ins_bytes >= 1 && ins[0] == '\n') {
        ins += 1;
        ins_bytes -= 1;
        if (ins_bytes) scan_text_lines(ins, ins_bytes, scanned, &ins_lc, &ins_units);
        else {
            scanned[0] = LineLeaf{0, 0, 0, 0, {0, 0, 0, 0, 0}};
            ins_lc = 1;
        }
        join_leading_lf = 1;
    }
    if (join_leading_lf && ins_bytes == 0) {
        LineLeaf joined{};
        line_leaf_at(store, ver->line_root, sline - 1, &joined, &tmp);
        joined.eol_len = 2;
        joined.eol0 = '\r';
        joined.eol1 = '\n';
        *start_line = (U32)sline - 1;
        if (end_col == 0) {
            *end_line = eline > 0 ? (U32)eline - 1 : 0;
            out[0] = joined;
            return 1;
        }
        LineLeaf keep = end_leaf;
        keep.content = suffix;
        out[0] = joined;
        out[1] = keep;
        *end_line = (U32)eline;
        return 2;
    }
    if (ins_bytes == 0 && prev_n && prev[0] == '\r' && next_n && nextb[0] == '\n' && sline > 0) {
        LineLeaf joined{};
        line_leaf_at(store, ver->line_root, sline - 1, &joined, &tmp);
        joined.eol_len = 2;
        joined.eol0 = '\r';
        joined.eol1 = '\n';
        *start_line = (U32)sline - 1;
        *end_line = (U32)eline;
        out[0] = joined;
        return 1;
    }
    if (ins_bytes == 1 && ins[0] == '\r' && prefix == start_leaf.content && start_leaf.eol_len == 1 && start_leaf.eol0 == '\n' && sline == eline) {
        *start_line = (U32)sline;
        *end_line = (U32)sline;
        LineLeaf joined = start_leaf;
        joined.eol_len = 2;
        joined.eol0 = '\r';
        joined.eol1 = '\n';
        out[0] = joined;
        return 1;
    }
    if (ins_lc == 1) {
        LineLeaf line = start_leaf;
        line.content = prefix + scanned[0].content + suffix;
        if (sline != eline) {
            line.eol_len = end_leaf.eol_len;
            line.eol0 = end_leaf.eol0;
            line.eol1 = end_leaf.eol1;
        }
        out[0] = line;
        if (join_leading_lf) {
            LineLeaf joined{};
            line_leaf_at(store, ver->line_root, sline - 1, &joined, &tmp);
            joined.eol_len = 2;
            joined.eol0 = '\r';
            joined.eol1 = '\n';
            out[1] = out[0];
            out[0] = joined;
            *start_line = (U32)sline - 1;
            return 2;
        }
        return 1;
    }
    U32 n = 0;
    LineLeaf first = scanned[0];
    first.content += prefix;
    out[n++] = first;
    for (U64 i = 1; i + 1 < ins_lc; i++) out[n++] = scanned[i];
    LineLeaf last = scanned[ins_lc - 1];
    last.content += suffix;
    last.eol_len = end_leaf.eol_len;
    last.eol0 = end_leaf.eol0;
    last.eol1 = end_leaf.eol1;
    out[n++] = last;
    if (n >= 2 && ins_bytes && ins[ins_bytes - 1] == '\r' && next_n && nextb[0] == '\n' && out[n - 2].eol_len == 1 && out[n - 2].eol0 == '\r') {
        out[n - 2].eol_len = 2;
        out[n - 2].eol1 = '\n';
        out[n - 2].content += out[n - 1].content;
        n--;
    }
    if (join_leading_lf) {
        LineLeaf joined{};
        line_leaf_at(store, ver->line_root, sline - 1, &joined, &tmp);
        joined.eol_len = 2;
        joined.eol0 = '\r';
        joined.eol1 = '\n';
        for (U32 i = n; i > 0; i--) out[i] = out[i - 1];
        out[0] = joined;
        n++;
        *start_line = (U32)sline - 1;
    }
    return n;
}

static void line_iter_fill(Store* store, LineCursor* cursor, LineView* view) {
    U8* leaf = node_bytes(store, NodeId{cursor->node[cursor->depth - 1]});
    U8* e = leaf + 16 + cursor->slot[cursor->depth - 1] * 16;
    view->content = get_u64(e);
    view->eol_len = e[8];
    view->eol0 = e[9];
    view->eol1 = e[10];
    view->unit_offset = cursor->unit_offset;
}

bool line_iter_first(Store* store, NodeId root, LineCursor* cursor, LineView* view) {
    if (!cursor || !view || root.v >= store->node_count) return false;
    memset(cursor, 0, sizeof(LineCursor));
    NodeId cur = root;
    while (cursor->depth < 32) {
        U8* n = node_bytes(store, cur);
        cursor->node[cursor->depth] = cur.v;
        cursor->slot[cursor->depth] = 0;
        cursor->depth++;
        if (n[0] == 3) {
            if (n[1] == 0) return false;
            cursor->live = 1;
            line_iter_fill(store, cursor, view);
            return true;
        }
        if (n[0] != 4 || n[1] == 0) return false;
        cur = NodeId{get_u32(n + 16)};
    }
    return false;
}

bool line_iter_next(Store* store, LineCursor* cursor, LineView* view) {
    if (!cursor || !view || !cursor->live || cursor->depth == 0) return false;
    cursor->unit_offset += view->content + view->eol_len;
    cursor->line++;
    U8* leaf = node_bytes(store, NodeId{cursor->node[cursor->depth - 1]});
    U32 slot = cursor->slot[cursor->depth - 1];
    if (slot + 1 < leaf[1]) {
        cursor->slot[cursor->depth - 1] = slot + 1;
        line_iter_fill(store, cursor, view);
        return true;
    }
    U32 depth = cursor->depth - 1;
    while (depth > 0) {
        depth--;
        U8* parent = node_bytes(store, NodeId{cursor->node[depth]});
        U32 child = cursor->slot[depth] + 1;
        if (child < parent[1]) {
            cursor->slot[depth] = child;
            cursor->depth = depth + 1;
            NodeId cur{get_u32(parent + 16 + child * 16)};
            while (cursor->depth < 32) {
                U8* n = node_bytes(store, cur);
                cursor->node[cursor->depth] = cur.v;
                cursor->slot[cursor->depth] = 0;
                cursor->depth++;
                if (n[0] == 3) {
                    if (n[1] == 0) return false;
                    line_iter_fill(store, cursor, view);
                    return true;
                }
                if (n[0] != 4 || n[1] == 0) return false;
                cur = NodeId{get_u32(n + 16)};
            }
            return false;
        }
    }
    cursor->live = 0;
    return false;
}

bool line_iter_seek(Store* store, NodeId root, U64 line, LineCursor* cursor, LineView* view) {
    if (!cursor || !view || root.v >= store->node_count) return false;
    memset(cursor, 0, sizeof(LineCursor));
    NodeId cur = root;
    U64 seen_lines = 0;
    U64 seen_units = 0;
    while (cursor->depth < 32) {
        U8* n = node_bytes(store, cur);
        cursor->node[cursor->depth] = cur.v;
        if (n[0] == 3) {
            if (line < seen_lines || line - seen_lines >= n[1]) return false;
            U32 slot = (U32)(line - seen_lines);
            U64 off = seen_units;
            for (U32 i = 0; i < slot; i++) {
                U8* e = n + 16 + i * 16;
                off += get_u64(e) + e[8];
            }
            cursor->slot[cursor->depth] = slot;
            cursor->depth++;
            cursor->line = (U32)line;
            cursor->unit_offset = off;
            cursor->live = 1;
            line_iter_fill(store, cursor, view);
            return true;
        }
        if (n[0] != 4 || n[1] == 0) return false;
        U32 child = 0;
        for (U32 k = 0; k + 1 < n[1]; k++) {
            U8* e = n + 16 + k * 16;
            U32 ls = get_u32(e + 4);
            U64 mask = 0ull - (U64)(line >= seen_lines + ls);
            seen_lines += ls & (U32)mask;
            seen_units += get_u64(e + 8) & mask;
            child += (U32)(mask & 1u);
        }
        cursor->slot[cursor->depth] = child;
        cursor->depth++;
        cur = NodeId{get_u32(n + 16 + child * 16)};
    }
    return false;
}

}
