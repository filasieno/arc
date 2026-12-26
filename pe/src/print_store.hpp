#pragma once
#include "pe/print.hpp"
#include "piece_store.hpp"

namespace pe {

struct Printer {
    Char* buf;
    U32 len;
    U32 cap;
    Arena* arena;
    PieceTable text;
    PieceRoot root;
    PieceRoot saved_root;
    U8 text_ready;
};


} // namespace pe
