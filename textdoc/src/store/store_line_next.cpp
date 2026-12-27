#include "store/store_line_next.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/line_tree.hpp"

namespace textdoc {

bool store_line_next(ArcState* state, TextDocId id, Version version, LineCursor* cursor, LineView* view) {
    Store* store = S(state);
    DocVer* ver = find_ver(find_doc(store, id), version);
    if (!ver || !cursor || !view || !cursor->live) return false;
    if (ver->form == DocForm::Empty) {
        cursor->live = 0;
        return false;
    }
    if (ver->form == DocForm::Page) {
        U32 next = cursor->line + 1;
        if (next >= ver->line_count) {
            cursor->live = 0;
            return false;
        }
        return store_line_seek(state, id, version, next, cursor, view);
    }
    if (ver->form != DocForm::Tree) return false;
    return line_iter_next(store, cursor, view);
}

}
