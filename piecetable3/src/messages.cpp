#include "piecetable3/messages.hpp"

namespace piecetable3 {

I32 text_system_sync_kind(ArcState* state) {
    if (state == nullptr) return TextDocumentSyncNone;
    return TextDocumentSyncIncremental;
}

TextDocId text_system_did_open(ArcState* state, DidOpenTextDocumentParams params) {
    return text_system_open(state, params.text_document.text, params.text_document.bytes, params.text_document.version);
}

bool text_system_did_change(ArcState* state, DidChangeTextDocumentParams params) {
    TextDocId id = params.text_document.id;
    if (state == nullptr || !text_system_has(state, id)) return false;
    if (params.change_count == 0) return true;
    if (params.changes == nullptr) return false;
    for (U32 i = 0; i < params.change_count; i++) {
        TextDocumentContentChangeEvent change = params.changes[i];
        U32 version = params.text_document.version;
        if (change.has_range) {
            if (!text_system_change_range(state, id, change.range, change.text, change.bytes, version)) return false;
        } else {
            if (!text_system_change_full(state, id, change.text, change.bytes, version)) return false;
        }
    }
    return true;
}

bool text_system_did_close(ArcState* state, DidCloseTextDocumentParams params) {
    return text_system_close(state, params.text_document.id);
}

bool text_system_did_save(ArcState* state, DidSaveTextDocumentParams params) {
    (void)params.has_text;
    (void)params.text;
    (void)params.bytes;
    return text_system_has(state, params.text_document.id);
}

bool text_system_will_save(ArcState* state, WillSaveTextDocumentParams params) {
    (void)params.reason;
    return text_system_has(state, params.text_document.id);
}

U32 text_system_will_save_wait_until(ArcState* state, WillSaveTextDocumentParams params, TextEdit* edits, U32 cap) {
    (void)edits;
    (void)cap;
    (void)params.reason;
    if (!text_system_has(state, params.text_document.id)) return 0;
    return 0;
}

}
