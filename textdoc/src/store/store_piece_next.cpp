#include "store/store_piece_next.hpp"
#include "textdoc/store.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"

namespace textdoc {

bool store_piece_next(ArcState* state, TextDocId id, Version version, PieceCursor* cursor, PieceView* view) {
    Store* store = S(state);
    DocVer* ver = find_ver(find_doc(store, id), version);
    if (!ver || !cursor || !view || !cursor->live) return false;
    if (ver->form == DocForm::Page) {
        cursor->live = 0;
        return false;
    }
    if (ver->form != DocForm::Tree) return false;
    return piece_iter_next(store, cursor, view);
}

}
