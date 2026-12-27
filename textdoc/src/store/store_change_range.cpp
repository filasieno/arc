#include "store/store_change_range.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

bool store_change_range(ArcState* state, TextDocId id, Version version, Range range, const U8* text, U64 bytes) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc) return false;
#ifdef TEXTDOC_DEBUG_SLOW
    debug_slow_check(state, id, "before");
#endif
    DocVer* ver = current(doc);
    I64 start_u = clamp_offset_ver(store, ver, range.start);
    I64 end_u = clamp_offset_ver(store, ver, range.end);
    if (start_u > end_u) {
        I64 tmp = start_u;
        start_u = end_u;
        end_u = tmp;
    }
    U8* decoded = (U8*)arena_alloc(store->arena, bytes * 3 + 4, 1);
    U64 ins = utf8_decode_replace(text, bytes, decoded, bytes * 3 + 4);
    add_report(store, EditReport{range, (U64)(end_u - start_u), utf16_units(decoded, ins), 0});
    if (start_u == end_u && ins == 0) {
        if (store->persist) {
            DocVer* out = append_root(store, doc);
            *out = *ver;
            out->version = version;
            out->live = 1;
        } else {
            ver->version = version;
        }
        return true;
    }
    if ((U64)start_u == 0 && (U64)end_u == ver->units) {
        if (!store->persist && ver->form == DocForm::Tree) release_tree_records(store, ver->piece_root);
        return publish_from_text(store, doc, version, decoded, ins);
    }
    if (ver->form == DocForm::Empty && ins == 0) return publish_from_text(store, doc, version, decoded, 0);
    if (ver->form == DocForm::Page) {
        U64 old_n = 0;
        U8* old = (U8*)arena_alloc(temp_arena(store), ver->bytes * 3 + 4, 1);
        if (ver->form == DocForm::Page) {
            const U8* page = page_bytes(store, ver, &old_n);
            if (page && old_n) memcpy(old, page, old_n);
        } else {
            old_n = copy_units(store, ver, 0, ver->units, old, ver->bytes * 3 + 4);
        }
        U64 next_cap = old_n * 3 + ins * 3 + 8;
        U8* next = (U8*)arena_alloc(temp_arena(store), next_cap, 1);
        U64 next_n = utf16_replace_wtf8(old, old_n, (U64)start_u, (U64)end_u, decoded, ins, next, next_cap);
        if (store->persist) {
            return publish_from_text(store, doc, version, next, next_n);
        }
        if (ver->form == DocForm::Page) release_page(store, ver->page);
        else if (ver->form == DocForm::Tree) release_tree_records(store, ver->piece_root);
        return publish_from_text(store, doc, version, next, next_n);
    }

    store->write_version = version;
    store->last_version = version;
    store->write_gen++;
    NodeId piece_root = ver->piece_root;
    NodeId line_root = ver->line_root;
    if (ver->form == DocForm::Empty) {
        LineLeaf empty{0, 0, 0, 0, {0, 0, 0, 0, 0}};
        line_root = make_line_leaf(store, &empty, 1);
        Piece empty_piece{};
        piece_root = make_piece_leaf(store, &empty_piece, 0);
    }

    Piece* added = nullptr;
    U32 added_count = 0;
    if (ins > 0) {
        U32 piece_cap = (U32)(ins / 1024 + 4);
        added = (Piece*)arena_alloc(store->arena, sizeof(Piece) * piece_cap, 8);
        added_count = make_records_from_text(store, doc->id, version, decoded, ins, added, piece_cap);
    }
    piece_root = piece_replace_units(store, doc->id, piece_root, (U64)start_u, (U64)end_u, added, added_count);

    LineLeaf* new_lines = (LineLeaf*)arena_alloc(temp_arena(store), sizeof(LineLeaf) * (ins + 4), 8);
    U32 start_line = 0;
    U32 end_line = 0;
    U32 new_lc = splice_lines(store, ver, (U64)start_u, (U64)end_u, decoded, ins, new_lines, &start_line, &end_line);
    line_root = line_replace_span(store, line_root, start_line, end_line, new_lines, new_lc);

    if (store->persist) {
        DocVer* out = append_root(store, doc);
        memset(out, 0, sizeof(DocVer));
        ver = out;
    }
    ver->version = version;
    ver->live = 1;
    ver->piece_root = piece_root;
    ver->line_root = line_root;
    ver->units = piece_units_of(store, piece_root);
    ver->bytes = ver_bytes_of_pieces(store, piece_root);
    ver->line_count = line_tree_count(store, line_root);
    ver->form = ver->bytes == 0 ? DocForm::Empty : DocForm::Tree;
    if (ver->form == DocForm::Empty) ver->line_count = 1;
    if (ver->form == DocForm::Tree && ver->bytes <= 4096) {
        U8* text = (U8*)arena_alloc(temp_arena(store), ver->bytes * 3 + 4, 1);
        U64 n = copy_units(store, ver, 0, ver->units, text, ver->bytes * 3 + 4);
        ver->form = DocForm::Page;
        ver->page_cap = page_cap_for(n);
        ver->page = alloc_page_for_demote(store, doc->id, version, text, n);
        retain_page(store, ver->page);
        ver->piece_root = NodeId{0};
        ver->line_root = NodeId{0};
        return true;
    }
#ifdef TEXTDOC_DEBUG_SLOW
    debug_slow_check(state, id, "after");
#endif
    return true;
}

}
