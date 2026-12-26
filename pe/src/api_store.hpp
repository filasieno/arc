#pragma once
#include "pe/api.hpp"

namespace pe {

struct ArcStateLayout {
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

inline ArcStateLayout* arcstore(ArcState* st) noexcept { return reinterpret_cast<ArcStateLayout*>(st); }
inline const ArcStateLayout* arcstore(const ArcState* st) noexcept { return reinterpret_cast<const ArcStateLayout*>(st); }

} // namespace pe
