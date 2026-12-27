#include "store/store_piece_root.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

TextRootId store_piece_root(ArcState* state, TextDocId id, Version version) {
    DocVer* ver = find_ver(find_doc(S(state), id), version);
    if (!ver || ver->form != DocForm::Tree) return TextRootId{0xFFFFFFFFu};
    return TextRootId{ver->piece_root.v};
}

}
