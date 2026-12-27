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
    (void)state;
    (void)id;
    (void)version;
    return PageId{0xFFFFFFFFu};
}

}
