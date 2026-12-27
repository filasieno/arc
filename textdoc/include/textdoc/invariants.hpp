#pragma once

#include "textdoc/store.hpp"

namespace textdoc {

bool store_check_invariants(ArcState* state, TextDocId id, char* err, U64 err_cap);
bool store_check_tree_invariants(ArcState* state, TextDocId id, char* err, U64 err_cap);

}
