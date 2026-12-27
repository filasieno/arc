#pragma once

#include "textdoc/types.hpp"

namespace textdoc {

struct ArcState;

bool did_open(ArcState* state, DidOpenTextDocumentParams params);
bool did_change(ArcState* state, DidChangeTextDocumentParams params);
bool did_close(ArcState* state, DidCloseTextDocumentParams params);
bool did_save(ArcState* state, DidSaveTextDocumentParams params);

}
