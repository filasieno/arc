#include "store/store_piece_first.hpp"
#include "textdoc/store.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"

#include <string.h>

namespace textdoc {

bool store_piece_first(ArcState* state, TextDocId id, Version version, PieceCursor* cursor, PieceView* view) {
    Store* store = S(state);
    DocVer* ver = find_ver(find_doc(store, id), version);
    if (!ver || !cursor || !view) return false;
    memset(cursor, 0, sizeof(PieceCursor));
    memset(view, 0, sizeof(PieceView));
    if (ver->form == DocForm::Empty) return false;
    if (ver->form == DocForm::Page) {
        U64 len = 0;
        const U8* bytes = page_bytes(store, ver, &len);
        if (!bytes) return false;
        view->bytes = bytes;
        view->len = len;
        view->piece.record = store->pages[ver->page.v].record;
        view->piece.end.byte = (U32)len;
        view->piece.unit_len = ver->units;
        cursor->live = 1;
        return true;
    }
    if (ver->form != DocForm::Tree) return false;
    return piece_iter_first(store, ver->piece_root, cursor, view);
}

}
