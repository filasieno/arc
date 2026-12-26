#pragma once

#include "pe/ir.hpp"
#include "pe/parse.hpp"

namespace pe {

struct ArcState;

Status program_bta(ArcState* st, ParseError* error) noexcept;
Status program_division(ArcState* st, const U8* main_div, U32 main_argc, IdMap* param_div, IdMap* slot_div, IdMap* stmt_div) noexcept;
Void stamp_stmt_flags(ArcState* st, const IdMap* stmt_div) noexcept;

} // namespace pe
