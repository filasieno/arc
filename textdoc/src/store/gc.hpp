#pragma once

#include "store/types.hpp"

namespace textdoc {

void store_gc_begin(ArcState* state);
U32 store_gc_step(ArcState* state, U32 budget);
bool store_gc_pending(ArcState* state);
void store_collect(ArcState* state, TextDocId id, Version version);
bool store_current_nodes_mutable(ArcState* state, TextDocId id);
void store_collect_all(ArcState* state, TextDocId id);

}
