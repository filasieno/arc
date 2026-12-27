#include "store/store_close.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

bool store_close(ArcState* state, TextDocId id) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc) return false;
    clear_roots(store, doc);
    doc->open = 0;
    return true;
}

}
