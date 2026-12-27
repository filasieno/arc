#include "store/store_line_seek.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

bool store_line_seek(ArcState* state, TextDocId id, Version version, U64 line, LineCursor* cursor, LineView* view) {
    Store* store = S(state);
    DocVer* ver = find_ver(find_doc(store, id), version);
    if (!ver || !cursor || !view || line >= ver->line_count) return false;
    if (ver->form == DocForm::Empty) return line == 0 && store_line_first(state, id, version, cursor, view);
    if (ver->form == DocForm::Page) {
        memset(cursor, 0, sizeof(LineCursor));
        memset(view, 0, sizeof(LineView));
        U64 bytes = 0;
        const U8* text = page_bytes(store, ver, &bytes);
        if (!text) return false;
        U64 i = 0;
        U32 seen = 0;
        U64 units = 0;
        while (i < bytes && seen < line) {
            if (text[i] == '\r' || text[i] == '\n') {
                if (text[i] == '\r' && i + 1 < bytes && text[i + 1] == '\n') {
                    units += 2;
                    i += 2;
                } else {
                    units += 1;
                    i += 1;
                }
                seen++;
            } else {
                units += utf8_unit_width(text, i, bytes);
                i += utf8_is_wtf8_surrogate(text, i, bytes) ? 3 : utf8_seq_len(text[i]);
            }
        }
        U64 content = 0;
        while (i < bytes && text[i] != '\r' && text[i] != '\n') {
            content += utf8_unit_width(text, i, bytes);
            i += utf8_is_wtf8_surrogate(text, i, bytes) ? 3 : utf8_seq_len(text[i]);
        }
        view->content = content;
        view->unit_offset = units;
        if (i < bytes) {
            view->eol0 = text[i];
            view->eol_len = 1;
            if (text[i] == '\r' && i + 1 < bytes && text[i + 1] == '\n') {
                view->eol_len = 2;
                view->eol1 = '\n';
            }
        }
        cursor->line = (U32)line;
        cursor->unit_offset = units;
        cursor->live = 1;
        return true;
    }
    if (ver->form != DocForm::Tree) return false;
    return line_iter_seek(store, ver->line_root, line, cursor, view);
}

}
