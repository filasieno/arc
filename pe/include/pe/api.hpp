#pragma once

#include "pe/ast.hpp"
#include "pe/bta.hpp"
#include "pe/cesk.hpp"
#include "pe/ir.hpp"
#include "pe/parse.hpp"
#include "pe/peval.hpp"
#include "pe/piece.hpp"
#include "pe/print.hpp"
#include "pe/scope.hpp"
#include "pe/sym.hpp"

namespace pe {

struct ArcState {
    Arena arena;
    SymTab syms;
    SymTab residual_syms;
    PieceTable source;
    PieceRoot source_root;
    PieceRoot saved_source_root;
    ParseError error;
    Ast ast;
    ScopeGraph scopes;
    Program program;
    Program residual;
    Cesk cesk;
    Printer printer;
    U8* name_bt;
    U8* slot_div;
    U8* stmt_div;
    U8* param_div;
};

Status arc_open(ArcState* st) noexcept;
Void arc_close(ArcState* st) noexcept;
Status arc_load(ArcState* st, const Char* src, U32 len) noexcept;
Status arc_run(ArcState* st, const Value* args, U32 argc, Value* result) noexcept;
Status arc_specialize(ArcState* st, const Bind* binds, U32 bind_count, const AbsVal* main_args, U32 main_argc, Program* residual) noexcept;
Status arc_source(const ArcState* st, PieceRoot root, Char* out, U32 cap, U32* len) noexcept;
PieceRoot arc_source_root(const ArcState* st) noexcept;
Arena* arc_arena(ArcState* st) noexcept;
SymTab* arc_syms(ArcState* st) noexcept;
Ast* arc_ast(ArcState* st) noexcept;
Program* arc_program(ArcState* st) noexcept;
ParseError* arc_error(ArcState* st) noexcept;
ScopeGraph* arc_scopes(ArcState* st) noexcept;

} // namespace pe
