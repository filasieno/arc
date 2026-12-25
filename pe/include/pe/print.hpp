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
    U32 root;
    U32 saved_root;
    U8 text_ready;
};

Status print_program(ArcState* st, const Program* program, Printer* printer) noexcept;
Status print_division(ArcState* st, const Program* program, Printer* printer) noexcept;
Status print_residual(ArcState* st, const Program* program, Printer* printer) noexcept;
Status print_program(const Program* program, Printer* printer) noexcept;
Status print_division(const Program* program, Printer* printer) noexcept;
Status print_residual(const Program* program, Printer* printer) noexcept;

} // namespace pe
