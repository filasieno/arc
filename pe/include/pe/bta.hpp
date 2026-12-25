#pragma once

#include "pe/ir.hpp"
#include "pe/parse.hpp"

namespace pe {

struct ArcState;

Status program_bta(ArcState* st, ParseError* error) noexcept;
Status program_bta(Program* program, ParseError* error) noexcept;
Status program_bta_tables(Program* program, ParseError* error) noexcept;
Status program_division(Program* program, const U8* main_div, U32 main_argc, U8* param_div, U8* slot_div, U8* stmt_div) noexcept;
Void stamp_stmt_flags(Program* program, const U8* stmt_div) noexcept;

} // namespace pe
