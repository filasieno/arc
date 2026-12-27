#pragma once

#include "store/types.hpp"

namespace textdoc {

bool store_change_full(ArcState* state, TextDocId id, Version version, const U8* text, U64 bytes);

}
