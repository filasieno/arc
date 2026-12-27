#include "textdoc/messages.hpp"
#include "textdoc/store.hpp"

namespace textdoc {

bool did_open(ArcState* state, DidOpenTextDocumentParams params) {
    TextDocumentItem item = params.text_document;
    return store_open(state, item.id, item.version, item.encoding, item.text, item.bytes, item.bytes);
}

bool did_change(ArcState* state, DidChangeTextDocumentParams params) {
    for (U32 i = 0; i < params.change_count; i++) {
        TextDocumentContentChangeEvent change = params.changes[i];
        if (change.has_range) {
            if (!store_change_range(state, params.text_document.id, params.text_document.version, change.range, change.text, change.bytes)) return false;
        } else {
            if (!store_change_full(state, params.text_document.id, params.text_document.version, change.text, change.bytes)) return false;
        }
    }
    return true;
}

bool did_close(ArcState* state, DidCloseTextDocumentParams params) {
    return store_close(state, params.text_document.id);
}

bool did_save(ArcState* state, DidSaveTextDocumentParams params) {
    (void)params.text;
    (void)params.bytes;
    (void)params.has_text;
    return store_save(state, params.text_document.id);
}

}
