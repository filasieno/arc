#include "piecetable3/messages.hpp"

namespace piecetable3 {

bool did_open(ArcState* state, DidOpenTextDocumentParams params) {
    TextDocId id = text_doc_open(state, params.text_document.text, params.text_document.bytes, params.text_document.version);
    return !text_doc_is_none(id);
}

bool did_change(ArcState* state, DidChangeTextDocumentParams params) {
    if (params.changes == nullptr) return false;
    for (U32 i = 0; i < params.change_count; i++) {
        TextDocumentContentChangeEvent change = params.changes[i];
        if (change.has_range) {
            if (!text_doc_change_range(state, params.id, change.range, change.text, change.bytes, params.version)) return false;
        } else if (!text_doc_change_full(state, params.id, change.text, change.bytes, params.version)) {
            return false;
        }
    }
    return true;
}

bool did_close(ArcState* state, DidCloseTextDocumentParams params) {
    return text_doc_close(state, params.id);
}

bool did_save(ArcState* state, DidSaveTextDocumentParams params) {
    (void)params.has_text;
    (void)params.text;
    (void)params.bytes;
    return text_doc_has(state, params.id);
}

bool will_save(ArcState* state, WillSaveTextDocumentParams params) {
    (void)params.reason;
    return text_doc_has(state, params.id);
}

bool will_save_wait_until(ArcState* state, WillSaveTextDocumentParams params) {
    (void)params.reason;
    return text_doc_has(state, params.id);
}

}
