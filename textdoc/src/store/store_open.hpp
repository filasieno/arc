#pragma once

#include "store/types.hpp"

namespace textdoc {

bool store_open(ArcState* state, TextDocId id, Version version, Encoding encoding, const U8* text, U64 bytes, U64 declared_size);

}
