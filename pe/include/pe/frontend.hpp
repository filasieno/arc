#pragma once

#include "pe/ast.hpp"
#include "pe/parse.hpp"

namespace pe {

struct ArcState;

Status frontend_prescan_slots(ArcState* st, const Char* src, U32 len, ParseError* error) noexcept;
Status frontend_parse(ArcState* st, const Char* src, U32 len, ParseError* error) noexcept;
Status frontend_link(ArcState* st, ParseError* error) noexcept;
Status frontend_prescan_slots(Ast* ast, const Char* src, U32 len, ParseError* error) noexcept;
Status frontend_parse(Ast* ast, const Char* src, U32 len, ParseError* error) noexcept;
Status frontend_prescan_slots_ast(Ast* ast, const Char* src, U32 len, ParseError* error) noexcept;
Status frontend_parse_ast(Ast* ast, const Char* src, U32 len, ParseError* error) noexcept;
Status frontend_link_ast(Ast* ast, ParseError* error) noexcept;

} // namespace pe
