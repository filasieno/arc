#pragma once
#include "pe/print.hpp"

namespace pe {

struct PrinterLayout {
    Char* buf;
    U32 len;
    U32 cap;
    Arena* arena;
    PieceTable text;
    PieceRoot root;
    PieceRoot saved_root;
    U8 text_ready;
};

inline PrinterLayout* prstore(Printer* printer) noexcept { return reinterpret_cast<PrinterLayout*>(printer); }
inline const PrinterLayout* prstore(const Printer* printer) noexcept { return reinterpret_cast<const PrinterLayout*>(printer); }

} // namespace pe
