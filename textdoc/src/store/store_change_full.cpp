#include "store/store_change_full.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

bool store_change_full(ArcState* state, TextDocId id, Version version, const U8* text, U64 bytes) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc) return false;
    if (bytes > kMaxDocBytes) return false;
    U8* decoded = (U8*)arena_alloc(store->arena, bytes * 3 + 4, 1);
    U64 n = utf8_decode_replace(text, bytes, decoded, bytes * 3 + 4);
    DocVer* prev = current(doc);
    add_report(store, EditReport{{{0, 0}, store_position_at(state, id, (I64)prev->units)}, prev->units, utf16_units(decoded, n), 0});
    if (!store->persist && prev->form == DocForm::Tree) release_tree_records(store, prev->piece_root);
    return publish_from_text(store, doc, version, decoded, n);
}

}
