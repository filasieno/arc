#include "store/piece_tree.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"
#include <string.h>

namespace textdoc {

static constexpr U32 kPieceBytesAt = 496;

static U64 piece_slot_units(const U8* slot) {
    return get_u32(slot + 13 - (slot[0] >> 7));
}

static U64 piece_slot_bytes(Store* store, const U8* slot) {
    U32 start = get_u32(slot + 5);
    U32 end = get_u32(slot + 9);
    U64 record_bytes = end >= start ? end - start : 0;
    U64 inline_bytes = slot[1];
    U64 inline_mask = 0ull - (U64)(slot[0] >> 7);
    (void)store;
    return (inline_bytes & inline_mask) | (record_bytes & ~inline_mask);
}

static U32 piece_node_count(const U8* n) {
    if (n[0] == 1) return n[1];
    return get_u32(n + 4);
}

void release_leaf_records(Store* store, NodeId id) {
    U8* n = node_bytes(store, id);
    if (n[0] != 1) return;
    for (U32 i = 0; i < n[1]; i++) {
        U8* slot = n + 16 + i * 32;
        if (slot[0] == 0x80) continue;
        RecordId rec{get_u32(slot + 1)};
        if (rec.v < store->record_count && store->records[rec.v].refs > 0) store->records[rec.v].refs--;
    }
}

void retain_leaf_records(Store* store, NodeId id) {
    U8* n = node_bytes(store, id);
    if (n[0] != 1) return;
    for (U32 i = 0; i < n[1]; i++) {
        U8* slot = n + 16 + i * 32;
        if (slot[0] == 0x80) continue;
        RecordId rec{get_u32(slot + 1)};
        if (rec.v < store->record_count) store->records[rec.v].refs++;
    }
}

static void piece_leaf_write(Store* store, NodeId id, const Piece* pieces, U32 count) {
    U8* n = node_bytes(store, id);
    release_leaf_records(store, id);
    n[0] = 1;
    n[1] = (U8)count;
    U64 units = 0;
    U64 bytes = 0;
    memset(n + 16, 0, kPieceLeafCap * 32);
    for (U32 i = 0; i < count; i++) {
        write_piece(n + 16 + i * 32, pieces[i]);
        units += pieces[i].unit_len;
        bytes += piece_slot_bytes(store, n + 16 + i * 32);
    }
    set_u32(n + 4, count);
    set_u64(n + 8, units);
    set_u64(n + kPieceBytesAt, bytes);
    retain_leaf_records(store, id);
}

NodeId make_piece_leaf(Store* store, const Piece* pieces, U32 count) {
    NodeId id = alloc_node(store);
    piece_leaf_write(store, id, pieces, count);
    return id;
}

static void refresh_piece_internal(Store* store, NodeId id) {
    U8* n = node_bytes(store, id);
    U64 units = 0;
    U64 bytes = 0;
    U32 pieces = 0;
    for (U32 i = 0; i < n[1]; i++) {
        NodeId child{get_u32(n + 16 + i * 12)};
        U8* c = node_bytes(store, child);
        U64 sum = get_u64(c + 8);
        set_u64(n + 16 + i * 12 + 4, sum);
        units += sum;
        bytes += get_u64(c + kPieceBytesAt);
        pieces += piece_node_count(c);
    }
    set_u32(n + 4, pieces);
    set_u64(n + 8, units);
    set_u64(n + kPieceBytesAt, bytes);
}

static NodeId make_piece_internal(Store* store, const NodeId* children, U32 count) {
    NodeId id = alloc_node(store);
    U8* n = node_bytes(store, id);
    n[0] = 2;
    n[1] = (U8)count;
    for (U32 i = 0; i < count; i++) set_u32(n + 16 + i * 12, children[i].v);
    refresh_piece_internal(store, id);
    return id;
}

U32 piece_count_of(Store* store, NodeId root) {
    return piece_node_count(node_bytes(store, root));
}

U64 piece_bytes_of(Store* store, NodeId root) {
    return get_u64(node_bytes(store, root) + kPieceBytesAt);
}

U64 piece_units_of(Store* store, NodeId root) {
    return get_u64(node_bytes(store, root) + 8);
}

NodeId piece_at_index(Store* store, NodeId root, U32 index, Piece* out) {
    U8* n = node_bytes(store, root);
    if (n[0] == 1) {
        if (index >= n[1]) return NodeId{0xFFFFFFFFu};
        *out = read_piece(n + 16 + index * 32);
        return root;
    }
    for (U32 i = 0; i < n[1]; i++) {
        NodeId child{get_u32(n + 16 + i * 12)};
        U32 c = piece_node_count(node_bytes(store, child));
        if (index < c) return piece_at_index(store, child, index, out);
        index -= c;
    }
    return NodeId{0xFFFFFFFFu};
}

static U32 piece_collect_into(Store* store, NodeId root, Piece* out, U32 cap, U32 count) {
    U8* n = node_bytes(store, root);
    if (n[0] == 1) {
        for (U32 i = 0; i < n[1] && count < cap; i++) out[count++] = read_piece(n + 16 + i * 32);
        return count;
    }
    for (U32 i = 0; i < n[1]; i++) count = piece_collect_into(store, NodeId{get_u32(n + 16 + i * 12)}, out, cap, count);
    return count;
}

U32 piece_collect(Store* store, NodeId root, Piece* out, U32 cap) {
    return piece_collect_into(store, root, out, cap, 0);
}

const U8* piece_bytes_at(Store* store, NodeId root, U32 index, U64* bytes) {
    U8* n = node_bytes(store, root);
    if (n[0] == 1) {
        if (index >= n[1]) {
            *bytes = 0;
            return nullptr;
        }
        U8* slot = n + 16 + index * 32;
        if (slot[0] == 0x80) {
            *bytes = slot[1];
            return slot + 2;
        }
        Piece p = read_piece(slot);
        return piece_text(store, p, bytes);
    }
    for (U32 i = 0; i < n[1]; i++) {
        NodeId child{get_u32(n + 16 + i * 12)};
        U32 c = piece_node_count(node_bytes(store, child));
        if (index < c) return piece_bytes_at(store, child, index, bytes);
        index -= c;
    }
    *bytes = 0;
    return nullptr;
}

static NodeId build_piece_level_nodes(Store* store, const NodeId* nodes, U32 count) {
    if (count <= kPieceFan) return make_piece_internal(store, nodes, count);
    U32 groups = balanced_groups(count, kPieceFan, kPieceFanMin);
    NodeId* parents = (NodeId*)arena_alloc(temp_arena(store), sizeof(NodeId) * groups, 4);
    U32 begin = 0;
    for (U32 g = 0; g < groups; g++) {
        U32 n = (count - begin) / (groups - g);
        if (n < kPieceFanMin) n = kPieceFanMin;
        if (n > kPieceFan) n = kPieceFan;
        parents[g] = make_piece_internal(store, nodes + begin, n);
        begin += n;
    }
    return build_piece_level_nodes(store, parents, groups);
}

NodeId build_piece_tree_from_pieces(Store* store, const Piece* pieces, U32 count) {
    if (count == 0) {
        Piece empty{};
        return make_piece_leaf(store, &empty, 0);
    }
    if (count <= kPieceLeafCap) return make_piece_leaf(store, pieces, count);
    U32 leaf_count = balanced_groups(count, kPieceLeafCap, kPieceLeafMin);
    NodeId* leaves = (NodeId*)arena_alloc(temp_arena(store), sizeof(NodeId) * leaf_count, 4);
    U32 begin = 0;
    for (U32 i = 0; i < leaf_count; i++) {
        U32 n = (count - begin) / (leaf_count - i);
        if (n < kPieceLeafMin) n = kPieceLeafMin;
        if (n > kPieceLeafCap) n = kPieceLeafCap;
        leaves[i] = make_piece_leaf(store, pieces + begin, n);
        begin += n;
    }
    return build_piece_level_nodes(store, leaves, leaf_count);
}

static void piece_seek_units(Store* store, NodeId root, U64 offset, Path* path, U32* leaf_index, U64* local, U64* leaf_base) {
    path->depth = 0;
    NodeId cur = root;
    U64 base = 0;
    while (path->depth < kPathMax) {
        path->frames[path->depth].node = cur;
        path->frames[path->depth].child = 0;
        U8* n = node_bytes(store, cur);
        if (n[0] == 1) {
            U64 seen = 0;
            U64 local_off = offset > base ? offset - base : 0;
            U32 i = 0;
            U64 unit_len = n[1] ? piece_slot_units(n + 16) : 0;
            for (U32 k = 0; k + 1 < n[1]; k++) {
                U64 len = piece_slot_units(n + 16 + k * 32);
                U64 mask = 0ull - (U64)(local_off >= seen + len);
                seen += len & mask;
                i += (U32)(mask & 1u);
            }
            if (n[1]) unit_len = piece_slot_units(n + 16 + i * 32);
            *leaf_index = i;
            *local = local_off > seen ? local_off - seen : 0;
            if (*local > unit_len) *local = unit_len;
            path->frames[path->depth].child = i;
            path->depth++;
            *leaf_base = base;
            return;
        }
        U64 seen = 0;
        U64 local_off = offset > base ? offset - base : 0;
        U32 child = 0;
        for (U32 k = 0; k + 1 < n[1]; k++) {
            U64 sum = get_u64(n + 16 + k * 12 + 4);
            U64 mask = 0ull - (U64)(local_off >= seen + sum);
            seen += sum & mask;
            child += (U32)(mask & 1u);
        }
        path->frames[path->depth].child = child;
        cur = NodeId{get_u32(n + 16 + child * 12)};
        base += seen;
        path->depth++;
    }
}

static void refresh_piece_path(Store* store, Path* path) {
    for (U32 i = path->depth; i > 1; i--) {
        path->frames[i - 2].node = writable(store, path->frames[i - 2].node);
        if (i > 2) {
            U8* gp = node_bytes(store, path->frames[i - 3].node);
            set_u32(gp + 16 + path->frames[i - 3].child * 12, path->frames[i - 2].node.v);
        }
        U8* parent = node_bytes(store, path->frames[i - 2].node);
        set_u32(parent + 16 + path->frames[i - 2].child * 12, path->frames[i - 1].node.v);
        refresh_piece_internal(store, path->frames[i - 2].node);
    }
}

static NodeId piece_collapse_root(Store* store, NodeId root) {
    U8* n = node_bytes(store, root);
    while (n[0] == 2 && n[1] == 1) {
        root = NodeId{get_u32(n + 16)};
        n = node_bytes(store, root);
    }
    return root;
}

static U32 read_piece_leaf(Store* store, NodeId leaf, Piece* out) {
    U8* n = node_bytes(store, leaf);
    U32 count = n[1];
    for (U32 i = 0; i < count; i++) out[i] = read_piece(n + 16 + i * 32);
    return count;
}

static NodeId piece_install_leaf_nodes(Store* store, Path* path, const NodeId* leaves, U32 leaf_count) {
    if (path->depth == 1) {
        if (leaf_count == 1) return leaves[0];
        return build_piece_level_nodes(store, leaves, leaf_count);
    }
    NodeId parent_id = writable(store, path->frames[path->depth - 2].node);
    path->frames[path->depth - 2].node = parent_id;
    U8* parent = node_bytes(store, parent_id);
    U32 child = path->frames[path->depth - 2].child;
    U32 old_count = parent[1];
    if (old_count - 1 + leaf_count <= kPieceFan) {
        NodeId kids[kPieceFan];
        U32 n = 0;
        for (U32 i = 0; i < child; i++) kids[n++] = NodeId{get_u32(parent + 16 + i * 12)};
        for (U32 i = 0; i < leaf_count; i++) kids[n++] = leaves[i];
        for (U32 i = child + 1; i < old_count; i++) kids[n++] = NodeId{get_u32(parent + 16 + i * 12)};
        parent[1] = (U8)n;
        for (U32 i = 0; i < n; i++) set_u32(parent + 16 + i * 12, kids[i].v);
        refresh_piece_internal(store, parent_id);
        path->frames[path->depth - 1].node = leaves[0];
        refresh_piece_path(store, path);
        return piece_collapse_root(store, path->frames[0].node);
    }
    NodeId kids[kPieceFan + 16];
    U32 n = 0;
    for (U32 i = 0; i < child; i++) kids[n++] = NodeId{get_u32(parent + 16 + i * 12)};
    for (U32 i = 0; i < leaf_count; i++) kids[n++] = leaves[i];
    for (U32 i = child + 1; i < old_count; i++) kids[n++] = NodeId{get_u32(parent + 16 + i * 12)};
    U32 mid = n / 2;
    NodeId left = make_piece_internal(store, kids, mid);
    NodeId right = make_piece_internal(store, kids + mid, n - mid);
    if (path->depth == 2) {
        NodeId roots[2] = {left, right};
        return make_piece_internal(store, roots, 2);
    }
    path->frames[path->depth - 2].node = left;
    NodeId extra[2] = {left, right};
    Path up = *path;
    up.depth = path->depth - 1;
    return piece_install_leaf_nodes(store, &up, extra, 2);
}

static NodeId piece_rewrite_one_leaf(Store* store, NodeId root, Path* path, const Piece* pieces, U32 count) {
    path_writable(store, path);
    NodeId leaf = path->frames[path->depth - 1].node;
    if (count <= kPieceLeafCap) {
        if (count == 0) {
            Piece empty{};
            piece_leaf_write(store, leaf, &empty, 0);
        } else {
            piece_leaf_write(store, leaf, pieces, count);
        }
        refresh_piece_path(store, path);
        NodeId out = path->depth ? path->frames[0].node : root;
        return piece_collapse_root(store, out);
    }
    U32 leaf_count = balanced_groups(count, kPieceLeafCap, kPieceLeafMin);
    NodeId* leaves = (NodeId*)arena_alloc(temp_arena(store), sizeof(NodeId) * leaf_count, 4);
    U32 begin = 0;
    for (U32 i = 0; i < leaf_count; i++) {
        U32 n = (count - begin) / (leaf_count - i);
        if (n < kPieceLeafMin) n = kPieceLeafMin;
        if (n > kPieceLeafCap) n = kPieceLeafCap;
        leaves[i] = make_piece_leaf(store, pieces + begin, n);
        begin += n;
    }
    return piece_install_leaf_nodes(store, path, leaves, leaf_count);
}

static U32 splice_piece_list(Store* store, TextDocId doc, const Piece* old_pieces, U32 old_count, U64 base, U64 start, U64 end, const Piece* added, U32 added_count, Piece* out) {
    U32 n = 0;
    U64 seen = base;
    U8 placed = 0;
    for (U32 i = 0; i < old_count; i++) {
        Piece p = old_pieces[i];
        U64 piece_end = seen + p.unit_len;
        if (p.unit_len == 0) {
            seen = piece_end;
            continue;
        }
        if (piece_end <= start || (start < end && seen >= end) || (start == end && seen >= start && placed)) {
            out[n++] = p;
            seen = piece_end;
            continue;
        }
        if (start == end && seen >= start) {
            for (U32 a = 0; a < added_count; a++) out[n++] = added[a];
            placed = 1;
            out[n++] = p;
            seen = piece_end;
            continue;
        }
        if (seen < start) {
            Piece prefix = piece_prefix_units(store, doc, store->write_version, p, start - seen);
            if (prefix.unit_len) out[n++] = prefix;
        }
        if (!placed) {
            for (U32 a = 0; a < added_count; a++) out[n++] = added[a];
            placed = 1;
        }
        if (piece_end > end) {
            Piece suffix = piece_suffix_units(store, doc, store->write_version, p, end - seen);
            if (suffix.unit_len) out[n++] = suffix;
        }
        seen = piece_end;
    }
    if (!placed) {
        for (U32 a = 0; a < added_count; a++) out[n++] = added[a];
    }
    return n;
}

static NodeId piece_child_at(Store* store, NodeId parent, U32 index) {
    return NodeId{get_u32(node_bytes(store, parent) + 16 + index * 12)};
}

static void piece_set_child(Store* store, NodeId parent, U32 index, NodeId child) {
    set_u32(node_bytes(store, parent) + 16 + index * 12, child.v);
}

static void piece_remove_child(Store* store, NodeId parent, U32 index) {
    U8* n = node_bytes(store, parent);
    U32 count = n[1];
    if (index >= count) return;
    for (U32 i = index; i + 1 < count; i++) memcpy(n + 16 + i * 12, n + 16 + (i + 1) * 12, 12);
    n[1] = (U8)(count - 1);
    refresh_piece_internal(store, parent);
}

static U32 piece_node_count(Store* store, NodeId id) { return node_bytes(store, id)[1]; }

static void piece_borrow_from_right(Store* store, NodeId left, NodeId right, U8 left_is_leaf) {
    left = writable(store, left);
    right = writable(store, right);
    if (left_is_leaf) {
        Piece a[kPieceLeafCap + 1];
        Piece b[kPieceLeafCap];
        U32 na = read_piece_leaf(store, left, a);
        U32 nb = read_piece_leaf(store, right, b);
        a[na++] = b[0];
        for (U32 i = 1; i < nb; i++) b[i - 1] = b[i];
        piece_leaf_write(store, left, a, na);
        piece_leaf_write(store, right, b, nb - 1);
    } else {
        U8* l = node_bytes(store, left);
        U8* r = node_bytes(store, right);
        piece_set_child(store, left, l[1], piece_child_at(store, right, 0));
        l[1] = (U8)(l[1] + 1);
        for (U32 i = 1; i < r[1]; i++) memcpy(r + 16 + (i - 1) * 12, r + 16 + i * 12, 12);
        r[1] = (U8)(r[1] - 1);
        refresh_piece_internal(store, left);
        refresh_piece_internal(store, right);
    }
}

static void piece_borrow_from_left(Store* store, NodeId left, NodeId right, U8 right_is_leaf) {
    left = writable(store, left);
    right = writable(store, right);
    if (right_is_leaf) {
        Piece a[kPieceLeafCap];
        Piece b[kPieceLeafCap + 1];
        U32 na = read_piece_leaf(store, left, a);
        U32 nb = read_piece_leaf(store, right, b);
        for (U32 i = nb; i > 0; i--) b[i] = b[i - 1];
        b[0] = a[na - 1];
        piece_leaf_write(store, left, a, na - 1);
        piece_leaf_write(store, right, b, nb + 1);
    } else {
        U8* l = node_bytes(store, left);
        U8* r = node_bytes(store, right);
        for (U32 i = r[1]; i > 0; i--) memcpy(r + 16 + i * 12, r + 16 + (i - 1) * 12, 12);
        piece_set_child(store, right, 0, piece_child_at(store, left, l[1] - 1));
        r[1] = (U8)(r[1] + 1);
        l[1] = (U8)(l[1] - 1);
        refresh_piece_internal(store, left);
        refresh_piece_internal(store, right);
    }
}

static void piece_merge_into_left(Store* store, NodeId left, NodeId right, U8 leaf) {
    left = writable(store, left);
    right = writable(store, right);
    if (leaf) {
        Piece a[kPieceLeafCap * 2];
        U32 na = read_piece_leaf(store, left, a);
        U32 nb = read_piece_leaf(store, right, a + na);
        piece_leaf_write(store, left, a, na + nb);
    } else {
        U8* l = node_bytes(store, left);
        U8* r = node_bytes(store, right);
        U32 base = l[1];
        for (U32 i = 0; i < r[1]; i++) piece_set_child(store, left, base + i, piece_child_at(store, right, i));
        l[1] = (U8)(base + r[1]);
        refresh_piece_internal(store, left);
    }
}

static NodeId piece_rebalance_at(Store* store, NodeId root, U64 offset) {
    if (node_bytes(store, root)[0] == 1) return root;
    for (U32 guard = 0; guard < 64; guard++) {
        Path path{};
        U32 leaf_index = 0;
        U64 local = 0;
        U64 leaf_base = 0;
        U64 units = piece_units_of(store, root);
        if (offset > units) offset = units;
        piece_seek_units(store, root, offset, &path, &leaf_index, &local, &leaf_base);
        path_writable(store, &path);
        root = path.frames[0].node;
        U8 changed = 0;
        for (U32 d = path.depth - 1; d > 0; d--) {
            NodeId node = path.frames[d].node;
            NodeId parent = writable(store, path.frames[d - 1].node);
            path.frames[d - 1].node = parent;
            if (d > 1) piece_set_child(store, path.frames[d - 2].node, path.frames[d - 2].child, parent);
            U32 index = path.frames[d - 1].child;
            U8* pn = node_bytes(store, parent);
            U8 leaf = node_bytes(store, node)[0] == 1;
            U32 min = leaf ? kPieceLeafMin : kPieceFanMin;
            U32 cap = leaf ? kPieceLeafCap : kPieceFan;
            U32 count = piece_node_count(store, node);
            if (count == 0 && pn[1] > 1) {
                piece_remove_child(store, parent, index);
                changed = 1;
                break;
            }
            if (d == 1 && pn[1] == 1) break;
            if (count >= min) {
                refresh_piece_internal(store, parent);
                continue;
            }
            if (index + 1 < pn[1]) {
                NodeId right = writable(store, piece_child_at(store, parent, index + 1));
                piece_set_child(store, parent, index + 1, right);
                U32 rc = piece_node_count(store, right);
                if (rc > min) {
                    piece_borrow_from_right(store, node, right, leaf);
                    refresh_piece_internal(store, parent);
                    changed = 1;
                    break;
                }
                if (count + rc <= cap) {
                    piece_merge_into_left(store, node, right, leaf);
                    piece_remove_child(store, parent, index + 1);
                    changed = 1;
                    break;
                }
            }
            if (index > 0) {
                NodeId left = writable(store, piece_child_at(store, parent, index - 1));
                piece_set_child(store, parent, index - 1, left);
                U32 lc = piece_node_count(store, left);
                if (lc > min) {
                    piece_borrow_from_left(store, left, node, leaf);
                    refresh_piece_internal(store, parent);
                    changed = 1;
                    break;
                }
                if (lc + count <= cap) {
                    piece_merge_into_left(store, left, node, leaf);
                    piece_remove_child(store, parent, index);
                    changed = 1;
                    break;
                }
            }
            refresh_piece_internal(store, parent);
        }
        root = piece_collapse_root(store, path.frames[0].node);
        if (!changed) break;
    }
    return piece_collapse_root(store, root);
}

static U32 piece_join_layer(const Path* start, const Path* end) {
    U32 join = 0;
    U32 limit = start->depth < end->depth ? start->depth : end->depth;
    while (join + 1 < limit && start->frames[join].node.v == end->frames[join].node.v) join++;
    if (join > 0 && start->frames[join].node.v != end->frames[join].node.v) join--;
    return join;
}

static void piece_drop_child_range(Store* store, NodeId node, U32 first, U32 last) {
    U8* n = node_bytes(store, node);
    if (n[0] != 2 || first > last || last >= n[1]) return;
    U32 count = n[1];
    U32 w = 0;
    for (U32 i = 0; i < count; i++) {
        if (i >= first && i <= last) continue;
        if (w != i) memcpy(n + 16 + w * 12, n + 16 + i * 12, 12);
        w++;
    }
    n[1] = (U8)w;
    refresh_piece_internal(store, node);
}

static NodeId piece_merge_inline_leaves(Store* store, TextDocId doc, NodeId root);
static NodeId piece_replace_units_raw(Store* store, TextDocId doc, NodeId root, U64 start, U64 end, const Piece* added, U32 added_count);

NodeId piece_replace_units(Store* store, TextDocId doc, NodeId root, U64 start, U64 end, const Piece* added, U32 added_count) {
    return piece_merge_inline_leaves(store, doc, piece_replace_units_raw(store, doc, root, start, end, added, added_count));
}

static NodeId piece_replace_units_raw(Store* store, TextDocId doc, NodeId root, U64 start, U64 end, const Piece* added, U32 added_count) {
    Path path{};
    U32 leaf_index = 0;
    U64 local = 0;
    U64 leaf_base = 0;
    piece_seek_units(store, root, start, &path, &leaf_index, &local, &leaf_base);
    Path end_path{};
    U32 end_index = 0;
    U64 end_local = 0;
    U64 end_base = 0;
    piece_seek_units(store, root, end, &end_path, &end_index, &end_local, &end_base);
    U8 same_leaf = path.frames[path.depth - 1].node.v == end_path.frames[end_path.depth - 1].node.v;
    if (same_leaf) {
        Piece old_pieces[kPieceLeafCap];
        U32 old_count = read_piece_leaf(store, path.frames[path.depth - 1].node, old_pieces);
        Piece next[kPieceLeafCap + 64];
        U32 next_count = splice_piece_list(store, doc, old_pieces, old_count, leaf_base, start, end, added, added_count, next);
        Piece merged[kPieceLeafCap + 64];
        U32 merged_count = merge_inline_pieces(store, doc, store->write_version, next, next_count, merged);
        return piece_rebalance_at(store, piece_rewrite_one_leaf(store, root, &path, merged, merged_count), start);
    }

    path_writable(store, &path);
    piece_seek_units(store, path.frames[0].node, end, &end_path, &end_index, &end_local, &end_base);
    path_writable(store, &end_path);

    Piece start_old[kPieceLeafCap];
    U32 start_count = read_piece_leaf(store, path.frames[path.depth - 1].node, start_old);
    Piece start_next[kPieceLeafCap + 64];
    U32 start_next_count = 0;
    U64 seen = leaf_base;
    U8 placed = 0;
    for (U32 i = 0; i < start_count; i++) {
        Piece p = start_old[i];
        U64 piece_end = seen + p.unit_len;
        if (piece_end <= start) {
            start_next[start_next_count++] = p;
            seen = piece_end;
            continue;
        }
        if (seen < start) {
            Piece prefix = piece_prefix_units(store, doc, store->write_version, p, start - seen);
            if (prefix.unit_len) start_next[start_next_count++] = prefix;
        }
        if (!placed) {
            for (U32 a = 0; a < added_count; a++) start_next[start_next_count++] = added[a];
            placed = 1;
        }
        break;
    }
    if (!placed) {
        for (U32 a = 0; a < added_count; a++) start_next[start_next_count++] = added[a];
    }
    Piece start_merged[kPieceLeafCap + 64];
    start_next_count = merge_inline_pieces(store, doc, store->write_version, start_next, start_next_count, start_merged);
    memcpy(start_next, start_merged, sizeof(Piece) * start_next_count);

    Piece end_old[kPieceLeafCap];
    U32 end_count = read_piece_leaf(store, end_path.frames[end_path.depth - 1].node, end_old);
    Piece end_next[kPieceLeafCap + 8];
    U32 end_next_count = 0;
    seen = end_base;
    for (U32 i = 0; i < end_count; i++) {
        Piece p = end_old[i];
        U64 piece_end = seen + p.unit_len;
        if (seen >= end) {
            end_next[end_next_count++] = p;
        } else if (piece_end > end) {
            Piece suffix = piece_suffix_units(store, doc, store->write_version, p, end - seen);
            if (suffix.unit_len) end_next[end_next_count++] = suffix;
        }
        seen = piece_end;
    }
    Piece end_merged[kPieceLeafCap + 8];
    end_next_count = merge_inline_pieces(store, doc, store->write_version, end_next, end_next_count, end_merged);
    memcpy(end_next, end_merged, sizeof(Piece) * end_next_count);

    NodeId start_leaf = path.frames[path.depth - 1].node;
    NodeId end_leaf = end_path.frames[end_path.depth - 1].node;
    if (start_next_count + end_next_count <= kPieceLeafCap) {
        Piece joined[kPieceLeafCap * 2];
        U32 joined_count = 0;
        for (U32 i = 0; i < start_next_count; i++) joined[joined_count++] = start_next[i];
        for (U32 i = 0; i < end_next_count; i++) joined[joined_count++] = end_next[i];
        Piece merged[kPieceLeafCap];
        U32 merged_count = merge_inline_pieces(store, doc, store->write_version, joined, joined_count, merged);
        piece_leaf_write(store, start_leaf, merged, merged_count);
        start_next_count = merged_count;
        end_next_count = 0;
    } else {
        if (start_next_count == 0) {
            Piece empty{};
            piece_leaf_write(store, start_leaf, &empty, 0);
        } else if (start_next_count <= kPieceLeafCap) {
            piece_leaf_write(store, start_leaf, start_next, start_next_count);
        } else {
            return piece_rebalance_at(store, piece_rewrite_one_leaf(store, root, &path, start_next, start_next_count), start);
        }
        if (end_next_count == 0) {
            Piece empty{};
            piece_leaf_write(store, end_leaf, &empty, 0);
        } else {
            piece_leaf_write(store, end_leaf, end_next, end_next_count);
        }
    }

    U8 merged_edges = end_next_count == 0;
    if (path.depth >= 2 && end_path.depth >= 2 && path.frames[path.depth - 2].node.v == end_path.frames[end_path.depth - 2].node.v) {
        NodeId parent = writable(store, path.frames[path.depth - 2].node);
        path.frames[path.depth - 2].node = parent;
        end_path.frames[end_path.depth - 2].node = parent;
        U32 left = path.frames[path.depth - 2].child;
        U32 right = end_path.frames[end_path.depth - 2].child;
        if (merged_edges && right > left) piece_drop_child_range(store, parent, left + 1, right);
        else if (!merged_edges && right > left + 1) piece_drop_child_range(store, parent, left + 1, right - 1);
        refresh_piece_path(store, &path);
    } else {
        if (path.depth >= 2) {
            NodeId parent = writable(store, path.frames[path.depth - 2].node);
            path.frames[path.depth - 2].node = parent;
            U8* n = node_bytes(store, parent);
            U32 left = path.frames[path.depth - 2].child;
            if (left + 1 < n[1]) piece_drop_child_range(store, parent, left + 1, (U32)n[1] - 1);
            refresh_piece_path(store, &path);
        }
        if (!merged_edges && end_path.depth >= 2) {
            NodeId end_parent = writable(store, end_path.frames[end_path.depth - 2].node);
            end_path.frames[end_path.depth - 2].node = end_parent;
            U32 right = end_path.frames[end_path.depth - 2].child;
            if (right > 0) piece_drop_child_range(store, end_parent, 0, right - 1);
            refresh_piece_path(store, &end_path);
        }
        U32 join = piece_join_layer(&path, &end_path);
        if (join + 1 < path.depth && join + 1 < end_path.depth) {
            NodeId join_node = writable(store, path.frames[join].node);
            U32 left = path.frames[join].child;
            U32 right = end_path.frames[join].child;
            if (right > left + 1) piece_drop_child_range(store, join_node, left + 1, right - 1);
            path.frames[join].node = join_node;
            refresh_piece_path(store, &path);
        }
    }
    NodeId out = path.frames[0].node;
    return piece_rebalance_at(store, piece_collapse_root(store, out), start);
}

static U8 piece_has_adjacent_inline(Store* store, NodeId root, U8* prev_inline) {
    U8* n = node_bytes(store, root);
    if (n[0] == 1) {
        for (U32 i = 0; i < n[1]; i++) {
            U8 inline_piece = n[16 + i * 32] == 0x80;
            if (*prev_inline && inline_piece) return 1;
            *prev_inline = inline_piece;
        }
        return 0;
    }
    for (U32 i = 0; i < n[1]; i++) {
        if (piece_has_adjacent_inline(store, NodeId{get_u32(n + 16 + i * 12)}, prev_inline)) return 1;
    }
    return 0;
}

U32 piece_index_at_units(Store* store, NodeId root, U64 units, U64* piece_base) {
    Path path{};
    U32 leaf_index = 0;
    U64 local = 0;
    U64 leaf_base = 0;
    piece_seek_units(store, root, units, &path, &leaf_index, &local, &leaf_base);
    U32 index = leaf_index;
    U64 base = leaf_base;
    for (U32 d = 0; d + 1 < path.depth; d++) {
        U8* n = node_bytes(store, path.frames[d].node);
        for (U32 c = 0; c < path.frames[d].child; c++) {
            index += piece_node_count(node_bytes(store, NodeId{get_u32(n + 16 + c * 12)}));
        }
    }
    U8* leaf = node_bytes(store, path.frames[path.depth - 1].node);
    for (U32 i = 0; i < leaf_index; i++) base += piece_slot_units(leaf + 16 + i * 32);
    if (piece_base) *piece_base = base;
    return index;
}

static NodeId piece_merge_inline_leaves(Store* store, TextDocId doc, NodeId root) {
    U32 count = piece_count_of(store, root);
    if (count < 2) return root;
    U8 prev_inline = 0;
    if (!piece_has_adjacent_inline(store, root, &prev_inline)) return root;
    Piece* pieces = (Piece*)arena_alloc(temp_arena(store), sizeof(Piece) * count, 8);
    piece_collect(store, root, pieces, count);
    Piece* merged = (Piece*)arena_alloc(temp_arena(store), sizeof(Piece) * count, 8);
    U32 merged_count = merge_inline_pieces(store, doc, store->write_version, pieces, count, merged);
    if (merged_count == count) return root;
    return build_piece_tree_from_pieces(store, merged, merged_count);
}

static void piece_iter_fill(Store* store, PieceCursor* cursor, PieceView* view) {
    U8* leaf = node_bytes(store, NodeId{cursor->node[cursor->depth - 1]});
    U32 slot = cursor->slot[cursor->depth - 1];
    U8* e = leaf + 16 + slot * 32;
    view->piece = read_piece(e);
    if (e[0] == 0x80) {
        view->bytes = e + 2;
        view->len = e[1];
    } else {
        view->bytes = piece_text(store, view->piece, &view->len);
    }
    view->unit_offset = cursor->unit_offset;
}

bool piece_iter_first(Store* store, NodeId root, PieceCursor* cursor, PieceView* view) {
    if (!cursor || !view || root.v >= store->node_count) return false;
    memset(cursor, 0, sizeof(PieceCursor));
    NodeId cur = root;
    U64 base = 0;
    while (cursor->depth < 32) {
        U8* n = node_bytes(store, cur);
        cursor->node[cursor->depth] = cur.v;
        cursor->slot[cursor->depth] = 0;
        cursor->depth++;
        if (n[0] == 1) {
            if (n[1] == 0) return false;
            cursor->live = 1;
            cursor->index = 0;
            cursor->unit_offset = 0;
            piece_iter_fill(store, cursor, view);
            return true;
        }
        if (n[0] != 2 || n[1] == 0) return false;
        cur = NodeId{get_u32(n + 16)};
        (void)base;
    }
    return false;
}

bool piece_iter_next(Store* store, PieceCursor* cursor, PieceView* view) {
    if (!cursor || !view || !cursor->live || cursor->depth == 0) return false;
    U8* leaf = node_bytes(store, NodeId{cursor->node[cursor->depth - 1]});
    U32 slot = cursor->slot[cursor->depth - 1];
    cursor->unit_offset += piece_slot_units(leaf + 16 + slot * 32);
    cursor->index++;
    if (slot + 1 < leaf[1]) {
        cursor->slot[cursor->depth - 1] = slot + 1;
        piece_iter_fill(store, cursor, view);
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
            NodeId cur{get_u32(parent + 16 + child * 12)};
            while (cursor->depth < 32) {
                U8* n = node_bytes(store, cur);
                cursor->node[cursor->depth] = cur.v;
                cursor->slot[cursor->depth] = 0;
                cursor->depth++;
                if (n[0] == 1) {
                    if (n[1] == 0) return false;
                    piece_iter_fill(store, cursor, view);
                    return true;
                }
                if (n[0] != 2 || n[1] == 0) return false;
                cur = NodeId{get_u32(n + 16)};
            }
            return false;
        }
    }
    cursor->live = 0;
    return false;
}

bool piece_iter_seek(Store* store, NodeId root, U64 units, PieceCursor* cursor, PieceView* view) {
    if (!cursor || !view || root.v >= store->node_count) return false;
    Path path{};
    U32 leaf_index = 0;
    U64 local = 0;
    U64 leaf_base = 0;
    piece_seek_units(store, root, units, &path, &leaf_index, &local, &leaf_base);
    if (path.depth == 0) return false;
    memset(cursor, 0, sizeof(PieceCursor));
    cursor->depth = path.depth;
    U32 index = leaf_index;
    for (U32 d = 0; d < path.depth; d++) {
        cursor->node[d] = path.frames[d].node.v;
        cursor->slot[d] = d + 1 == path.depth ? leaf_index : path.frames[d].child;
    }
    for (U32 d = 0; d + 1 < path.depth; d++) {
        U8* n = node_bytes(store, path.frames[d].node);
        for (U32 c = 0; c < path.frames[d].child; c++) {
            index += piece_node_count(node_bytes(store, NodeId{get_u32(n + 16 + c * 12)}));
        }
    }
    U8* leaf = node_bytes(store, path.frames[path.depth - 1].node);
    if (leaf[0] != 1 || leaf[1] == 0 || leaf_index >= leaf[1]) return false;
    U64 base = leaf_base;
    for (U32 i = 0; i < leaf_index; i++) base += piece_slot_units(leaf + 16 + i * 32);
    cursor->index = index;
    cursor->unit_offset = base;
    cursor->live = 1;
    piece_iter_fill(store, cursor, view);
    return true;
}

}
