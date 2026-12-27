#include "store/store_page_id.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

PageId store_page_id(ArcState* state, TextDocId id, Version version) {
    Doc* doc = find_doc(S(state), id);
    DocVer* ver = find_ver(doc, version);
    if (!ver || ver->form != DocForm::Page) return PageId{0xFFFFFFFFu};
    return ver->page;
}

}
