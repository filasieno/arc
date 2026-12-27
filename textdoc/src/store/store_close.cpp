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
    Doc* doc = find_doc(S(state), id);
    if (!doc) return false;
    doc->open = 0;
    return true;
}

}
