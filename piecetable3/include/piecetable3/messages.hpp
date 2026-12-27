#pragma once

#include "piecetable3/document.hpp"

namespace piecetable3 {

struct TextDocumentItem {
    TextDocId id;
    U32 version;
    const U8* text;
    U64 bytes;
};

struct DidOpenTextDocumentParams {
    TextDocumentItem text_document;
};

struct TextDocumentContentChangeEvent {
    U8 has_range;
    TextRange range;
    const U8* text;
    U64 bytes;
};

struct DidChangeTextDocumentParams {
    TextDocId id;
    U32 version;
    TextDocumentContentChangeEvent* changes;
    U32 change_count;
};

struct DidCloseTextDocumentParams {
    TextDocId id;
};

struct DidSaveTextDocumentParams {
    TextDocId id;
    U8 has_text;
    const U8* text;
    U64 bytes;
};

struct WillSaveTextDocumentParams {
    TextDocId id;
    U32 reason;
};

bool did_open(ArcState* state, DidOpenTextDocumentParams params);
bool did_change(ArcState* state, DidChangeTextDocumentParams params);
bool did_close(ArcState* state, DidCloseTextDocumentParams params);
bool did_save(ArcState* state, DidSaveTextDocumentParams params);
bool will_save(ArcState* state, WillSaveTextDocumentParams params);
bool will_save_wait_until(ArcState* state, WillSaveTextDocumentParams params);

}
