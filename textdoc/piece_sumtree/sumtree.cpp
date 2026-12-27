#include "piece_sumtree/sum_internal.hpp"

#include <string.h>

namespace textdoc {

static NodeId collapse_root(Store* store, NodeId root) {
    U8* n = sum_node_bytes(store, root);
    while (n[0] == 2 && n[1] == 1) {
        root = NodeId{internal_child_id(store, root, 0)};
        n = sum_node_bytes(store, root);
    }
    return root;
}

static U32 node_height(Store* store, NodeId id) {
    U32 h = 0;
    U8* n = sum_node_bytes(store, id);
    while (n[0] == 2 && n[1] > 0 && h < kSumPathMax) {
        id = NodeId{internal_child_id(store, id, 0)};
        n = sum_node_bytes(store, id);
        h++;
    }
    return h;
}

static U32 balanced_groups(U32 count, U32 cap, U32 min) {
    if (count <= cap) return 1;
    U32 groups = (count + cap - 1) / cap;
    while (groups > 1 && count < groups * min) groups--;
    return groups;
}

static NodeId build_level(Store* store, const NodeId* nodes, U32 count) {
    U32 fan = sum_fan_cap();
    U32 min = sum_fan_min();
    if (count <= fan) return make_internal(store, nodes, count);
    U32 groups = balanced_groups(count, fan, min);
    NodeId* parents = (NodeId*)arena_alloc(temp_arena(store), sizeof(NodeId) * groups, 4);
    U32 begin = 0;
    for (U32 g = 0; g < groups; g++) {
        U32 n = (count - begin) / (groups - g);
        if (n < min) n = min;
        if (n > fan) n = fan;
        parents[g] = make_internal(store, nodes + begin, n);
        begin += n;
    }
    return build_level(store, parents, groups);
}

NodeId build_tree_from_pieces(Store* store, const SumPiece* pieces, U32 count) {
    U32 leaf_cap = sum_leaf_cap();
    U32 leaf_min = sum_leaf_min();
    if (count == 0) {
        SumPiece empty{};
        return make_leaf(store, &empty, 0);
    }
    if (count <= leaf_cap) return make_leaf(store, pieces, count);
    U32 leaf_count = balanced_groups(count, leaf_cap, leaf_min);
    NodeId* leaves = (NodeId*)arena_alloc(temp_arena(store), sizeof(NodeId) * leaf_count, 4);
    U32 begin = 0;
    for (U32 i = 0; i < leaf_count; i++) {
        U32 n = (count - begin) / (leaf_count - i);
        if (n < leaf_min) n = leaf_min;
        if (n > leaf_cap) n = leaf_cap;
        leaves[i] = make_leaf(store, pieces + begin, n);
        begin += n;
    }
    return build_level(store, leaves, leaf_count);
}

U32 piece_count_of(Store* store, NodeId root) {
    if (root.v >= store->node_count) return 0;
    return get_u32(sum_node_bytes(store, root) + 4);
}

U64 piece_units_of(Store* store, NodeId root) {
    if (root.v >= store->node_count) return 0;
    return get_u64(sum_node_bytes(store, root) + 8);
}

U64 piece_bytes_of(Store* store, NodeId root) {
    if (root.v >= store->node_count) return 0;
    return get_u64(sum_node_bytes(store, root) + 16);
}

U32 piece_breaks_of(Store* store, NodeId root) {
    if (root.v >= store->node_count) return 0;
    return get_u32(sum_node_bytes(store, root) + 24);
}

U64 piece_line_count_of(Store* store, NodeId root) {
    return (U64)piece_breaks_of(store, root) + 1;
}

bool piece_at_index(Store* store, NodeId root, U32 index, SumPiece* out) {
    U8* n = sum_node_bytes(store, root);
    if (n[0] == 1) {
        if (index >= n[1]) return false;
        *out = leaf_piece(store, root, index);
        return true;
    }
    for (U32 i = 0; i < n[1]; i++) {
        NodeId child{internal_child_id(store, root, i)};
        U32 c = piece_count_of(store, child);
        if (index < c) return piece_at_index(store, child, index, out);
        index -= c;
    }
    return false;
}

const U8* piece_bytes_at(Store* store, NodeId root, U32 index, U64* bytes) {
    SumPiece p{};
    if (!piece_at_index(store, root, index, &p)) {
        *bytes = 0;
        return nullptr;
    }
    return sum_piece_text(store, p, bytes);
}

static void seek_units(Store* store, NodeId root, U64 offset, SumPath* path, U32* leaf_index, U64* local, U64* leaf_base) {
    path->depth = 0;
    NodeId cur = root;
    U64 base = 0;
    while (path->depth < kSumPathMax) {
        path->frames[path->depth].node = cur;
        path->frames[path->depth].child = 0;
        U8* n = sum_node_bytes(store, cur);
        if (n[0] == 1) {
            U64 seen = 0;
            U64 local_off = offset > base ? offset - base : 0;
            U32 i = 0;
            U64 unit_len = 0;
            for (; i < n[1]; i++) {
                unit_len = leaf_piece(store, cur, i).units;
                if (i + 1 == n[1] || local_off < seen + unit_len) break;
                seen += unit_len;
            }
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
        for (; child < n[1]; child++) {
            U64 sum = internal_child_units(store, cur, child);
            if (child + 1 == n[1] || local_off < seen + sum) break;
            seen += sum;
        }
        path->frames[path->depth].child = child;
        cur = NodeId{internal_child_id(store, cur, child)};
        base += seen;
        path->depth++;
    }
}

static NodeId repair_node(Store* store, NodeId id);

static NodeId split_overflow(Store* store, NodeId id) {
    U8* n = sum_node_bytes(store, id);
    U32 count = n[1];
    U8 leaf = n[0] == 1;
    U32 cap = leaf ? sum_leaf_cap() : sum_fan_cap();
    if (count <= cap) return id;
    U32 mid = count / 2;
    if (leaf) {
        SumPiece pieces[256];
        U32 got = leaf_read(store, id, pieces, 256);
        NodeId left = make_leaf(store, pieces, mid);
        NodeId right = make_leaf(store, pieces + mid, got - mid);
        NodeId kids[2] = {left, right};
        return make_internal(store, kids, 2);
    }
    NodeId kids[512];
    for (U32 i = 0; i < count; i++) kids[i] = NodeId{internal_child_id(store, id, i)};
    NodeId left = make_internal(store, kids, mid);
    NodeId right = make_internal(store, kids + mid, count - mid);
    NodeId roots[2] = {left, right};
    return make_internal(store, roots, 2);
}

static NodeId merge_underflow_children(Store* store, NodeId id) {
    id = sum_writable(store, id);
    U8* n = sum_node_bytes(store, id);
    if (n[0] != 2) return repair_node(store, id);
    U32 fan_min = sum_fan_min();
    U32 leaf_min = sum_leaf_min();
    U32 fan_cap = sum_fan_cap();
    U32 leaf_cap = sum_leaf_cap();
    for (U32 i = 0; i < n[1]; i++) {
        NodeId child = NodeId{internal_child_id(store, id, i)};
        child = repair_node(store, child);
        internal_set_child(store, id, i, child);
        U8* c = sum_node_bytes(store, child);
        U8 leaf = c[0] == 1;
        U32 min = leaf ? leaf_min : fan_min;
        U32 cap = leaf ? leaf_cap : fan_cap;
        if (c[1] >= min) continue;
        if (i + 1 < n[1]) {
            NodeId right = sum_writable(store, NodeId{internal_child_id(store, id, i + 1)});
            internal_set_child(store, id, i + 1, right);
            U8* r = sum_node_bytes(store, right);
            if (r[1] > min) {
                if (leaf) {
                    SumPiece a[256];
                    SumPiece b[256];
                    U32 na = leaf_read(store, child, a, 256);
                    U32 nb = leaf_read(store, right, b, 256);
                    a[na++] = b[0];
                    for (U32 k = 1; k < nb; k++) b[k - 1] = b[k];
                    leaf_write(store, child, a, na);
                    leaf_write(store, right, b, nb - 1);
                } else {
                    NodeId moved{internal_child_id(store, right, 0)};
                    U32 lc = sum_node_bytes(store, child)[1];
                    internal_set_child(store, child, lc, moved);
                    sum_node_bytes(store, child)[1] = (U8)(lc + 1);
                    U32 rc = r[1];
                    for (U32 k = 1; k < rc; k++) internal_set_child(store, right, k - 1, NodeId{internal_child_id(store, right, k)});
                    r[1] = (U8)(rc - 1);
                    refresh_internal(store, child);
                    refresh_internal(store, right);
                }
                continue;
            }
            if ((U32)c[1] + r[1] <= cap) {
                if (leaf) {
                    SumPiece a[256];
                    U32 na = leaf_read(store, child, a, 256);
                    U32 nb = leaf_read(store, right, a + na, 256 - na);
                    leaf_write(store, child, a, na + nb);
                } else {
                    U32 base = c[1];
                    for (U32 k = 0; k < r[1]; k++) internal_set_child(store, child, base + k, NodeId{internal_child_id(store, right, k)});
                    c[1] = (U8)(base + r[1]);
                    refresh_internal(store, child);
                }
                for (U32 k = i + 1; k + 1 < n[1]; k++) internal_set_child(store, id, k, NodeId{internal_child_id(store, id, k + 1)});
                n[1] = (U8)(n[1] - 1);
                refresh_internal(store, id);
                i--;
                continue;
            }
        }
        if (i > 0) {
            NodeId left = sum_writable(store, NodeId{internal_child_id(store, id, i - 1)});
            internal_set_child(store, id, i - 1, left);
            U8* l = sum_node_bytes(store, left);
            if (l[1] > min) {
                if (leaf) {
                    SumPiece a[256];
                    SumPiece b[256];
                    U32 na = leaf_read(store, left, a, 256);
                    U32 nb = leaf_read(store, child, b, 256);
                    for (U32 k = nb; k > 0; k--) b[k] = b[k - 1];
                    b[0] = a[na - 1];
                    leaf_write(store, left, a, na - 1);
                    leaf_write(store, child, b, nb + 1);
                } else {
                    U32 rc = c[1];
                    for (U32 k = rc; k > 0; k--) internal_set_child(store, child, k, NodeId{internal_child_id(store, child, k - 1)});
                    internal_set_child(store, child, 0, NodeId{internal_child_id(store, left, l[1] - 1)});
                    c[1] = (U8)(rc + 1);
                    l[1] = (U8)(l[1] - 1);
                    refresh_internal(store, left);
                    refresh_internal(store, child);
                }
            } else if ((U32)l[1] + c[1] <= cap) {
                if (leaf) {
                    SumPiece a[256];
                    U32 na = leaf_read(store, left, a, 256);
                    U32 nb = leaf_read(store, child, a + na, 256 - na);
                    leaf_write(store, left, a, na + nb);
                } else {
                    U32 base = l[1];
                    for (U32 k = 0; k < c[1]; k++) internal_set_child(store, left, base + k, NodeId{internal_child_id(store, child, k)});
                    l[1] = (U8)(base + c[1]);
                    refresh_internal(store, left);
                }
                for (U32 k = i; k + 1 < n[1]; k++) internal_set_child(store, id, k, NodeId{internal_child_id(store, id, k + 1)});
                n[1] = (U8)(n[1] - 1);
                refresh_internal(store, id);
                i--;
            }
        }
    }
    refresh_internal(store, id);
    return collapse_root(store, id);
}

static NodeId repair_node(Store* store, NodeId id) {
    id = sum_writable(store, id);
    U8* n = sum_node_bytes(store, id);
    if (n[0] == 1) {
        if (n[1] > sum_leaf_cap()) return split_overflow(store, id);
        return id;
    }
    id = merge_underflow_children(store, id);
    n = sum_node_bytes(store, id);
    if (n[0] == 2 && n[1] > sum_fan_cap()) return split_overflow(store, id);
    return collapse_root(store, id);
}

static NodeId concat_same_height(Store* store, NodeId left, NodeId right) {
    left = repair_node(store, left);
    right = repair_node(store, right);
    U8* l = sum_node_bytes(store, left);
    U8* r = sum_node_bytes(store, right);
    if (l[0] == 1 && r[0] == 1) {
        SumPiece pieces[256];
        U32 n = leaf_read(store, left, pieces, 256);
        n += leaf_read(store, right, pieces + n, 256 - n);
        if (n <= sum_leaf_cap()) return make_leaf(store, pieces, n);
        return build_tree_from_pieces(store, pieces, n);
    }
    if (l[0] == 2 && r[0] == 2) {
        NodeId kids[512];
        U32 n = 0;
        for (U32 i = 0; i < l[1]; i++) kids[n++] = NodeId{internal_child_id(store, left, i)};
        for (U32 i = 0; i < r[1]; i++) kids[n++] = NodeId{internal_child_id(store, right, i)};
        if (n <= sum_fan_cap()) return make_internal(store, kids, n);
        U32 mid = n / 2;
        NodeId a = make_internal(store, kids, mid);
        NodeId b = make_internal(store, kids + mid, n - mid);
        NodeId roots[2] = {a, b};
        return make_internal(store, roots, 2);
    }
    NodeId kids[2] = {left, right};
    return make_internal(store, kids, 2);
}

static NodeId concat_trees(Store* store, NodeId left, NodeId right) {
    if (piece_count_of(store, left) == 0 && piece_units_of(store, left) == 0) return right;
    if (piece_count_of(store, right) == 0 && piece_units_of(store, right) == 0) return left;
    U32 hl = node_height(store, left);
    U32 hr = node_height(store, right);
    if (hl == hr) return repair_node(store, concat_same_height(store, left, right));
    if (hl > hr) {
        left = sum_writable(store, left);
        U8* n = sum_node_bytes(store, left);
        NodeId last = NodeId{internal_child_id(store, left, n[1] - 1)};
        NodeId joined = concat_trees(store, last, right);
        U32 last_h = node_height(store, last);
        U32 join_h = node_height(store, joined);
        if (join_h == last_h) {
            internal_set_child(store, left, n[1] - 1, joined);
            refresh_internal(store, left);
            return repair_node(store, left);
        }
        U8* j = sum_node_bytes(store, joined);
        NodeId kids[512];
        U32 nk = 0;
        for (U32 i = 0; i + 1 < n[1]; i++) kids[nk++] = NodeId{internal_child_id(store, left, i)};
        if (j[0] == 2) {
            for (U32 i = 0; i < j[1]; i++) kids[nk++] = NodeId{internal_child_id(store, joined, i)};
        } else {
            kids[nk++] = joined;
        }
        if (nk <= sum_fan_cap()) {
            n[1] = (U8)nk;
            for (U32 i = 0; i < nk; i++) internal_set_child(store, left, i, kids[i]);
            refresh_internal(store, left);
            return repair_node(store, left);
        }
        U32 mid = nk / 2;
        NodeId a = make_internal(store, kids, mid);
        NodeId b = make_internal(store, kids + mid, nk - mid);
        NodeId roots[2] = {a, b};
        return make_internal(store, roots, 2);
    }
    right = sum_writable(store, right);
    U8* n = sum_node_bytes(store, right);
    NodeId first = NodeId{internal_child_id(store, right, 0)};
    NodeId joined = concat_trees(store, left, first);
    U32 first_h = node_height(store, first);
    U32 join_h = node_height(store, joined);
    if (join_h == first_h) {
        internal_set_child(store, right, 0, joined);
        refresh_internal(store, right);
        return repair_node(store, right);
    }
    U8* j = sum_node_bytes(store, joined);
    NodeId kids[512];
    U32 nk = 0;
    if (j[0] == 2) {
        for (U32 i = 0; i < j[1]; i++) kids[nk++] = NodeId{internal_child_id(store, joined, i)};
    } else {
        kids[nk++] = joined;
    }
    for (U32 i = 1; i < n[1]; i++) kids[nk++] = NodeId{internal_child_id(store, right, i)};
    if (nk <= sum_fan_cap()) {
        n[1] = (U8)nk;
        for (U32 i = 0; i < nk; i++) internal_set_child(store, right, i, kids[i]);
        refresh_internal(store, right);
        return repair_node(store, right);
    }
    U32 mid = nk / 2;
    NodeId a = make_internal(store, kids, mid);
    NodeId b = make_internal(store, kids + mid, nk - mid);
    NodeId roots[2] = {a, b};
    return make_internal(store, roots, 2);
}

static NodeId split_leaf_units(Store* store, TextDocId doc, NodeId leaf, U64 local, NodeId* right_out) {
    SumPiece pieces[256];
    U32 count = leaf_read(store, leaf, pieces, 256);
    SumPiece left_p[256];
    SumPiece right_p[256];
    U32 ln = 0;
    U32 rn = 0;
    U64 seen = 0;
    for (U32 i = 0; i < count; i++) {
        SumPiece p = pieces[i];
        U64 piece_end = seen + p.units;
        if (piece_end <= local) {
            if (p.units) left_p[ln++] = p;
        } else if (seen >= local) {
            if (p.units) right_p[rn++] = p;
        } else {
            SumPiece pref = piece_prefix_units(store, doc, store->write_version, p, local - seen);
            SumPiece suf = piece_suffix_units(store, doc, store->write_version, p, local - seen);
            if (pref.units) left_p[ln++] = pref;
            if (suf.units) right_p[rn++] = suf;
        }
        seen = piece_end;
    }
    NodeId left = build_tree_from_pieces(store, left_p, ln);
    *right_out = build_tree_from_pieces(store, right_p, rn);
    return left;
}

static NodeId split_units(Store* store, TextDocId doc, NodeId root, U64 offset, NodeId* right_out) {
    U64 units = piece_units_of(store, root);
    if (offset == 0) {
        SumPiece empty{};
        *right_out = root;
        return make_leaf(store, &empty, 0);
    }
    if (offset >= units) {
        SumPiece empty{};
        *right_out = make_leaf(store, &empty, 0);
        return root;
    }
    U8* n = sum_node_bytes(store, root);
    if (n[0] == 1) return split_leaf_units(store, doc, root, offset, right_out);
    U64 seen = 0;
    U32 child = 0;
    for (; child < n[1]; child++) {
        U64 sum = internal_child_units(store, root, child);
        if (offset < seen + sum) break;
        seen += sum;
    }
    NodeId mid_right{};
    NodeId mid_left = split_units(store, doc, NodeId{internal_child_id(store, root, child)}, offset - seen, &mid_right);
    NodeId left_kids[256];
    NodeId right_kids[256];
    U32 ln = 0;
    U32 rn = 0;
    for (U32 i = 0; i < child; i++) left_kids[ln++] = NodeId{internal_child_id(store, root, i)};
    if (piece_count_of(store, mid_left) || piece_units_of(store, mid_left)) left_kids[ln++] = mid_left;
    if (piece_count_of(store, mid_right) || piece_units_of(store, mid_right)) right_kids[rn++] = mid_right;
    for (U32 i = child + 1; i < n[1]; i++) right_kids[rn++] = NodeId{internal_child_id(store, root, i)};
    NodeId left = build_tree_from_pieces(store, nullptr, 0);
    NodeId right = build_tree_from_pieces(store, nullptr, 0);
    for (U32 i = 0; i < ln; i++) left = concat_trees(store, left, left_kids[i]);
    for (U32 i = 0; i < rn; i++) right = concat_trees(store, right, right_kids[i]);
    *right_out = repair_node(store, right);
    return repair_node(store, left);
}

static U32 make_insert_pieces(Store* store, TextDocId doc, Version version, const U8* text, U64 bytes, SumPiece* out, U32 cap) {
    if (bytes == 0 || cap == 0) return 0;
    if (bytes <= kSumEmbedMax) {
        out[0] = make_embed_piece(text, (U32)bytes);
        return 1;
    }
    U8 only_eol = 1;
    for (U64 i = 0; i < bytes; i++) {
        if (text[i] != '\n' && text[i] != '\r') only_eol = 0;
    }
    if (only_eol && bytes <= kSumEmbedMax) {
        out[0] = make_embed_piece(text, (U32)bytes);
        return 1;
    }
    U32 buf = buf_alloc(store, doc, text, bytes, version);
    out[0] = make_buf_piece(store, buf, 0, (U32)bytes);
    return 1;
}

NodeId piece_replace_units(Store* store, TextDocId doc, NodeId root, U64 start, U64 end, const SumPiece* added, U32 added_count) {
    NodeId right{};
    NodeId left = split_units(store, doc, root, start, &right);
    NodeId mid{};
    NodeId tail{};
    U64 drop = end > start ? end - start : 0;
    NodeId unused = split_units(store, doc, right, drop, &tail);
    (void)unused;
    NodeId insert = build_tree_from_pieces(store, added, added_count);
    NodeId joined = concat_trees(store, left, insert);
    joined = concat_trees(store, joined, tail);
    SumPiece* pieces = nullptr;
    U32 count = piece_count_of(store, joined);
    if (count > 0) {
        pieces = (SumPiece*)arena_alloc(temp_arena(store), sizeof(SumPiece) * count, 8);
        for (U32 i = 0; i < count; i++) piece_at_index(store, joined, i, &pieces[i]);
        SumPiece* merged = (SumPiece*)arena_alloc(temp_arena(store), sizeof(SumPiece) * count, 8);
        U32 merged_count = merge_embed_pieces(store, doc, store->write_version, pieces, count, merged);
        if (merged_count != count) joined = build_tree_from_pieces(store, merged, merged_count);
    }
    (void)mid;
    return repair_node(store, joined);
}

static void iter_fill(Store* store, PieceCursor* cursor, PieceView* view) {
    NodeId leaf{cursor->node[cursor->depth - 1]};
    U32 slot = cursor->slot[cursor->depth - 1];
    SumPiece p = leaf_piece(store, leaf, slot);
    view->piece = Piece{};
    view->piece.unit_len = p.units;
    view->piece.inline_size = p.embed_len;
    U64 n = 0;
    view->bytes = leaf_piece_bytes(store, leaf, slot, &n);
    view->len = n;
    if (p.embed_len) {
        memcpy(view->piece.inline_text, p.embed, p.embed_len);
        view->piece.record = RecordId{0xFFFFFFFFu};
    } else {
        view->piece.record = RecordId{p.buf};
        view->piece.start.byte = p.start;
        view->piece.end.byte = p.end;
    }
    view->unit_offset = cursor->unit_offset;
}

bool piece_iter_first(Store* store, NodeId root, PieceCursor* cursor, PieceView* view) {
    if (!cursor || !view || root.v >= store->node_count) return false;
    memset(cursor, 0, sizeof(PieceCursor));
    NodeId cur = root;
    while (cursor->depth < kSumPathMax) {
        U8* n = sum_node_bytes(store, cur);
        cursor->node[cursor->depth] = cur.v;
        cursor->slot[cursor->depth] = 0;
        cursor->depth++;
        if (n[0] == 1) {
            if (n[1] == 0) return false;
            cursor->live = 1;
            iter_fill(store, cursor, view);
            return true;
        }
        if (n[0] != 2 || n[1] == 0) return false;
        cur = NodeId{internal_child_id(store, cur, 0)};
    }
    return false;
}

bool piece_iter_next(Store* store, PieceCursor* cursor, PieceView* view) {
    if (!cursor || !view || !cursor->live || cursor->depth == 0) return false;
    SumPiece curp = leaf_piece(store, NodeId{cursor->node[cursor->depth - 1]}, cursor->slot[cursor->depth - 1]);
    cursor->unit_offset += curp.units;
    cursor->index++;
    U8* leaf = sum_node_bytes(store, NodeId{cursor->node[cursor->depth - 1]});
    U32 slot = cursor->slot[cursor->depth - 1];
    if (slot + 1 < leaf[1]) {
        cursor->slot[cursor->depth - 1] = slot + 1;
        iter_fill(store, cursor, view);
        return true;
    }
    U32 depth = cursor->depth - 1;
    while (depth > 0) {
        depth--;
        NodeId parent{cursor->node[depth]};
        U32 child = cursor->slot[depth] + 1;
        U8* pn = sum_node_bytes(store, parent);
        if (child < pn[1]) {
            cursor->slot[depth] = child;
            cursor->depth = depth + 1;
            NodeId cur{internal_child_id(store, parent, child)};
            while (cursor->depth < kSumPathMax) {
                U8* n = sum_node_bytes(store, cur);
                cursor->node[cursor->depth] = cur.v;
                cursor->slot[cursor->depth] = 0;
                cursor->depth++;
                if (n[0] == 1) {
                    if (n[1] == 0) return false;
                    iter_fill(store, cursor, view);
                    return true;
                }
                if (n[0] != 2 || n[1] == 0) return false;
                cur = NodeId{internal_child_id(store, cur, 0)};
            }
            return false;
        }
    }
    cursor->live = 0;
    return false;
}

bool piece_iter_seek(Store* store, NodeId root, U64 units, PieceCursor* cursor, PieceView* view) {
    if (!cursor || !view || root.v >= store->node_count) return false;
    if (units >= piece_units_of(store, root) && piece_units_of(store, root) > 0) return false;
    SumPath path{};
    U32 leaf_index = 0;
    U64 local = 0;
    U64 leaf_base = 0;
    seek_units(store, root, units, &path, &leaf_index, &local, &leaf_base);
    if (path.depth == 0) return false;
    memset(cursor, 0, sizeof(PieceCursor));
    cursor->depth = path.depth;
    U32 index = leaf_index;
    for (U32 d = 0; d < path.depth; d++) {
        cursor->node[d] = path.frames[d].node.v;
        cursor->slot[d] = d + 1 == path.depth ? leaf_index : path.frames[d].child;
    }
    for (U32 d = 0; d + 1 < path.depth; d++) {
        NodeId node{path.frames[d].node};
        for (U32 c = 0; c < path.frames[d].child; c++) index += piece_count_of(store, NodeId{internal_child_id(store, node, c)});
    }
    U8* leaf = sum_node_bytes(store, path.frames[path.depth - 1].node);
    if (leaf[0] != 1 || leaf[1] == 0 || leaf_index >= leaf[1]) return false;
    U64 base = leaf_base;
    for (U32 i = 0; i < leaf_index; i++) base += leaf_piece(store, path.frames[path.depth - 1].node, i).units;
    cursor->index = index;
    cursor->unit_offset = base;
    cursor->live = 1;
    iter_fill(store, cursor, view);
    (void)local;
    return true;
}

U32 sum_make_insert_pieces(Store* store, TextDocId doc, Version version, const U8* text, U64 bytes, SumPiece* out, U32 cap) {
    return make_insert_pieces(store, doc, version, text, bytes, out, cap);
}

}
