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

Status print_open(Printer* printer, Arena* arena) noexcept;
const Char* print_buf(const Printer* printer) noexcept;
U32 print_len(const Printer* printer) noexcept;
PieceRoot print_root(const Printer* printer) noexcept;
PieceRoot print_saved_root(const Printer* printer) noexcept;
Status print_flatten(const Printer* printer, PieceRoot root, Char* out, U32 cap, U32* len) noexcept;
Status print_program(ArcState* st, const Program* program, Printer* printer) noexcept;
Status print_division(ArcState* st, const Program* program, Printer* printer) noexcept;
Status print_residual(ArcState* st, const Program* program, Printer* printer) noexcept;

} // namespace pe
