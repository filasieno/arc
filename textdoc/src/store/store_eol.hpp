#pragma once

#include "store/types.hpp"

namespace textdoc {

U64 store_eol(ArcState* state, TextDocId id, I64 line, U8* out, U64 cap);

}
