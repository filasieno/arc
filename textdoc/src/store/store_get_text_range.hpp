#pragma once

#include "store/types.hpp"

namespace textdoc {

U64 store_get_text_range(ArcState* state, TextDocId id, Range range, U8* out, U64 cap);

}
