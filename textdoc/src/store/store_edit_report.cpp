#include "store/store_edit_report.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

EditReport store_edit_report(ArcState* state, U32 index) {
    Store* store = S(state);
    if (index >= store->report_count) return EditReport{};
    return store->reports[index];
}

}
