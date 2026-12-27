#pragma once

#include "textdoc/store.hpp"

namespace textdoc {

bool store_piece_next(ArcState* state, TextDocId id, Version version, PieceCursor* cursor, PieceView* view);

}
