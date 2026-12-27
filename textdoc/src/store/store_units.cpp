#include "store/store_units.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

U64 store_units(ArcState* state, TextDocId id) {
    DocVer* ver = current(find_doc(S(state), id));
    return ver ? ver->units : 0;
}

}
