#include "store/store_position_at.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

Position store_position_at(ArcState* state, TextDocId id, I64 offset) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    Position zero{0, 0};
    if (!doc) return zero;
    DocVer* ver = current(doc);
    if (offset < 0) offset = 0;
    if (offset > (I64)ver->units) offset = (I64)ver->units;
    if (ver->form == DocForm::Empty) return zero;
    if (ver->form == DocForm::Page) {
        U64 bytes = 0;
        const U8* text = page_bytes(store, ver, &bytes);
        if (!text) return zero;
        U64 line = 0;
        U64 col = 0;
        U64 seen = 0;
        U64 i = 0;
        while (i < bytes && seen < (U64)offset) {
            if (text[i] == '\r' || text[i] == '\n') {
                U64 eol = (text[i] == '\r' && i + 1 < bytes && text[i + 1] == '\n') ? 2 : 1;
                if (seen + eol > (U64)offset) break;
                seen += eol;
                i += eol;
                line++;
                col = 0;
            } else {
                U32 w = utf8_unit_width(text, i, bytes);
                if (seen + w > (U64)offset) {
                    col += (U64)offset - seen;
                    break;
                }
                seen += w;
                col += w;
                i += utf8_is_wtf8_surrogate(text, i, bytes) ? 3 : utf8_seq_len(text[i]);
            }
        }
        return Position{(I64)line, (I64)col};
    }
    U64 line_start = 0;
    U64 line = line_of_offset(store, ver->line_root, (U64)offset, &line_start);
    LineLeaf leaf{};
    U64 start = 0;
    line_leaf_at(store, ver->line_root, line, &leaf, &start);
    U64 adj = (U64)offset;
    while (adj > start && adj > start + leaf.content) adj--;
    return Position{(I64)line, (I64)(adj - start)};
}

}
