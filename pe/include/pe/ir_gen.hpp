#pragma once

#include "pe/ast.hpp"
#include "pe/ir.hpp"
#include "pe/parse.hpp"

namespace pe {

struct ArcState;

Status ir_gen(ArcState* st, ParseError* error) noexcept;
Status ir_gen(AstState* ast, Program* program, ParseError* error) noexcept;
Status ir_typecheck(Program* program, ParseError* error) noexcept;
Status program_resolve_labels(Program* program, ParseError* error) noexcept;
Status parse_program(ArcState* st, const Char* src, U32 len) noexcept;
Status ir_gen_tables(AstState* ast, Program* program, ParseError* error) noexcept;

} // namespace pe
