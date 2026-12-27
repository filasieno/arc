#include "store/store_eol.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

U64 store_eol(ArcState* state, TextDocId id, I64 line, U8* out, U64 cap) {
    Store* store = S(state);
    DocVer* ver = current(find_doc(store, id));
    if (!ver || ver->form == DocForm::Empty || line < 0 || (U64)line >= ver->line_count) return 0;
    if (ver->form == DocForm::Page) {
        U64 bytes = 0;
        const U8* text = page_bytes(store, ver, &bytes);
        if (!text) return 0;
        I64 start = store_offset_at(state, id, Position{line, 0});
        U64 i = (U64)utf16_to_byte(text, bytes, (U64)start);
        while (i < bytes && text[i] != '\r' && text[i] != '\n') i += utf8_is_wtf8_surrogate(text, i, bytes) ? 3 : utf8_seq_len(text[i]);
        if (i >= bytes) return 0;
        if (text[i] == '\r' && i + 1 < bytes && text[i + 1] == '\n') {
            if (cap < 2) return 0;
            out[0] = '\r';
            out[1] = '\n';
            return 2;
        }
        if (cap < 1) return 0;
        out[0] = text[i];
        return 1;
    }
    LineLeaf leaf{};
    U64 start = 0;
    line_leaf_at(store, ver->line_root, (U64)line, &leaf, &start);
    if (leaf.eol_len == 0 || cap < leaf.eol_len) return 0;
    out[0] = leaf.eol0;
    if (leaf.eol_len == 2) out[1] = leaf.eol1;
    return leaf.eol_len;
}

}
