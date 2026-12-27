#pragma once

#include "store/types.hpp"

namespace textdoc {

bool store_snapshot_next(ArcState* state, TextDocId id, Version version, Chunk* chunk, PieceId* cursor);

}
