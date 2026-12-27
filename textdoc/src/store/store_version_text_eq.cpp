#include "store/store_version_text_eq.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

bool store_version_text_eq(ArcState* state, TextDocId id, Version version, const U8* text, U64 bytes) {
    Store* store = S(state);
    DocVer* ver = find_ver(find_doc(store, id), version);
    if (!ver || ver->bytes != bytes) return false;
    U8* cur = (U8*)arena_alloc(temp_arena(store), bytes + 1, 1);
    U64 n = copy_units(store, ver, 0, ver->units, cur, bytes + 1);
    return n == bytes && memcmp(cur, text, bytes) == 0;
}

}
