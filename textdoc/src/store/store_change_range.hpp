#pragma once

#include "store/types.hpp"

namespace textdoc {

bool store_change_range(ArcState* state, TextDocId id, Version version, Range range, const U8* text, U64 bytes);

}
