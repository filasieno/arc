#include "store/store_line_range.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

Range store_line_range(ArcState* state, TextDocId id, I64 line) {
    Range empty{{0, 0}, {0, 0}};
    Store* store = S(state);
    DocVer* ver = current(find_doc(store, id));
    if (!ver) return empty;
    if (line < 0) return empty;
    if (ver->form == DocForm::Empty) return Range{{0, 0}, {0, 0}};
    if ((U64)line >= ver->line_count) line = (I64)ver->line_count - 1;
    LineLeaf leaf{};
    U64 start = 0;
    line_leaf_at(store, ver->line_root, (U64)line, &leaf, &start);
    return Range{{line, 0}, {line, (I64)leaf.content}};
}

}
