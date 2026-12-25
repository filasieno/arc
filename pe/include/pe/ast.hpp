#pragma once

#include "pe/ir.hpp"
#include "pe/parse.hpp"

namespace pe {

enum class ExprOp : U8 { Int = 0, Float = 1, Bool = 2, Local = 3, Slot = 4, Add = 5, Sub = 6, Mul = 7, Eq = 8, Lt = 9, Div = 10, Mod = 11, Ne = 12, Gt = 13, Le = 14, Ge = 15, Shl = 16, Shr = 17, BitAnd = 18, BitXor = 19, BitOr = 20, LogAnd = 21, LogOr = 22, Neg = 23, Not = 24, BitNot = 25, Pos = 26, Select = 27, Cast = 28, Sizeof = 29, Comma = 30, Buf = 31 };

inline Bool expr_is_bin(U8 op) noexcept {
    return op == static_cast<U8>(ExprOp::Add) || op == static_cast<U8>(ExprOp::Sub) || op == static_cast<U8>(ExprOp::Mul) || op == static_cast<U8>(ExprOp::Div) || op == static_cast<U8>(ExprOp::Mod) || op == static_cast<U8>(ExprOp::Eq) || op == static_cast<U8>(ExprOp::Ne) || op == static_cast<U8>(ExprOp::Lt) || op == static_cast<U8>(ExprOp::Gt) || op == static_cast<U8>(ExprOp::Le) || op == static_cast<U8>(ExprOp::Ge) || op == static_cast<U8>(ExprOp::Shl) || op == static_cast<U8>(ExprOp::Shr) || op == static_cast<U8>(ExprOp::BitAnd) || op == static_cast<U8>(ExprOp::BitXor) || op == static_cast<U8>(ExprOp::BitOr) || op == static_cast<U8>(ExprOp::LogAnd) || op == static_cast<U8>(ExprOp::LogOr);
}

inline Bool expr_is_unary(U8 op) noexcept {
    return op == static_cast<U8>(ExprOp::Neg) || op == static_cast<U8>(ExprOp::Not) || op == static_cast<U8>(ExprOp::BitNot) || op == static_cast<U8>(ExprOp::Pos);
}

inline Bool expr_is_cast(U8 op) noexcept { return op == static_cast<U8>(ExprOp::Cast); }

inline Bool expr_is_sizeof(U8 op) noexcept { return op == static_cast<U8>(ExprOp::Sizeof); }

inline Bool expr_is_comma(U8 op) noexcept { return op == static_cast<U8>(ExprOp::Comma); }

struct Ast {
    Arena* arena;
    Program* program;

    U32 expr_count;
    U32 expr_cap;
    U8* expr_op;
    U8* expr_kind;
    U8* expr_type;
    I64* expr_payload;
    U32* expr_a;
    U32* expr_b;

    U32 stmt_count;
    U32 stmt_cap;
    U8* stmt_op;
    U32* stmt_dst;
    U32* stmt_a;
    U32* stmt_b;
    U32* stmt_c;
    U32* stmt_next;
    U32* stmt_arg_begin;
    U32* stmt_arg_count;
    U8* stmt_type;
    U8* stmt_bt;

    U32 arg_count;
    U32 arg_cap;
    U32* arg_expr;
    U32* arg_pred;

    U32* routine_entry;
    U32* sprite_entry;
};

Status ast_init(Ast* ast, Program* program) noexcept;
U32 ast_add_expr(Ast* ast, ExprOp op, I64 payload) noexcept;
U32 ast_add_stmt(Ast* ast, StmtOp op) noexcept;
Status ast_add_arg(Ast* ast, U32 expr, U32 pred) noexcept;
Status ast_typecheck(Ast* ast, ParseError* error) noexcept;
Status ast_lower(Ast* ast, Program* program, ParseError* error) noexcept;
Status ir_typecheck(Program* program, ParseError* error) noexcept;

} // namespace pe
