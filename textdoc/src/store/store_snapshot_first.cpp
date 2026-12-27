#include "store/store_snapshot_first.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

bool store_snapshot_first(ArcState* state, TextDocId id, Version version, Chunk* chunk, PieceId* cursor) {
    Doc* doc = find_doc(S(state), id);
    DocVer* ver = find_ver(doc, version);
    if (!ver) return false;
    cursor->v = 0;
    return store_snapshot_next(state, id, version, chunk, cursor);
}

}
