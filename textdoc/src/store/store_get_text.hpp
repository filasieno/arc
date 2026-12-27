#pragma once

#include "store/types.hpp"

namespace textdoc {

U64 store_get_text(ArcState* state, TextDocId id, U8* out, U64 cap);

}
