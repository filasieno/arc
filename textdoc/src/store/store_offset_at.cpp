#include "store/store_offset_at.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

I64 store_offset_at(ArcState* state, TextDocId id, Position position) {
    Store* store = S(state);
    DocVer* ver = current(find_doc(store, id));
    if (!ver) return 0;
    return clamp_offset_ver(store, ver, position);
}

}
