#include "store/store_page_version.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

Version store_page_version(ArcState* state, TextDocId id, Version version) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    DocVer* ver = find_ver(doc, version);
    if (!ver || ver->form != DocForm::Page || ver->page.v >= store->page_count) return Version{0};
    return store->pages[ver->page.v].version;
}

}
