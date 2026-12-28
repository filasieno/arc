#include "piecetable3/messages.hpp"
#include "text_document_system_store.hpp"

namespace piecetable3 {
bool text_system_set_lsp_version(ArcState* state, TextDocId id, U32 version);
}

namespace piecetable3 {

I32 text_system_sync_kind(ArcState* state) {
    text_system_debug_check(state, "before");
    I32 kind = state == nullptr ? TextDocumentSyncNone : TextDocumentSyncIncremental;
    text_system_debug_check(state, "after");
    return kind;
}

TextDocId text_system_did_open(ArcState* state, DidOpenTextDocumentParams params) {
    text_system_debug_check(state, "before");
    TextDocId id = text_system_open(state, params.text_document.text, params.text_document.bytes, params.text_document.version);
    text_system_debug_check(state, "after");
    return id;
}

static bool did_change_doc(ArcState* state, DidChangeTextDocumentParams params) {
    TextDocId id = params.text_document.id;
    if (state == nullptr || !text_system_has(state, id)) return false;
    if (params.change_count == 0) return text_system_set_lsp_version(state, id, params.text_document.version);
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

bool text_system_did_change(ArcState* state, DidChangeTextDocumentParams params) {
    text_system_debug_check(state, "before");
    bool ok = did_change_doc(state, params);
    text_system_debug_check(state, "after");
    return ok;
}

bool text_system_did_close(ArcState* state, DidCloseTextDocumentParams params) {
    text_system_debug_check(state, "before");
    bool ok = text_system_close(state, params.text_document.id);
    text_system_debug_check(state, "after");
    return ok;
}

bool text_system_did_save(ArcState* state, DidSaveTextDocumentParams params) {
    text_system_debug_check(state, "before");
    (void)params.has_text;
    (void)params.text;
    (void)params.bytes;
    bool ok = text_system_has(state, params.text_document.id);
    text_system_debug_check(state, "after");
    return ok;
}

bool text_system_will_save(ArcState* state, WillSaveTextDocumentParams params) {
    text_system_debug_check(state, "before");
    (void)params.reason;
    bool ok = text_system_has(state, params.text_document.id);
    text_system_debug_check(state, "after");
    return ok;
}

U32 text_system_will_save_wait_until(ArcState* state, WillSaveTextDocumentParams params, TextEdit* edits, U32 cap) {
    text_system_debug_check(state, "before");
    (void)edits;
    (void)cap;
    (void)params.reason;
    if (!text_system_has(state, params.text_document.id)) {
        text_system_debug_check(state, "after");
        return 0;
    }
    U32 n = 0;
    text_system_debug_check(state, "after");
    return n;
}

}
