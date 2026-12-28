#pragma once

#include "text_rec_store.hpp"

namespace piecetable3 {

bool text_document_system_init(TextDocumentSystem* sys);
bool text_system_init_store(ArcState* state, U64 size, U64 extent);
bool text_document_system_boot(TextDocumentSystem* sys);
void text_document_system_shutdown(TextDocumentSystem* sys);
bool text_system_check_invariants(ArcState* state, char* err, U32 err_cap);
void text_system_debug_check(ArcState* state, const char* when);

}
