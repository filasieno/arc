#include "store/store_piece_seek.hpp"
#include "textdoc/store.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"

namespace textdoc {

bool store_piece_seek(ArcState* state, TextDocId id, Version version, U64 units, PieceCursor* cursor, PieceView* view) {
    Store* store = S(state);
    DocVer* ver = find_ver(find_doc(store, id), version);
    if (!ver || !cursor || !view) return false;
    if (units > ver->units) return false;
    if (!store_piece_first(state, id, version, cursor, view)) return false;
    if (ver->form == DocForm::Page) return units <= ver->units;
    return piece_iter_seek(store, ver->piece_root, units, cursor, view);
}

}
