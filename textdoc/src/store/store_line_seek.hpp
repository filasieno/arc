#pragma once

#include "textdoc/store.hpp"

namespace textdoc {

bool store_line_seek(ArcState* state, TextDocId id, Version version, U64 line, LineCursor* cursor, LineView* view);

}
