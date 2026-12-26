#pragma once

#include "pe/ast.hpp"
#include "pe/ir.hpp"
#include "pe/parse.hpp"

namespace pe {

struct ArcState;

Status ir_gen(ArcState* st, ParseError* error) noexcept;
Status ir_typecheck(ArcState* st, ParseError* error) noexcept;
Status program_resolve_labels(ArcState* st, ParseError* error) noexcept;
Status residual_typecheck(ArcState* st, ParseError* error) noexcept;
Status residual_resolve_labels(ArcState* st, ParseError* error) noexcept;
Status parse_program(ArcState* st, const Char* src, U32 len) noexcept;

} // namespace pe
