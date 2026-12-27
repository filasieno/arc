#include "store/store_stats.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

bool store_stats(ArcState* state, TextDocId id, StoreStats* stats) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    DocVer* ver = current(doc);
    if (!ver || !stats) return false;
    memset(stats, 0, sizeof(StoreStats));
    stats->version = ver->version;
    stats->form = ver->form;
    stats->bytes = ver->bytes;
    stats->units = ver->units;
    stats->line_count = ver->line_count;
    stats->piece_root = TextRootId{ver->piece_root.v};
    stats->line_root = TextRootId{ver->line_root.v};
    stats->page_cap = ver->page_cap;
    if (ver->form == DocForm::Tree) {
        stats->piece_count = piece_count_of(store, ver->piece_root);
        stats->piece_units = piece_units_of(store, ver->piece_root);
        stats->line_units = get_u64(node_bytes(store, ver->line_root) + 8);
        stats->line_nodes = line_tree_count(store, ver->line_root);
    } else {
        stats->line_nodes = ver->line_count;
        stats->line_units = ver->units;
        stats->piece_units = ver->units;
    }
    U8* text = (U8*)arena_alloc(temp_arena(store), ver->bytes * 3 + 4, 1);
    U64 n = copy_units(store, ver, 0, ver->units, text, ver->bytes * 3 + 4);
    U64 content = 0;
    U64 max_line = 0;
    U64 i = 0;
    while (i < n) {
        if (text[i] == '\r' || text[i] == '\n') {
            if (content > max_line) max_line = content;
            content = 0;
            if (text[i] == '\r' && i + 1 < n && text[i + 1] == '\n') {
                stats->lf_crlf++;
                i += 2;
            } else if (text[i] == '\r') {
                stats->lf_cr++;
                i += 1;
            } else {
                stats->lf_lf++;
                i += 1;
            }
        } else {
            U32 w = utf8_unit_width(text, i, n);
            U32 len = utf8_is_wtf8_surrogate(text, i, n) ? 3 : utf8_seq_len(text[i]);
            if (i + len > n) len = 1;
            content += w;
            i += len;
        }
    }
    if (content > max_line) max_line = content;
    stats->max_line_units = max_line;
    for (Root* r = doc_head(doc); r; r = r->next == &doc->sentinel ? nullptr : r->next) {
        if (r->ver.live) stats->live_versions++;
    }
    stats->record_count = store->record_count;
    for (U32 r = 0; r < store->record_count; r++) {
        if (store->records[r].refs > 0) stats->live_records++;
        if (store->records[r].refs == 0) stats->collectible_records++;
    }
    stats->segment_count = store->segment_count;
    for (U32 s = 0; s < store->segment_count; s++) {
        if (store->segments[s].live_records == 0) stats->empty_segments++;
    }
    if (store->node_color) {
        for (U32 i = 0; i < store->node_count; i++) {
            if (store->node_color[i] == (U8)GcColor::White) stats->gc_white++;
            else if (store->node_color[i] == (U8)GcColor::Grey) stats->gc_grey++;
            else stats->gc_black++;
            if (store->node_mutable && store->node_mutable[i]) stats->mutable_nodes++;
        }
    }
    return true;
}

}
