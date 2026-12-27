#pragma once

#include "store/types.hpp"

namespace textdoc {

Position store_position_at(ArcState* state, TextDocId id, I64 offset);

}
