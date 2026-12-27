#pragma once
#include "pe/api.hpp"
#include "mem_store.hpp"
#include "ast_store.hpp"
#include "cesk_store.hpp"
#include "env_store.hpp"
#include "ir_store.hpp"
#include "piece_store.hpp"
#include "print_store.hpp"
#include "scope_store.hpp"
#include "sym_store.hpp"

namespace pe {

struct ArcState {
    Arena* arena;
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
    SymCol* name_bt;
    U8* slot_div;
    U8* stmt_div;
    U8* param_div;
};

} // namespace pe
