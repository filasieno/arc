#include "store/store_snapshot_next.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

bool store_snapshot_next(ArcState* state, TextDocId id, Version version, Chunk* chunk, PieceId* cursor) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    DocVer* ver = find_ver(doc, version);
    if (!ver || ver->form != DocForm::Tree) return false;
    if (cursor->v >= piece_count_of(store, ver->piece_root)) return false;
    Piece p{};
    piece_at_index(store, ver->piece_root, cursor->v, &p);
    U64 len = 0;
    const U8* bytes = piece_bytes_at(store, ver->piece_root, cursor->v, &len);
    chunk->record = p.inline_size ? RecordId{0xFFFFFFFFu} : p.record;
    chunk->bytes = bytes;
    chunk->len = len;
    chunk->start = p.start;
    chunk->end = p.end;
    cursor->v++;
    return true;
}

}
