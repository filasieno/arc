#include "store/store_get_text_range.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

U64 store_get_text_range(ArcState* state, TextDocId id, Range range, U8* out, U64 cap) {
    Store* store = S(state);
    DocVer* ver = current(find_doc(store, id));
    if (!ver) return 0;
    I64 start_u = clamp_offset_ver(store, ver, range.start);
    I64 end_u = clamp_offset_ver(store, ver, range.end);
    if (start_u > end_u) {
        I64 tmp = start_u;
        start_u = end_u;
        end_u = tmp;
    }
    return copy_units(store, ver, (U64)start_u, (U64)end_u, out, cap);
}

}
