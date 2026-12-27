#pragma once

#include "piecetable3/document.hpp"

namespace piecetable3 {

enum TextDocumentSyncKind : I32 {
    TextDocumentSyncNone = 0,
    TextDocumentSyncFull = 1,
    TextDocumentSyncIncremental = 2,
};

enum TextDocumentSaveReason : U32 {
    TextDocumentSaveManual = 1,
    TextDocumentSaveAfterDelay = 2,
    TextDocumentSaveFocusOut = 3,
};

struct TextDocumentIdentifier {
    TextDocId id;
};

struct VersionedTextDocumentIdentifier {
    TextDocId id;
    U32 version;
};

struct TextDocumentItem {
    TextDocId id;
    U32 version;
    const U8* text;
    U64 bytes;
};

struct TextDocumentContentChangeEvent {
    U8 has_range;
    U8 has_range_length;
    TextRange range;
    I64 range_length;
    const U8* text;
    U64 bytes;
};

struct DidOpenTextDocumentParams {
    TextDocumentItem text_document;
};

struct DidChangeTextDocumentParams {
    VersionedTextDocumentIdentifier text_document;
    TextDocumentContentChangeEvent* changes;
    U32 change_count;
};

struct DidCloseTextDocumentParams {
    TextDocumentIdentifier text_document;
};

struct DidSaveTextDocumentParams {
    TextDocumentIdentifier text_document;
    U8 has_text;
    const U8* text;
    U64 bytes;
};

struct WillSaveTextDocumentParams {
    TextDocumentIdentifier text_document;
    U32 reason;
};

struct TextEdit {
    TextRange range;
    const U8* text;
    U64 bytes;
};

I32 text_system_sync_kind(ArcState* state);
TextDocId text_system_did_open(ArcState* state, DidOpenTextDocumentParams params);
bool text_system_did_change(ArcState* state, DidChangeTextDocumentParams params);
bool text_system_did_close(ArcState* state, DidCloseTextDocumentParams params);
bool text_system_did_save(ArcState* state, DidSaveTextDocumentParams params);
bool text_system_will_save(ArcState* state, WillSaveTextDocumentParams params);
U32 text_system_will_save_wait_until(ArcState* state, WillSaveTextDocumentParams params, TextEdit* edits, U32 cap);

}
