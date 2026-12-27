#pragma once

#include "textdoc/store.hpp"

namespace textdoc {

bool store_line_first(ArcState* state, TextDocId id, Version version, LineCursor* cursor, LineView* view);

}
