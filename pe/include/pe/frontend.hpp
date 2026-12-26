#pragma once

#include "pe/ast.hpp"
#include "pe/parse.hpp"

namespace pe {

struct ArcState;

Status frontend_prescan_slots(ArcState* st, const Char* src, U32 len, ParseError* error) noexcept;
Status frontend_parse(ArcState* st, const Char* src, U32 len, ParseError* error) noexcept;
Status frontend_link(ArcState* st, ParseError* error) noexcept;
Status frontend_prescan_slots(AstState* ast, const Char* src, U32 len, ParseError* error) noexcept;
Status frontend_parse(AstState* ast, const Char* src, U32 len, ParseError* error) noexcept;
Status frontend_prescan_slots_ast(AstState* ast, const Char* src, U32 len, ParseError* error) noexcept;
Status frontend_parse_ast(AstState* ast, const Char* src, U32 len, ParseError* error) noexcept;
Status frontend_link_ast(AstState* ast, ParseError* error) noexcept;

} // namespace pe
