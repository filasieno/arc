#pragma once

#include "pe/ast.hpp"

namespace pe {

Status frontend_parse(Ast* ast, const Char* src, U32 len, ParseError* error) noexcept;

} // namespace pe
