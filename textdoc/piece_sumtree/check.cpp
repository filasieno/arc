#include "piece_sumtree/sum_internal.hpp"
#include "textdoc/invariants.hpp"

#include <string.h>

namespace textdoc {

static bool tree_fail(char* err, U64 err_cap, const char* msg) {
    if (err && err_cap) {
        U64 n = strlen(msg);
        if (n >= err_cap) n = err_cap - 1;
        memcpy(err, msg, n);
        err[n] = 0;
    }
    return false;
}

static bool check_node(Store* store, NodeId id, U8 is_root, U32 depth, U32* leaf_depth, U32* pieces, U8* prev_inline, char* err, U64 err_cap) {
    if (id.v >= store->node_count) return tree_fail(err, err_cap, "piece node id is outside the pool");
    U8* n = sum_node_bytes(store, id);
    if (n[0] == 1) {
        if (*leaf_depth == 0xFFFFFFFFu) *leaf_depth = depth;
        if (*leaf_depth != depth) return tree_fail(err, err_cap, "piece leaves are not on one level");
        if (!is_root && (n[1] < sum_leaf_min() || n[1] > sum_leaf_cap())) return tree_fail(err, err_cap, "piece leaf occupancy is outside the balanced range");
        if (is_root && n[1] > sum_leaf_cap()) return tree_fail(err, err_cap, "piece root leaf exceeds capacity");
        U64 sum = 0;
        U64 bytes = 0;
        LineMark mark{};
        for (U32 i = 0; i < n[1]; i++) {
            SumPiece p = leaf_piece(store, id, i);
            if (p.units == 0 && n[1] > 1) return tree_fail(err, err_cap, "piece tree contains a zero-length piece");
            if (p.embed_len) {
                if (*prev_inline) return tree_fail(err, err_cap, "adjacent embedded pieces were not merged");
                *prev_inline = 1;
            } else {
                if (p.buf >= store->buf_count) return tree_fail(err, err_cap, "piece record is outside the record table");
                *prev_inline = 0;
            }
            sum += p.units;
            U64 pb = 0;
            sum_piece_text(store, p, &pb);
            bytes += pb;
            mark = mark_combine(mark, piece_mark(store, p));
            (*pieces)++;
        }
        if (sum != get_u64(n + 8)) return tree_fail(err, err_cap, "piece leaf unit sum disagrees with its pieces");
        if (bytes != get_u64(n + 16)) return tree_fail(err, err_cap, "piece leaf byte sum disagrees with its pieces");
        LineMark stored = node_mark(n);
        if (stored.breaks != mark.breaks || stored.starts_lf != mark.starts_lf || stored.ends_cr != mark.ends_cr || stored.present != mark.present) {
            return tree_fail(err, err_cap, "piece leaf line mark disagrees with its pieces");
        }
        return true;
    }
    if (n[0] != 2) return tree_fail(err, err_cap, "piece tree node has the wrong kind");
    if (!is_root && (n[1] < sum_fan_min() || n[1] > sum_fan_cap())) return tree_fail(err, err_cap, "piece internal occupancy is outside the balanced range");
    if (is_root && (n[1] < 2 || n[1] > sum_fan_cap())) return tree_fail(err, err_cap, "piece root internal occupancy is invalid");
    LineMark mark{};
    U64 sum = 0;
    U64 bytes = 0;
    for (U32 i = 0; i < n[1]; i++) {
        NodeId child{internal_child_id(store, id, i)};
        if (!check_node(store, child, 0, depth + 1, leaf_depth, pieces, prev_inline, err, err_cap)) return false;
        sum += get_u64(sum_node_bytes(store, child) + 8);
        bytes += get_u64(sum_node_bytes(store, child) + 16);
        mark = mark_combine(mark, node_mark(sum_node_bytes(store, child)));
    }
    if (sum != get_u64(n + 8)) return tree_fail(err, err_cap, "piece internal unit sum disagrees with its children");
    if (bytes != get_u64(n + 16)) return tree_fail(err, err_cap, "piece internal byte sum disagrees with its children");
    LineMark stored = node_mark(n);
    if (stored.breaks != mark.breaks || stored.starts_lf != mark.starts_lf || stored.ends_cr != mark.ends_cr) {
        return tree_fail(err, err_cap, "piece internal line mark disagrees with its children");
    }
    return true;
}

bool store_check_tree_invariants(ArcState* state, TextDocId id, char* err, U64 err_cap) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc) return tree_fail(err, err_cap, "missing document");
    for (Root* r = doc_head(doc); r; r = r->next == &doc->sentinel ? nullptr : r->next) {
        DocVer* ver = &r->ver;
        if (!ver->live) continue;
        if (ver->form == DocForm::Empty) {
            if (ver->bytes != 0 || ver->units != 0 || ver->line_count != 1) return tree_fail(err, err_cap, "empty version has tree state");
            continue;
        }
        if (ver->form == DocForm::Page) {
            if (ver->bytes == 0 || ver->bytes > 4096) return tree_fail(err, err_cap, "page version size is outside the page range");
            if (ver->page_cap != page_cap_for(ver->bytes)) return tree_fail(err, err_cap, "page capacity is not the adaptive tier for its bytes");
            continue;
        }
        if (ver->form != DocForm::Tree) return tree_fail(err, err_cap, "live version is neither empty nor a tree");
        U32 leaf_depth = 0xFFFFFFFFu;
        U32 pieces = 0;
        U8 prev_inline = 0;
        if (!check_node(store, ver->piece_root, 1, 0, &leaf_depth, &pieces, &prev_inline, err, err_cap)) return false;
        if (piece_units_of(store, ver->piece_root) != ver->units) return tree_fail(err, err_cap, "piece tree units disagree with the version");
        if (piece_bytes_of(store, ver->piece_root) != ver->bytes) return tree_fail(err, err_cap, "stored piece bytes disagree with the version");
        if (piece_line_count_of(store, ver->piece_root) != ver->line_count) return tree_fail(err, err_cap, "piece tree line count disagrees with the version");
        if (ver->line_root.v != ver->piece_root.v) return tree_fail(err, err_cap, "line root is not the dual-augmented piece root");
        if (pieces == 0) return tree_fail(err, err_cap, "piece tree has no pieces");
    }
    return true;
}

}
