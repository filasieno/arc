#include "store/store_bytes.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

U64 store_bytes(ArcState* state, TextDocId id) {
    DocVer* ver = current(find_doc(S(state), id));
    return ver ? ver->bytes : 0;
}

}
