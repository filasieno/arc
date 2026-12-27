#pragma once

#include "textdoc/arena.hpp"
#include "textdoc/types.hpp"

namespace textdoc {

struct Store;
struct ArcState;

ArcState* arc_state_create();
ArcState* arc_state_create_cap(U64 cap);
void arc_state_prefault(ArcState* state);
void arc_state_destroy(ArcState* state);
Arena* arc_state_arena(ArcState* state);
Arena* arc_state_scratch(ArcState* state);
Store* arc_state_store(ArcState* state);
void arc_state_reset_scratch(ArcState* state);

}
