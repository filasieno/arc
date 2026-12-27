#pragma once

#include "textdoc/store.hpp"

namespace textdoc {

bool store_line_next(ArcState* state, TextDocId id, Version version, LineCursor* cursor, LineView* view);

}
