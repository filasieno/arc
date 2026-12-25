#pragma once

#include "pe/ast.hpp"
#include "pe/ir.hpp"
#include "pe/parse.hpp"

namespace pe {

Status ir_gen(Ast* ast, Program* program, ParseError* error) noexcept;
Status ir_typecheck(Program* program, ParseError* error) noexcept;
Status program_resolve_labels(Program* program, ParseError* error) noexcept;
Status parse_program(Ast* ast, Program* program, ScopeGraph* names, const Char* src, U32 len, ParseError* error) noexcept;

} // namespace pe
