#pragma once

#include "textdoc/store.hpp"

namespace textdoc {

bool store_piece_seek(ArcState* state, TextDocId id, Version version, U64 units, PieceCursor* cursor, PieceView* view);

}
