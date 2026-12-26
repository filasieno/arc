#pragma once

#include "pe/ir.hpp"
#include "pe/piece.hpp"

namespace pe {

struct ArcState;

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

Status print_program(ArcState* st, const Program* program, Printer* printer) noexcept;
Status print_division(ArcState* st, const Program* program, Printer* printer) noexcept;
Status print_residual(ArcState* st, const Program* program, Printer* printer) noexcept;

} // namespace pe
