#pragma once

#include "store/types.hpp"

namespace textdoc {

bool store_version_text_eq(ArcState* state, TextDocId id, Version version, const U8* text, U64 bytes);

}
