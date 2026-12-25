#pragma once

#include "pe/ir.hpp"

namespace pe {

struct ParseError {
    U32 line;
    U32 col;
    Char message[96];
};

Status parse_program(Program* program, const Char* src, U32 len, ParseError* error) noexcept;
Status program_resolve_labels(Program* program, ParseError* error) noexcept;

} // namespace pe
