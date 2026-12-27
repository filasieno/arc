#include "store/store_record_doc.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

TextDocId store_record_doc(ArcState* state, RecordId record) {
    Store* store = S(state);
    if (record.v >= store->record_count) return TextDocId{0xFFFFFFFFu};
    return store->records[record.v].doc;
}

}
