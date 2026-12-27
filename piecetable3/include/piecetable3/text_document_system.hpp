#pragma once

#include "piecetable3/state.hpp"
#include "piecetable3/types.hpp"

namespace piecetable3 {

struct TextDocumentSystem;

bool text_system_init(ArcState* state);
void text_system_fini(ArcState* state);

}
