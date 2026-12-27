#include "store/store_get_text.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

U64 store_get_text(ArcState* state, TextDocId id, U8* out, U64 cap) {
    Store* store = S(state);
    DocVer* ver = current(find_doc(store, id));
    if (!ver) return 0;
    return copy_units(store, ver, 0, ver->units, out, cap);
}

}
