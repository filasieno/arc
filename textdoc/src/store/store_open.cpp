#include "store/store_open.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

bool store_open(ArcState* state, TextDocId id, Version version, Encoding encoding, const U8* text, U64 bytes, U64 declared_size) {
    if (encoding != Encoding::Utf16) {
        encoding_units(encoding, text, bytes);
        return false;
    }
    if (declared_size > kMaxDocBytes || bytes > kMaxDocBytes) return false;
    Store* store = S(state);
    U8* decoded = (U8*)arena_alloc(store->arena, bytes * 3 + 4, 1);
    U64 n = utf8_decode_replace(text, bytes, decoded, bytes * 3 + 4);
    if (n > kMaxDocBytes) return false;
    Doc* doc = find_doc(store, id);
    if (!doc) {
        if (store->doc_count == store->doc_cap) {
            U32 cap = store->doc_cap ? store->doc_cap * 2 : 8;
            Doc* next = (Doc*)arena_alloc(store->arena, sizeof(Doc) * cap, 8);
            if (store->docs) {
                memcpy(next, store->docs, sizeof(Doc) * store->doc_count);
                for (U32 i = 0; i < store->doc_count; i++) {
                    Doc* moved = &next[i];
                    Root* old_sentinel = &store->docs[i].sentinel;
                    if (moved->sentinel.next == old_sentinel) moved->sentinel.next = &moved->sentinel;
                    else if (moved->sentinel.next) moved->sentinel.next->prev = &moved->sentinel;
                    if (moved->sentinel.prev == old_sentinel) moved->sentinel.prev = &moved->sentinel;
                    else if (moved->sentinel.prev) moved->sentinel.prev->next = &moved->sentinel;
                }
            }
            store->docs = next;
            store->doc_cap = cap;
        }
        doc = &store->docs[store->doc_count++];
        memset(doc, 0, sizeof(Doc));
        doc->id = id;
        doc_init_roots(doc);
    }
    doc->encoding = encoding;
    doc->open = 1;
    clear_roots(store, doc);
    store->report_count = 0;
    return publish_from_text(store, doc, version, decoded, n);
}

}
