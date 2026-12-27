#include "pe/api.hpp"
#include "pe/ast.hpp"
#include "ast_store.hpp"
#include "pe/ast_num.hpp"
#include "pe/scope.hpp"

namespace pe {


static Status grow_bytes(Arena* arena, Void** ptr, U32 elem, U32 old_cap, U32 new_cap) noexcept {
    Void* next = arena_alloc(arena, static_cast<Size>(elem) * new_cap, 8);
    if (next == nullptr) return Status::Full;
    mem_set(next, 0, static_cast<Size>(elem) * new_cap);
    if (*ptr != nullptr && old_cap != 0) mem_copy(next, *ptr, static_cast<Size>(elem) * old_cap);
    *ptr = next;
    return Status::Ok;
}

static U32 next_cap(U32 cap) noexcept { return cap == 0 ? 8u : cap * 2u; }

static Void ast_error(ParseError* error, const Char* msg) noexcept {
    if (error == nullptr || error->message[0] != 0) return;
    U32 n = 0;
    while (msg[n] != 0 && n + 1u < sizeof(error->message)) {
        error->message[n] = msg[n];
        ++n;
    }
    error->message[n] = 0;
}

Status ast_init(Ast* ast, Arena* arena, SymTab* syms) noexcept {
    if (ast == nullptr || arena == nullptr || syms == nullptr) return Status::BadArg;
    mem_set(ast, 0, sizeof(Ast));
    ast->arena = arena;
    ast->syms = syms;
    ast->main_sprite = id_none();
    ast->prec[0] = AstOpPrec{Tok::Star, 120, 121, ExprOp::Mul};
    ast->prec[1] = AstOpPrec{Tok::Slash, 120, 121, ExprOp::Div};
    ast->prec[2] = AstOpPrec{Tok::Percent, 120, 121, ExprOp::Mod};
    ast->prec[3] = AstOpPrec{Tok::Plus, 110, 111, ExprOp::Add};
    ast->prec[4] = AstOpPrec{Tok::Minus, 110, 111, ExprOp::Sub};
    ast->prec[5] = AstOpPrec{Tok::Shl, 100, 101, ExprOp::Shl};
    ast->prec[6] = AstOpPrec{Tok::Shr, 100, 101, ExprOp::Shr};
    ast->prec[7] = AstOpPrec{Tok::Lt, 90, 91, ExprOp::Lt};
    ast->prec[8] = AstOpPrec{Tok::Gt, 90, 91, ExprOp::Gt};
    ast->prec[9] = AstOpPrec{Tok::Le, 90, 91, ExprOp::Le};
    ast->prec[10] = AstOpPrec{Tok::Ge, 90, 91, ExprOp::Ge};
    ast->prec[11] = AstOpPrec{Tok::Eq, 80, 81, ExprOp::Eq};
    ast->prec[12] = AstOpPrec{Tok::EqEq, 80, 81, ExprOp::Eq};
    ast->prec[13] = AstOpPrec{Tok::Ne, 80, 81, ExprOp::Ne};
    ast->prec[14] = AstOpPrec{Tok::Amp, 70, 71, ExprOp::BitAnd};
    ast->prec[15] = AstOpPrec{Tok::Caret, 60, 61, ExprOp::BitXor};
    ast->prec[16] = AstOpPrec{Tok::Pipe, 50, 51, ExprOp::BitOr};
    ast->prec[17] = AstOpPrec{Tok::AndAnd, 40, 41, ExprOp::LogAnd};
    ast->prec[18] = AstOpPrec{Tok::OrOr, 30, 31, ExprOp::LogOr};
    ast->prec_count = 19;
    ast->keyword[0] = AstKeyword{"routine", Tok::Routine};
    ast->keyword[1] = AstKeyword{"sprite", Tok::Sprite};
    ast->keyword[2] = AstKeyword{"stream", Tok::Stream};
    ast->keyword[3] = AstKeyword{"var", Tok::Var};
    ast->keyword[4] = AstKeyword{"let", Tok::Let};
    ast->keyword[5] = AstKeyword{"if", Tok::If};
    ast->keyword[6] = AstKeyword{"then", Tok::Then};
    ast->keyword[7] = AstKeyword{"else", Tok::Else};
    ast->keyword[8] = AstKeyword{"tail", Tok::Tail};
    ast->keyword[9] = AstKeyword{"alloc", Tok::Alloc};
    ast->keyword[10] = AstKeyword{"class", Tok::Class};
    ast->keyword[11] = AstKeyword{"return", Tok::Return};
    ast->keyword[12] = AstKeyword{"halt", Tok::Halt};
    ast->keyword[13] = AstKeyword{"true", Tok::True};
    ast->keyword[14] = AstKeyword{"false", Tok::False};
    ast->keyword[15] = AstKeyword{"int", Tok::KwInt};
    ast->keyword[16] = AstKeyword{"i64", Tok::KwI64};
    ast->keyword[17] = AstKeyword{"i8", Tok::KwI8};
    ast->keyword[18] = AstKeyword{"i16", Tok::KwI16};
    ast->keyword[19] = AstKeyword{"i32", Tok::KwI32};
    ast->keyword[20] = AstKeyword{"u8", Tok::KwU8};
    ast->keyword[21] = AstKeyword{"u16", Tok::KwU16};
    ast->keyword[22] = AstKeyword{"u32", Tok::KwU32};
    ast->keyword[23] = AstKeyword{"u64", Tok::KwU64};
    ast->keyword[24] = AstKeyword{"f16", Tok::KwF16};
    ast->keyword[25] = AstKeyword{"f32", Tok::KwF32};
    ast->keyword[26] = AstKeyword{"f64", Tok::KwF64};
    ast->keyword[27] = AstKeyword{"bool", Tok::KwBool};
    ast->keyword[28] = AstKeyword{"addr", Tok::KwAddr};
    ast->keyword[29] = AstKeyword{"label", Tok::Label};
    ast->keyword[30] = AstKeyword{"jmp", Tok::Jmp};
    ast->keyword[31] = AstKeyword{"br", Tok::Br};
    ast->keyword[32] = AstKeyword{"phi", Tok::Phi};
    ast->keyword[33] = AstKeyword{"load", Tok::Load};
    ast->keyword[34] = AstKeyword{"store", Tok::Store};
    ast->keyword[35] = AstKeyword{"static", Tok::Static};
    ast->keyword[36] = AstKeyword{"dynamic", Tok::Dynamic};
    ast->keyword[37] = AstKeyword{"sizeof", Tok::Sizeof};
    ast->keyword[38] = AstKeyword{"buffer", Tok::Buffer};
    ast->keyword[39] = AstKeyword{"free", Tok::Free};
    ast->keyword[40] = AstKeyword{"realloc", Tok::Realloc};
    ast->keyword[41] = AstKeyword{"lazy", Tok::Lazy};
    ast->keyword[42] = AstKeyword{"fixed", Tok::Fixed};
    ast->keyword_count = 43;
    return Status::Ok;
}

static Status ensure_expr(Ast* ast) noexcept {
    if (ast->expr_count < ast->expr_cap) return Status::Ok;
    U32 cap = next_cap(ast->expr_cap);
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->expr_op), 1, ast->expr_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->expr_kind), 1, ast->expr_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->expr_type), 1, ast->expr_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->expr_payload), sizeof(I64), ast->expr_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->expr_name), sizeof(SymId), ast->expr_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->expr_a), sizeof(U32), ast->expr_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->expr_b), sizeof(U32), ast->expr_cap, cap) != Status::Ok) return Status::Full;
    ast->expr_cap = cap;
    return Status::Ok;
}

static Status ensure_stmt(Ast* ast) noexcept {
    if (ast->stmt_count < ast->stmt_cap) return Status::Ok;
    U32 cap = next_cap(ast->stmt_cap);
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->stmt_op), 1, ast->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->stmt_dst), sizeof(SymId), ast->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->stmt_slot), sizeof(U32), ast->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->stmt_a), sizeof(U32), ast->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->stmt_b), sizeof(U32), ast->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->stmt_c), sizeof(U32), ast->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->stmt_sym), sizeof(SymId), ast->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->stmt_next), sizeof(U32), ast->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->stmt_arg_begin), sizeof(U32), ast->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->stmt_arg_count), sizeof(U32), ast->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->stmt_type), 1, ast->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->stmt_bt), 1, ast->stmt_cap, cap) != Status::Ok) return Status::Full;
    ast->stmt_cap = cap;
    return Status::Ok;
}

static Status ensure_arg(Ast* ast) noexcept {
    if (ast->arg_count < ast->arg_cap) return Status::Ok;
    U32 cap = next_cap(ast->arg_cap);
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->arg_expr), sizeof(U32), ast->arg_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->arg_pred), sizeof(SymId), ast->arg_cap, cap) != Status::Ok) return Status::Full;
    ast->arg_cap = cap;
    return Status::Ok;
}

AstExprId ast_add_local(Ast* ast, SymId name) noexcept {
    AstExprId id = ast_add_expr(ast, ExprOp::Local, 0);
    if (!ast_expr_none(id)) ast->expr_name[ast_expr_idx(id)] = name;
    return id;
}

AstExprId ast_add_expr(Ast* ast, ExprOp op, I64 payload) noexcept {
    if (ensure_expr(ast) != Status::Ok) return AstExprId{};
    U32 id = ast->expr_count++;
    ast->expr_op[id] = static_cast<U8>(op);
    ast->expr_payload[id] = payload;
    ast->expr_name[id] = SymId{};
    ast->expr_a[id] = id_none();
    ast->expr_b[id] = id_none();
    ast->expr_type[id] = static_cast<U8>(AstType::Int);
    if (op == ExprOp::Bool) ast->expr_kind[id] = static_cast<U8>(AstValKind::Bool);
    else if (op == ExprOp::Float) ast->expr_kind[id] = static_cast<U8>(AstValKind::F64);
    else ast->expr_kind[id] = static_cast<U8>(AstValKind::Int);
    if (op == ExprOp::Bool) ast->expr_type[id] = static_cast<U8>(AstType::Bool);
    if (op == ExprOp::Float) ast->expr_type[id] = static_cast<U8>(AstType::F64);
    return ast_expr_from_idx(id);
}

AstStmtId ast_add_stmt(Ast* ast, AstStmtOp op) noexcept {
    if (ensure_stmt(ast) != Status::Ok) return AstStmtId{};
    U32 id = ast->stmt_count++;
    ast->stmt_op[id] = static_cast<U8>(op);
    ast->stmt_dst[id] = SymId{};
    ast->stmt_slot[id] = id_none();
    ast->stmt_a[id] = id_none();
    ast->stmt_b[id] = id_none();
    ast->stmt_c[id] = id_none();
    ast->stmt_sym[id] = SymId{};
    ast->stmt_next[id] = id_none();
    ast->stmt_arg_begin[id] = id_none();
    ast->stmt_arg_count[id] = 0;
    ast->stmt_type[id] = static_cast<U8>(AstType::Int);
    ast->stmt_bt[id] = static_cast<U8>(AstBindTime::Infer);
    return ast_stmt_from_idx(id);
}

AstArgId ast_add_arg(Ast* ast, AstExprId expr, SymId pred) noexcept {
    if (ast == nullptr || ensure_arg(ast) != Status::Ok) return AstArgId{};
    U32 id = ast->arg_count;
    ast->arg_expr[id] = ast_expr_idx(expr);
    ast->arg_pred[id] = pred;
    ast->arg_count += 1;
    return ast_arg_from_idx(id);
}

static Bool expr_is_literal(const Ast* ast, AstExprId expr) noexcept {
    if (!ast_expr_live(ast, expr)) return false;
    U8 op = ast_expr_op(ast, expr);
    return op == static_cast<U8>(ExprOp::Int) || op == static_cast<U8>(ExprOp::Float);
}

static Bool fit_literal(Ast* ast, AstExprId expr, U8 want) noexcept {
    if (!expr_is_literal(ast, expr)) return false;
    if (ast_expr_type(ast, expr) == want && ast_literal_fits(ast_expr_payload(ast, expr), ast_expr_type(ast, expr), want)) return true;
    if (!ast_literal_fits(ast_expr_payload(ast, expr), ast_expr_type(ast, expr), want)) return false;
    if (ast_type_is_float(want)) {
        AstValue in{ast_expr_payload(ast, expr), ast_expr_kind(ast, expr)};
        AstValue out{};
        if (!ast_num_cast(in, want, &out)) return false;
        ast->expr_op[ast_expr_idx(expr)] = static_cast<U8>(ExprOp::Float);
        ast_set_expr_payload(ast, expr, out.data);
        ast->expr_kind[ast_expr_idx(expr)] = out.kind;
    } else {
        ast->expr_kind[ast_expr_idx(expr)] = ast_type_kind(want);
    }
    ast_set_expr_type(ast, expr, want);
    return true;
}

static Bool expr_is_num_tree(U8 op) noexcept {
    return op == static_cast<U8>(ExprOp::Add) || op == static_cast<U8>(ExprOp::Sub) || op == static_cast<U8>(ExprOp::Mul) || op == static_cast<U8>(ExprOp::Div) || op == static_cast<U8>(ExprOp::Mod) || op == static_cast<U8>(ExprOp::Shl) || op == static_cast<U8>(ExprOp::Shr) || op == static_cast<U8>(ExprOp::BitAnd) || op == static_cast<U8>(ExprOp::BitXor) || op == static_cast<U8>(ExprOp::BitOr);
}

static Bool fit_expr(Ast* ast, AstExprId expr, U8 want, U32 depth) noexcept {
    if (!ast_expr_live(ast, expr) || depth > 4096u) return false;
    if (expr_is_literal(ast, expr)) return fit_literal(ast, expr, want);
    U8 op = ast_expr_op(ast, expr);
    Bool integer_tree = op == static_cast<U8>(ExprOp::Mod) || op == static_cast<U8>(ExprOp::Shl) || op == static_cast<U8>(ExprOp::Shr) || op == static_cast<U8>(ExprOp::BitAnd) || op == static_cast<U8>(ExprOp::BitXor) || op == static_cast<U8>(ExprOp::BitOr);
    if (expr_is_num_tree(op) && ast_type_is_num(want) && (!integer_tree || ast_type_is_int(want))) {
        if (!fit_expr(ast, ast_expr_a(ast, expr), want, depth + 1u)) return false;
        if (!fit_expr(ast, ast_expr_b(ast, expr), want, depth + 1u)) return false;
        ast_set_expr_type(ast, expr, want);
        return true;
    }
    if ((op == static_cast<U8>(ExprOp::Neg) || op == static_cast<U8>(ExprOp::Pos) || op == static_cast<U8>(ExprOp::BitNot)) && ast_type_is_num(want) && (op != static_cast<U8>(ExprOp::BitNot) || ast_type_is_int(want))) {
        AstExprId inner = ast_expr_a(ast, expr);
        Bool signed_min = op == static_cast<U8>(ExprOp::Neg) && (want == static_cast<U8>(AstType::Int) || want == static_cast<U8>(AstType::I64)) && ast_expr_live(ast, inner) && ast_expr_op(ast, inner) == static_cast<U8>(ExprOp::Int) && ast_expr_payload(ast, inner) < 0 && static_cast<U64>(ast_expr_payload(ast, inner)) == 0x8000000000000000ull;
        if (!signed_min && !fit_expr(ast, inner, want, depth + 1u)) return false;
        if (signed_min) {
            ast_set_expr_type(ast, inner, want);
            ast->expr_kind[ast_expr_idx(inner)] = ast_type_kind(want);
        }
        ast_set_expr_type(ast, expr, want);
        return true;
    }
    if (op == static_cast<U8>(ExprOp::Select)) {
        AstExprId other = ast_expr_select_alt(ast, expr);
        if (!fit_expr(ast, ast_expr_b(ast, expr), want, depth + 1u)) return false;
        if (!fit_expr(ast, other, want, depth + 1u)) return false;
        ast_set_expr_type(ast, expr, want);
        return true;
    }
    if (op == static_cast<U8>(ExprOp::Comma)) return fit_expr(ast, ast_expr_b(ast, expr), want, depth + 1u);
    return ast_expr_type(ast, expr) == want || (want == static_cast<U8>(AstType::Addr) && ast_expr_type(ast, expr) == static_cast<U8>(AstType::Frame));
}

struct NameTab {
    SymId* name;
    U8* type;
    AstClassId* cls;
    U32 count;
};

static Bool name_get(const NameTab* tab, SymId name, U8* type) noexcept {
    for (U32 i = 0; i < tab->count; ++i) {
        if (sym_eq(tab->name[i], name)) {
            *type = tab->type[i];
            return true;
        }
    }
    return false;
}

static Bool name_get_class(const NameTab* tab, SymId name, AstClassId* cls) noexcept {
    for (U32 i = 0; i < tab->count; ++i) {
        if (sym_eq(tab->name[i], name)) {
            *cls = tab->cls[i];
            return true;
        }
    }
    return false;
}

static Bool slot_instance_ok(Ast* ast, AstSlotId slot, AstExprId instance, const NameTab* tab, ParseError* error) noexcept {
    if (!ast_slot_live(ast, slot)) {
        ast_error(error, "unknown sprite variable");
        return false;
    }
    if (!ast_expr_live(ast, instance) || ast_expr_op(ast, instance) != static_cast<U8>(ExprOp::Local)) {
        ast_error(error, "sprite variable must name a frame instance");
        return false;
    }
    U8 type = 0;
    AstClassId cls{};
    SymId name = ast_expr_name(ast, instance);
    if (!name_get(tab, name, &type) || type != static_cast<U8>(AstType::Frame) || !name_get_class(tab, name, &cls)) {
        ast_error(error, "sprite variable must name a frame instance");
        return false;
    }
    if (cls != ast_slot_class(ast, slot)) {
        ast_error(error, "frame instance class does not match the sprite variable");
        return false;
    }
    return true;
}

static Status type_expr(Ast* ast, AstExprId expr, const NameTab* tab, ParseError* error) noexcept {
    AstExprList* stack = ast_expr_list_alloc(ast->arena);
    IdBitSet* seen = id_bitset_alloc(ast->arena);
    if (ast_expr_list_init(stack, ast) != Status::Ok || ast_expr_bits_init(seen, ast) != Status::Ok) return Status::Full;
    if (!ast_expr_none(expr) && ast_expr_list_push(stack, expr) != Status::Ok) return Status::Full;
    while (!ast_expr_list_empty(stack)) {
        AstExprId at = ast_expr_list_peek(stack);
        if (!ast_expr_live(ast, at)) {
            ast_error(error, "unknown value");
            return Status::Parse;
        }
        U8 op = ast_expr_op(ast, at);
        if ((expr_is_bin(op) || expr_is_unary(op) || expr_is_cast(op) || expr_is_sizeof(op) || expr_is_comma(op) || op == static_cast<U8>(ExprOp::Select) || op == static_cast<U8>(ExprOp::Slot)) && !ast_expr_bits_marked(seen, at)) {
            ast_expr_bits_mark(seen, at);
            if (ast_expr_live(ast, ast_expr_a(ast, at)) && ast_expr_list_push(stack, ast_expr_a(ast, at)) != Status::Ok) return Status::Full;
            if (ast_expr_live(ast, ast_expr_b(ast, at)) && ast_expr_list_push(stack, ast_expr_b(ast, at)) != Status::Ok) return Status::Full;
            if (op == static_cast<U8>(ExprOp::Select) && ast_expr_live(ast, ast_expr_select_alt(ast, at)) && ast_expr_list_push(stack, ast_expr_select_alt(ast, at)) != Status::Ok) return Status::Full;
            continue;
        }
        ast_expr_list_pop(stack);
        if (op == static_cast<U8>(ExprOp::Buf)) {
            if (!ast_buf_live(ast, ast_expr_buf(ast, at))) {
                ast_error(error, "unknown buffer");
                return Status::Parse;
            }
            ast_set_expr_type(ast, at, static_cast<U8>(AstType::Buffer));
        } else if (op == static_cast<U8>(ExprOp::Local)) {
            U8 type = 0;
            if (!name_get(tab, ast_expr_name(ast, at), &type)) {
                ast_error(error, "unresolved name");
                return Status::Parse;
            }
            ast_set_expr_type(ast, at, type);
        } else if (op == static_cast<U8>(ExprOp::Slot)) {
            AstSlotId slot = ast_expr_slot(ast, at);
            if (!slot_instance_ok(ast, slot, ast_expr_a(ast, at), tab, error)) return Status::Parse;
            ast_set_expr_type(ast, at, ast_slot_type(ast, slot));
        } else if (expr_is_unary(op)) {
            U8 a = ast_expr_type(ast, ast_expr_a(ast, at));
            if (op == static_cast<U8>(ExprOp::Not)) {
                if (a != static_cast<U8>(AstType::Bool)) { ast_error(error, "logical operand must be bool"); return Status::Parse; }
                ast_set_expr_type(ast, at, static_cast<U8>(AstType::Bool));
            } else if (op == static_cast<U8>(ExprOp::BitNot)) {
                if (!ast_type_is_int(a)) { ast_error(error, "bitwise operand must be integer"); return Status::Parse; }
                ast_set_expr_type(ast, at, a);
            } else {
                if (!ast_type_is_num(a)) { ast_error(error, "arithmetic operand must be numeric"); return Status::Parse; }
                ast_set_expr_type(ast, at, a);
            }
        } else if (op == static_cast<U8>(ExprOp::Select)) {
            AstExprId other = ast_expr_select_alt(ast, at);
            if (!ast_expr_live(ast, ast_expr_a(ast, at)) || ast_expr_type(ast, ast_expr_a(ast, at)) != static_cast<U8>(AstType::Bool)) {
                ast_error(error, "conditional expression types do not match");
                return Status::Parse;
            }
            U8 yes = ast_expr_type(ast, ast_expr_b(ast, at));
            U8 no = ast_expr_live(ast, other) ? ast_expr_type(ast, other) : yes;
            U8 want = yes;
            if (yes != no) {
                if (fit_expr(ast, other, yes, 0)) want = yes;
                else if (fit_expr(ast, ast_expr_b(ast, at), no, 0)) want = no;
                else {
                    ast_error(error, "conditional expression types do not match");
                    return Status::Parse;
                }
            }
            ast_set_expr_type(ast, at, want);
        } else if (expr_is_cast(op)) {
            if (!ast_expr_live(ast, ast_expr_a(ast, at))) {
                ast_error(error, "cast operand is missing");
                return Status::Parse;
            }
            U8 from = ast_expr_type(ast, ast_expr_a(ast, at));
            U8 want = static_cast<U8>(ast_expr_payload(ast, at));
            Bool ident_addr = from == want && (from == static_cast<U8>(AstType::Addr) || from == static_cast<U8>(AstType::Frame));
            Bool from_ok = ast_type_is_num(from) || from == static_cast<U8>(AstType::Bool) || ident_addr;
            Bool want_ok = ast_type_is_num(want) || want == static_cast<U8>(AstType::Bool) || ident_addr;
            if (!from_ok || !want_ok) {
                ast_error(error, "cast types are incompatible");
                return Status::Parse;
            }
            if (expr_is_literal(ast, ast_expr_a(ast, at)) || ast_expr_op(ast, ast_expr_a(ast, at)) == static_cast<U8>(ExprOp::Bool)) {
                AstValue in{ast_expr_payload(ast, ast_expr_a(ast, at)), ast_expr_kind(ast, ast_expr_a(ast, at))};
                AstValue out{};
                if (ast_num_convert(in, want, &out)) {
                    ast->expr_op[ast_expr_idx(at)] = want == static_cast<U8>(AstType::Bool) ? static_cast<U8>(ExprOp::Bool) : (ast_type_is_float(want) ? static_cast<U8>(ExprOp::Float) : static_cast<U8>(ExprOp::Int));
                    ast_set_expr_payload(ast, at, out.data);
                    ast->expr_kind[ast_expr_idx(at)] = out.kind;
                    ast_set_expr_a(ast, at, AstExprId{});
                }
            }
            ast_set_expr_type(ast, at, want);
        } else if (expr_is_sizeof(op)) {
            if (ast_expr_live(ast, ast_expr_a(ast, at))) ast_set_expr_payload(ast, at, static_cast<I64>(ast_type_size(ast_expr_type(ast, ast_expr_a(ast, at)))));
            ast_set_expr_type(ast, at, static_cast<U8>(AstType::Int));
        } else if (expr_is_comma(op)) {
            if (!ast_expr_live(ast, ast_expr_b(ast, at))) {
                ast_error(error, "comma operand is missing");
                return Status::Parse;
            }
            ast_set_expr_type(ast, at, ast_expr_type(ast, ast_expr_b(ast, at)));
        } else if (expr_is_bin(op)) {
            AstExprId left = ast_expr_a(ast, at);
            AstExprId right = ast_expr_b(ast, at);
            U8 a = ast_expr_type(ast, left);
            U8 b = ast_expr_type(ast, right);
            if (op == static_cast<U8>(ExprOp::LogAnd) || op == static_cast<U8>(ExprOp::LogOr)) {
                if (a != static_cast<U8>(AstType::Bool) || b != static_cast<U8>(AstType::Bool)) { ast_error(error, "logical operands must be bool"); return Status::Parse; }
                ast_set_expr_type(ast, at, static_cast<U8>(AstType::Bool));
                continue;
            }
            Bool integer_only = op == static_cast<U8>(ExprOp::Mod) || op == static_cast<U8>(ExprOp::Shl) || op == static_cast<U8>(ExprOp::Shr) || op == static_cast<U8>(ExprOp::BitAnd) || op == static_cast<U8>(ExprOp::BitXor) || op == static_cast<U8>(ExprOp::BitOr);
            Bool compare = op == static_cast<U8>(ExprOp::Lt) || op == static_cast<U8>(ExprOp::Gt) || op == static_cast<U8>(ExprOp::Le) || op == static_cast<U8>(ExprOp::Ge);
            if (integer_only && (!ast_type_is_int(a) || !ast_type_is_int(b))) { ast_error(error, "integer operands required"); return Status::Parse; }
            if ((compare || !integer_only) && op != static_cast<U8>(ExprOp::Eq) && op != static_cast<U8>(ExprOp::Ne) && (!ast_type_is_num(a) || !ast_type_is_num(b))) {
                ast_error(error, "arithmetic operands must be numeric");
                return Status::Parse;
            }
            U8 want = a;
            if (!expr_is_literal(ast, left) && (ast_type_is_num(a) || a == b) && fit_expr(ast, right, a, 0)) want = a;
            else if (!expr_is_literal(ast, right) && (ast_type_is_num(b) || a == b) && fit_expr(ast, left, b, 0)) want = b;
            else if (a == b && ast_type_is_num(a)) want = a;
            else if (fit_expr(ast, left, a, 0) && fit_expr(ast, right, a, 0)) want = a;
            else {
                ast_error(error, (op == static_cast<U8>(ExprOp::Eq) || op == static_cast<U8>(ExprOp::Ne)) ? "equality operands must have the same primitive type" : "arithmetic operands must have the same numeric type");
                return Status::Parse;
            }
            ast_set_expr_type(ast, at, (compare || op == static_cast<U8>(ExprOp::Eq) || op == static_cast<U8>(ExprOp::Ne)) ? static_cast<U8>(AstType::Bool) : want);
        }
    }
    return Status::Ok;
}

static Bool find_label(const Ast* ast, AstStmtId entry, SymId name) noexcept {
    if (ast_stmt_none(entry)) return false;
    for (AstStmtId i = ast_unit_stmt_first(ast, entry); !ast_stmt_none(i); i = ast_unit_stmt_next(ast, i)) {
        if (ast_stmt_op(ast, i) == static_cast<U8>(AstStmtOp::Label) && sym_eq(ast_stmt_dst(ast, i), name)) return true;
    }
    return false;
}

static AstStmtId find_label_stmt(const Ast* ast, AstStmtId entry, SymId name) noexcept {
    if (ast_stmt_none(entry)) return AstStmtId{};
    for (AstStmtId i = ast_unit_stmt_first(ast, entry); !ast_stmt_none(i); i = ast_unit_stmt_next(ast, i)) {
        if (ast_stmt_op(ast, i) == static_cast<U8>(AstStmtOp::Label) && sym_eq(ast_stmt_dst(ast, i), name)) return i;
    }
    return AstStmtId{};
}

static Status push_stmt(Ast* ast, AstStmtList* stack, IdBitSet* seen, AstStmtId stmt) noexcept {
    if (!ast_stmt_live(ast, stmt) || ast_stmt_bits_marked(seen, stmt)) return Status::Ok;
    ast_stmt_bits_mark(seen, stmt);
    return ast_stmt_list_push(stack, stmt);
}

static U32 name_tab_cap(const Ast* ast) noexcept {
    U32 n = 1;
    for (AstStmtId s = ast_stmt_first(ast); !ast_stmt_none(s); s = ast_next_stmt(ast, s)) ++n;
    for (AstParamId p = ast_param_first(ast); !ast_param_none(p); p = ast_next_param(ast, p)) ++n;
    return n;
}

Status ast_typecheck(ArcState* st, ParseError* error) noexcept {
    if (st == nullptr) return Status::BadArg;
    Ast* ast = arc_ast(st);
    if (ast_syms(ast) == nullptr) return Status::BadArg;

    for (AstRoutineId r = ast_routine_first(ast); !ast_routine_none(r); r = ast_next_routine(ast, r)) {
        AstStmtId entry = ast_routine_entry(ast, r);
        U8 result = ast_routine_result(ast, r);
        NameTab tab{};
        U32 cap = name_tab_cap(ast);
        tab.name = static_cast<SymId*>(arena_alloc(ast_arena(ast), sizeof(SymId) * cap, 4));
        tab.type = static_cast<U8*>(arena_alloc(ast_arena(ast), cap, 1));
        tab.cls = static_cast<AstClassId*>(arena_alloc(ast_arena(ast), sizeof(AstClassId) * cap, 4));
        if (tab.name == nullptr || tab.type == nullptr || tab.cls == nullptr) return Status::Full;
        for (AstParamId p = ast_routine_param_first(ast, r); !ast_param_none(p); p = ast_routine_param_next(ast, r, p)) {
            tab.name[tab.count] = ast_param_name(ast, p);
            tab.type[tab.count] = ast_param_type(ast, p);
            tab.cls[tab.count] = ast_param_type(ast, p) == static_cast<U8>(AstType::Frame) ? ast_param_class(ast, p) : AstClassId{};
            tab.count += 1;
        }
        IdBitSet* unit_seen = id_bitset_alloc(ast->arena);
        AstStmtList* unit_stack = ast_stmt_list_alloc(ast->arena);
        if (ast_stmt_bits_init(unit_seen, ast) != Status::Ok || ast_stmt_list_init(unit_stack, ast) != Status::Ok) return Status::Full;
        if (push_stmt(ast, unit_stack, unit_seen, entry) != Status::Ok) return Status::Full;
        while (!ast_stmt_list_empty(unit_stack)) {
            AstStmtId s = ast_stmt_list_pop(unit_stack);
            if (!ast_stmt_live(ast, s)) continue;
            U8 sop = ast_stmt_op(ast, s);
            if (!sym_none(ast_stmt_dst(ast, s)) && sop != static_cast<U8>(AstStmtOp::Label) && sop != static_cast<U8>(AstStmtOp::Store)) {
                tab.name[tab.count] = ast_stmt_dst(ast, s);
                tab.type[tab.count] = ast_stmt_type(ast, s);
                tab.cls[tab.count] = AstClassId{};
                if (ast_stmt_type(ast, s) == static_cast<U8>(AstType::Frame) && !sym_none(ast_stmt_sym(ast, s))) {
                    AstClassId cls = ast_find_class(ast, ast_stmt_sym(ast, s));
                    if (!ast_class_none(cls)) tab.cls[tab.count] = cls;
                }
                tab.count += 1;
            }
            if (sop == static_cast<U8>(AstStmtOp::If)) {
                if (push_stmt(ast, unit_stack, unit_seen, ast_stmt_b_stmt(ast, s)) != Status::Ok) return Status::Full;
                if (push_stmt(ast, unit_stack, unit_seen, ast_stmt_c_stmt(ast, s)) != Status::Ok) return Status::Full;
            } else if (sop == static_cast<U8>(AstStmtOp::Jmp)) {
                if (push_stmt(ast, unit_stack, unit_seen, find_label_stmt(ast, entry, ast_stmt_sym(ast, s))) != Status::Ok) return Status::Full;
            } else if (sop == static_cast<U8>(AstStmtOp::Br)) {
                if (push_stmt(ast, unit_stack, unit_seen, find_label_stmt(ast, entry, ast_stmt_sym(ast, s))) != Status::Ok) return Status::Full;
                if (push_stmt(ast, unit_stack, unit_seen, find_label_stmt(ast, entry, ast_stmt_dst(ast, s))) != Status::Ok) return Status::Full;
            }
            if (!ast_stmt_none(ast_stmt_next(ast, s)) && push_stmt(ast, unit_stack, unit_seen, ast_stmt_next(ast, s)) != Status::Ok) return Status::Full;
        }
        IdBitSet* seen = id_bitset_alloc(ast->arena);
        AstStmtList* stack = ast_stmt_list_alloc(ast->arena);
        if (ast_stmt_bits_init(seen, ast) != Status::Ok || ast_stmt_list_init(stack, ast) != Status::Ok) return Status::Full;
        if (push_stmt(ast, stack, seen, entry) != Status::Ok) return Status::Full;
        while (!ast_stmt_list_empty(stack)) {
            AstStmtId pc = ast_stmt_list_pop(stack);
            if (!ast_stmt_live(ast, pc)) continue;
            U8 op = ast_stmt_op(ast, pc);
            if (op == static_cast<U8>(AstStmtOp::Let) || op == static_cast<U8>(AstStmtOp::Store) || op == static_cast<U8>(AstStmtOp::Halt) || op == static_cast<U8>(AstStmtOp::Return) || op == static_cast<U8>(AstStmtOp::If) || op == static_cast<U8>(AstStmtOp::Br) || op == static_cast<U8>(AstStmtOp::TailFrame) || op == static_cast<U8>(AstStmtOp::BufAlloc) || op == static_cast<U8>(AstStmtOp::BufRealloc)) {
                Status typed = type_expr(ast, ast_stmt_a_expr(ast, pc), &tab, error);
                if (typed != Status::Ok) return typed;
            }
            if (op == static_cast<U8>(AstStmtOp::Load) || op == static_cast<U8>(AstStmtOp::AddrStore) || op == static_cast<U8>(AstStmtOp::Store)) {
                Status typed = type_expr(ast, ast_stmt_a_expr(ast, pc), &tab, error);
                if (typed != Status::Ok) return typed;
                typed = type_expr(ast, ast_stmt_b_expr(ast, pc), &tab, error);
                if (typed != Status::Ok) return typed;
            }
            if (op == static_cast<U8>(AstStmtOp::AddrStore)) {
                Status typed = type_expr(ast, ast_stmt_c_expr(ast, pc), &tab, error);
                if (typed != Status::Ok) return typed;
                if (ast_expr_live(ast, ast_stmt_c_expr(ast, pc)) && ast_expr_op(ast, ast_stmt_c_expr(ast, pc)) == static_cast<U8>(ExprOp::Buf)) {
                    ast_error(error, "buffer handle cannot be stored");
                    return Status::Parse;
                }
            }
            for (AstArgId a = ast_stmt_arg_first(ast, pc); !ast_arg_none(a); a = ast_stmt_arg_next(ast, pc, a)) {
                Status typed = type_expr(ast, ast_arg_expr(ast, a), &tab, error);
                if (typed != Status::Ok) return typed;
            }
            if (op == static_cast<U8>(AstStmtOp::Let)) {
                if (ast_expr_live(ast, ast_stmt_a_expr(ast, pc)) && ast_expr_op(ast, ast_stmt_a_expr(ast, pc)) == static_cast<U8>(ExprOp::Buf)) {
                    ast_error(error, "buffer handle cannot be captured");
                    return Status::Parse;
                }
                if (!fit_expr(ast, ast_stmt_a_expr(ast, pc), ast_stmt_type(ast, pc), 0)) {
                    ast_error(error, "local initializer does not match its type");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::Store)) {
                AstSlotId slot = ast_stmt_slot(ast, pc);
                if (!ast_slot_live(ast, slot) || !fit_expr(ast, ast_stmt_a_expr(ast, pc), ast_slot_type(ast, slot), 0)) {
                    ast_error(error, "store type does not match the variable");
                    return Status::Parse;
                }
                if (!slot_instance_ok(ast, slot, ast_stmt_b_expr(ast, pc), &tab, error)) return Status::Parse;
            } else if (op == static_cast<U8>(AstStmtOp::Return) || op == static_cast<U8>(AstStmtOp::Halt)) {
                if (ast_expr_live(ast, ast_stmt_a_expr(ast, pc)) && ast_expr_op(ast, ast_stmt_a_expr(ast, pc)) == static_cast<U8>(ExprOp::Buf)) {
                    ast_error(error, "buffer handle cannot be captured");
                    return Status::Parse;
                }
                if (op == static_cast<U8>(AstStmtOp::Return) && !fit_expr(ast, ast_stmt_a_expr(ast, pc), result, 0)) {
                    ast_error(error, "return type does not match the routine");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::Call)) {
                if (!ast_sprite_none(ast_find_sprite(ast, ast_stmt_sym(ast, pc)))) {
                    ast_error(error, "sprite calls must use tail");
                    return Status::Parse;
                }
                AstRoutineId routine = ast_find_routine(ast, ast_stmt_sym(ast, pc));
                if (ast_routine_none(routine) || ast_stmt_arg_count(ast, pc) != ast_routine_param_count(ast, routine)) {
                    ast_error(error, "routine call does not match its arguments");
                    return Status::Parse;
                }
                AstParamId param = ast_routine_param_first(ast, routine);
                for (AstArgId a = ast_stmt_arg_first(ast, pc); !ast_arg_none(a); a = ast_stmt_arg_next(ast, pc, a)) {
                    U8 want = ast_param_type(ast, param);
                    if (!fit_expr(ast, ast_arg_expr(ast, a), want, 0)) {
                        ast_error(error, "argument type does not match");
                        return Status::Parse;
                    }
                    param = ast_routine_param_next(ast, routine, param);
                }
                if (ast_stmt_type(ast, pc) != ast_routine_result(ast, routine)) {
                    ast_error(error, "routine result does not match the local type");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::Phi)) {
                for (AstArgId a = ast_stmt_arg_first(ast, pc); !ast_arg_none(a); a = ast_stmt_arg_next(ast, pc, a)) {
                    if (!fit_expr(ast, ast_arg_expr(ast, a), ast_stmt_type(ast, pc), 0)) {
                        ast_error(error, "phi argument type does not match");
                        return Status::Parse;
                    }
                }
            } else if (op == static_cast<U8>(AstStmtOp::Tail)) {
                AstSpriteId callee = ast_find_sprite(ast, ast_stmt_sym(ast, pc));
                if (ast_sprite_none(callee)) {
                    U8 target = 0;
                    if (!name_get(&tab, ast_stmt_sym(ast, pc), &target) || target != static_cast<U8>(AstType::Frame)) {
                        ast_error(error, "sprite call does not match its arguments");
                        return Status::Parse;
                    }
                } else if (ast_stmt_arg_count(ast, pc) != ast_sprite_param_count(ast, callee)) {
                    ast_error(error, "sprite call does not match its arguments");
                    return Status::Parse;
                } else {
                    AstParamId param = ast_sprite_param_first(ast, callee);
                    for (AstArgId a = ast_stmt_arg_first(ast, pc); !ast_arg_none(a); a = ast_stmt_arg_next(ast, pc, a)) {
                        U8 want = ast_param_type(ast, param);
                        if (!fit_expr(ast, ast_arg_expr(ast, a), want, 0)) {
                            ast_error(error, "argument type does not match");
                            return Status::Parse;
                        }
                        param = ast_sprite_param_next(ast, callee, param);
                    }
                }
            } else if (op == static_cast<U8>(AstStmtOp::Load) || op == static_cast<U8>(AstStmtOp::AddrStore)) {
                U8 addr = ast_expr_type(ast, ast_stmt_a_expr(ast, pc));
                if (addr != static_cast<U8>(AstType::Addr) && addr != static_cast<U8>(AstType::Frame) && addr != static_cast<U8>(AstType::Buffer)) {
                    ast_error(error, "memory address must be addr, frame, or buffer");
                    return Status::Parse;
                }
                if (!fit_expr(ast, ast_stmt_b_expr(ast, pc), static_cast<U8>(AstType::Int), 0)) {
                    ast_error(error, "memory offset must be int");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::BufAlloc) || op == static_cast<U8>(AstStmtOp::BufRealloc)) {
                if (!ast_buf_live(ast, ast_stmt_c_buf(ast, pc))) {
                    ast_error(error, "unknown buffer");
                    return Status::Parse;
                }
                if (!fit_expr(ast, ast_stmt_a_expr(ast, pc), static_cast<U8>(AstType::Int), 0)) {
                    ast_error(error, "buffer size must be int");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::BufFree)) {
                if (!ast_buf_live(ast, ast_stmt_c_buf(ast, pc))) {
                    ast_error(error, "unknown buffer");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::TailFrame)) {
                if (!ast_expr_live(ast, ast_stmt_a_expr(ast, pc)) || ast_expr_type(ast, ast_stmt_a_expr(ast, pc)) != static_cast<U8>(AstType::Frame)) {
                    ast_error(error, "tail target must be a frame instance");
                    return Status::Parse;
                }
                AstArgId first_arg = ast_stmt_arg_first(ast, pc);
                if (ast_arg_none(first_arg) || ast_expr_type(ast, ast_arg_expr(ast, first_arg)) != static_cast<U8>(AstType::Frame)) {
                    ast_error(error, "sprite call must pass a frame instance");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::If) || op == static_cast<U8>(AstStmtOp::Br)) {
                if (ast_expr_type(ast, ast_stmt_a_expr(ast, pc)) != static_cast<U8>(AstType::Bool)) {
                    ast_error(error, "condition must be bool");
                    return Status::Parse;
                }
            }
            if (op == static_cast<U8>(AstStmtOp::Jmp) && !find_label(ast, entry, ast_stmt_sym(ast, pc))) {
                ast_error(error, "unknown jump label");
                return Status::Parse;
            }
            if (op == static_cast<U8>(AstStmtOp::Br)) {
                if (!find_label(ast, entry, ast_stmt_sym(ast, pc)) || !find_label(ast, entry, ast_stmt_dst(ast, pc))) {
                    ast_error(error, "unknown branch label");
                    return Status::Parse;
                }
            }
            if (op == static_cast<U8>(AstStmtOp::If)) {
                if (push_stmt(ast, stack, seen, ast_stmt_b_stmt(ast, pc)) != Status::Ok) return Status::Full;
                if (push_stmt(ast, stack, seen, ast_stmt_c_stmt(ast, pc)) != Status::Ok) return Status::Full;
            } else if (op == static_cast<U8>(AstStmtOp::Jmp)) {
                if (push_stmt(ast, stack, seen, find_label_stmt(ast, entry, ast_stmt_sym(ast, pc))) != Status::Ok) return Status::Full;
            } else if (op == static_cast<U8>(AstStmtOp::Br)) {
                if (push_stmt(ast, stack, seen, find_label_stmt(ast, entry, ast_stmt_sym(ast, pc))) != Status::Ok) return Status::Full;
                if (push_stmt(ast, stack, seen, find_label_stmt(ast, entry, ast_stmt_dst(ast, pc))) != Status::Ok) return Status::Full;
            }
            if (!ast_stmt_none(ast_stmt_next(ast, pc)) && push_stmt(ast, stack, seen, ast_stmt_next(ast, pc)) != Status::Ok) return Status::Full;
        }
    }

    for (AstSpriteId s = ast_sprite_first(ast); !ast_sprite_none(s); s = ast_next_sprite(ast, s)) {
        AstStmtId entry = ast_sprite_entry(ast, s);
        U8 result = static_cast<U8>(AstType::Int);
        NameTab tab{};
        U32 cap = name_tab_cap(ast);
        tab.name = static_cast<SymId*>(arena_alloc(ast_arena(ast), sizeof(SymId) * cap, 4));
        tab.type = static_cast<U8*>(arena_alloc(ast_arena(ast), cap, 1));
        tab.cls = static_cast<AstClassId*>(arena_alloc(ast_arena(ast), sizeof(AstClassId) * cap, 4));
        if (tab.name == nullptr || tab.type == nullptr || tab.cls == nullptr) return Status::Full;
        for (AstParamId p = ast_sprite_param_first(ast, s); !ast_param_none(p); p = ast_sprite_param_next(ast, s, p)) {
            tab.name[tab.count] = ast_param_name(ast, p);
            tab.type[tab.count] = ast_param_type(ast, p);
            tab.cls[tab.count] = ast_param_type(ast, p) == static_cast<U8>(AstType::Frame) ? ast_param_class(ast, p) : AstClassId{};
            tab.count += 1;
        }
        IdBitSet* unit_seen = id_bitset_alloc(ast->arena);
        AstStmtList* unit_stack = ast_stmt_list_alloc(ast->arena);
        if (ast_stmt_bits_init(unit_seen, ast) != Status::Ok || ast_stmt_list_init(unit_stack, ast) != Status::Ok) return Status::Full;
        if (push_stmt(ast, unit_stack, unit_seen, entry) != Status::Ok) return Status::Full;
        while (!ast_stmt_list_empty(unit_stack)) {
            AstStmtId stmt = ast_stmt_list_pop(unit_stack);
            if (!ast_stmt_live(ast, stmt)) continue;
            U8 sop = ast_stmt_op(ast, stmt);
            if (!sym_none(ast_stmt_dst(ast, stmt)) && sop != static_cast<U8>(AstStmtOp::Label) && sop != static_cast<U8>(AstStmtOp::Store)) {
                tab.name[tab.count] = ast_stmt_dst(ast, stmt);
                tab.type[tab.count] = ast_stmt_type(ast, stmt);
                tab.cls[tab.count] = AstClassId{};
                if (ast_stmt_type(ast, stmt) == static_cast<U8>(AstType::Frame) && !sym_none(ast_stmt_sym(ast, stmt))) {
                    AstClassId cls = ast_find_class(ast, ast_stmt_sym(ast, stmt));
                    if (!ast_class_none(cls)) tab.cls[tab.count] = cls;
                }
                tab.count += 1;
            }
            if (sop == static_cast<U8>(AstStmtOp::If)) {
                if (push_stmt(ast, unit_stack, unit_seen, ast_stmt_b_stmt(ast, stmt)) != Status::Ok) return Status::Full;
                if (push_stmt(ast, unit_stack, unit_seen, ast_stmt_c_stmt(ast, stmt)) != Status::Ok) return Status::Full;
            } else if (sop == static_cast<U8>(AstStmtOp::Jmp)) {
                if (push_stmt(ast, unit_stack, unit_seen, find_label_stmt(ast, entry, ast_stmt_sym(ast, stmt))) != Status::Ok) return Status::Full;
            } else if (sop == static_cast<U8>(AstStmtOp::Br)) {
                if (push_stmt(ast, unit_stack, unit_seen, find_label_stmt(ast, entry, ast_stmt_sym(ast, stmt))) != Status::Ok) return Status::Full;
                if (push_stmt(ast, unit_stack, unit_seen, find_label_stmt(ast, entry, ast_stmt_dst(ast, stmt))) != Status::Ok) return Status::Full;
            }
            if (!ast_stmt_none(ast_stmt_next(ast, stmt)) && push_stmt(ast, unit_stack, unit_seen, ast_stmt_next(ast, stmt)) != Status::Ok) return Status::Full;
        }
        IdBitSet* seen = id_bitset_alloc(ast->arena);
        AstStmtList* stack = ast_stmt_list_alloc(ast->arena);
        if (ast_stmt_bits_init(seen, ast) != Status::Ok || ast_stmt_list_init(stack, ast) != Status::Ok) return Status::Full;
        if (push_stmt(ast, stack, seen, entry) != Status::Ok) return Status::Full;
        while (!ast_stmt_list_empty(stack)) {
            AstStmtId pc = ast_stmt_list_pop(stack);
            if (!ast_stmt_live(ast, pc)) continue;
            U8 op = ast_stmt_op(ast, pc);
            if (op == static_cast<U8>(AstStmtOp::Let) || op == static_cast<U8>(AstStmtOp::Store) || op == static_cast<U8>(AstStmtOp::Halt) || op == static_cast<U8>(AstStmtOp::Return) || op == static_cast<U8>(AstStmtOp::If) || op == static_cast<U8>(AstStmtOp::Br) || op == static_cast<U8>(AstStmtOp::TailFrame) || op == static_cast<U8>(AstStmtOp::BufAlloc) || op == static_cast<U8>(AstStmtOp::BufRealloc)) {
                Status typed = type_expr(ast, ast_stmt_a_expr(ast, pc), &tab, error);
                if (typed != Status::Ok) return typed;
            }
            if (op == static_cast<U8>(AstStmtOp::Load) || op == static_cast<U8>(AstStmtOp::AddrStore) || op == static_cast<U8>(AstStmtOp::Store)) {
                Status typed = type_expr(ast, ast_stmt_a_expr(ast, pc), &tab, error);
                if (typed != Status::Ok) return typed;
                typed = type_expr(ast, ast_stmt_b_expr(ast, pc), &tab, error);
                if (typed != Status::Ok) return typed;
            }
            if (op == static_cast<U8>(AstStmtOp::AddrStore)) {
                Status typed = type_expr(ast, ast_stmt_c_expr(ast, pc), &tab, error);
                if (typed != Status::Ok) return typed;
                if (ast_expr_live(ast, ast_stmt_c_expr(ast, pc)) && ast_expr_op(ast, ast_stmt_c_expr(ast, pc)) == static_cast<U8>(ExprOp::Buf)) {
                    ast_error(error, "buffer handle cannot be stored");
                    return Status::Parse;
                }
            }
            for (AstArgId a = ast_stmt_arg_first(ast, pc); !ast_arg_none(a); a = ast_stmt_arg_next(ast, pc, a)) {
                Status typed = type_expr(ast, ast_arg_expr(ast, a), &tab, error);
                if (typed != Status::Ok) return typed;
            }
            if (op == static_cast<U8>(AstStmtOp::Let)) {
                if (ast_expr_live(ast, ast_stmt_a_expr(ast, pc)) && ast_expr_op(ast, ast_stmt_a_expr(ast, pc)) == static_cast<U8>(ExprOp::Buf)) {
                    ast_error(error, "buffer handle cannot be captured");
                    return Status::Parse;
                }
                if (!fit_expr(ast, ast_stmt_a_expr(ast, pc), ast_stmt_type(ast, pc), 0)) {
                    ast_error(error, "local initializer does not match its type");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::Store)) {
                AstSlotId slot = ast_stmt_slot(ast, pc);
                if (!ast_slot_live(ast, slot) || !fit_expr(ast, ast_stmt_a_expr(ast, pc), ast_slot_type(ast, slot), 0)) {
                    ast_error(error, "store type does not match the variable");
                    return Status::Parse;
                }
                if (!slot_instance_ok(ast, slot, ast_stmt_b_expr(ast, pc), &tab, error)) return Status::Parse;
            } else if (op == static_cast<U8>(AstStmtOp::Return) || op == static_cast<U8>(AstStmtOp::Halt)) {
                if (ast_expr_live(ast, ast_stmt_a_expr(ast, pc)) && ast_expr_op(ast, ast_stmt_a_expr(ast, pc)) == static_cast<U8>(ExprOp::Buf)) {
                    ast_error(error, "buffer handle cannot be captured");
                    return Status::Parse;
                }
                if (op == static_cast<U8>(AstStmtOp::Return) && !fit_expr(ast, ast_stmt_a_expr(ast, pc), result, 0)) {
                    ast_error(error, "return type does not match the routine");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::Call)) {
                if (!ast_sprite_none(ast_find_sprite(ast, ast_stmt_sym(ast, pc)))) {
                    ast_error(error, "sprite calls must use tail");
                    return Status::Parse;
                }
                AstRoutineId routine = ast_find_routine(ast, ast_stmt_sym(ast, pc));
                if (ast_routine_none(routine) || ast_stmt_arg_count(ast, pc) != ast_routine_param_count(ast, routine)) {
                    ast_error(error, "routine call does not match its arguments");
                    return Status::Parse;
                }
                AstParamId param = ast_routine_param_first(ast, routine);
                for (AstArgId a = ast_stmt_arg_first(ast, pc); !ast_arg_none(a); a = ast_stmt_arg_next(ast, pc, a)) {
                    U8 want = ast_param_type(ast, param);
                    if (!fit_expr(ast, ast_arg_expr(ast, a), want, 0)) {
                        ast_error(error, "argument type does not match");
                        return Status::Parse;
                    }
                    param = ast_routine_param_next(ast, routine, param);
                }
                if (ast_stmt_type(ast, pc) != ast_routine_result(ast, routine)) {
                    ast_error(error, "routine result does not match the local type");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::Phi)) {
                for (AstArgId a = ast_stmt_arg_first(ast, pc); !ast_arg_none(a); a = ast_stmt_arg_next(ast, pc, a)) {
                    if (!fit_expr(ast, ast_arg_expr(ast, a), ast_stmt_type(ast, pc), 0)) {
                        ast_error(error, "phi argument type does not match");
                        return Status::Parse;
                    }
                }
            } else if (op == static_cast<U8>(AstStmtOp::Tail)) {
                AstSpriteId callee = ast_find_sprite(ast, ast_stmt_sym(ast, pc));
                if (ast_sprite_none(callee)) {
                    U8 target = 0;
                    if (!name_get(&tab, ast_stmt_sym(ast, pc), &target) || target != static_cast<U8>(AstType::Frame)) {
                        ast_error(error, "sprite call does not match its arguments");
                        return Status::Parse;
                    }
                } else if (ast_stmt_arg_count(ast, pc) != ast_sprite_param_count(ast, callee)) {
                    ast_error(error, "sprite call does not match its arguments");
                    return Status::Parse;
                } else {
                    AstParamId param = ast_sprite_param_first(ast, callee);
                    for (AstArgId a = ast_stmt_arg_first(ast, pc); !ast_arg_none(a); a = ast_stmt_arg_next(ast, pc, a)) {
                        U8 want = ast_param_type(ast, param);
                        if (!fit_expr(ast, ast_arg_expr(ast, a), want, 0)) {
                            ast_error(error, "argument type does not match");
                            return Status::Parse;
                        }
                        param = ast_sprite_param_next(ast, callee, param);
                    }
                }
            } else if (op == static_cast<U8>(AstStmtOp::Load) || op == static_cast<U8>(AstStmtOp::AddrStore)) {
                U8 addr = ast_expr_type(ast, ast_stmt_a_expr(ast, pc));
                if (addr != static_cast<U8>(AstType::Addr) && addr != static_cast<U8>(AstType::Frame) && addr != static_cast<U8>(AstType::Buffer)) {
                    ast_error(error, "memory address must be addr, frame, or buffer");
                    return Status::Parse;
                }
                if (!fit_expr(ast, ast_stmt_b_expr(ast, pc), static_cast<U8>(AstType::Int), 0)) {
                    ast_error(error, "memory offset must be int");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::BufAlloc) || op == static_cast<U8>(AstStmtOp::BufRealloc)) {
                if (!ast_buf_live(ast, ast_stmt_c_buf(ast, pc))) {
                    ast_error(error, "unknown buffer");
                    return Status::Parse;
                }
                if (!fit_expr(ast, ast_stmt_a_expr(ast, pc), static_cast<U8>(AstType::Int), 0)) {
                    ast_error(error, "buffer size must be int");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::BufFree)) {
                if (!ast_buf_live(ast, ast_stmt_c_buf(ast, pc))) {
                    ast_error(error, "unknown buffer");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::TailFrame)) {
                if (!ast_expr_live(ast, ast_stmt_a_expr(ast, pc)) || ast_expr_type(ast, ast_stmt_a_expr(ast, pc)) != static_cast<U8>(AstType::Frame)) {
                    ast_error(error, "tail target must be a frame instance");
                    return Status::Parse;
                }
                AstArgId first_arg = ast_stmt_arg_first(ast, pc);
                if (ast_arg_none(first_arg) || ast_expr_type(ast, ast_arg_expr(ast, first_arg)) != static_cast<U8>(AstType::Frame)) {
                    ast_error(error, "sprite call must pass a frame instance");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::If) || op == static_cast<U8>(AstStmtOp::Br)) {
                if (ast_expr_type(ast, ast_stmt_a_expr(ast, pc)) != static_cast<U8>(AstType::Bool)) {
                    ast_error(error, "condition must be bool");
                    return Status::Parse;
                }
            }
            if (op == static_cast<U8>(AstStmtOp::Jmp) && !find_label(ast, entry, ast_stmt_sym(ast, pc))) {
                ast_error(error, "unknown jump label");
                return Status::Parse;
            }
            if (op == static_cast<U8>(AstStmtOp::Br)) {
                if (!find_label(ast, entry, ast_stmt_sym(ast, pc)) || !find_label(ast, entry, ast_stmt_dst(ast, pc))) {
                    ast_error(error, "unknown branch label");
                    return Status::Parse;
                }
            }
            if (op == static_cast<U8>(AstStmtOp::If)) {
                if (push_stmt(ast, stack, seen, ast_stmt_b_stmt(ast, pc)) != Status::Ok) return Status::Full;
                if (push_stmt(ast, stack, seen, ast_stmt_c_stmt(ast, pc)) != Status::Ok) return Status::Full;
            } else if (op == static_cast<U8>(AstStmtOp::Jmp)) {
                if (push_stmt(ast, stack, seen, find_label_stmt(ast, entry, ast_stmt_sym(ast, pc))) != Status::Ok) return Status::Full;
            } else if (op == static_cast<U8>(AstStmtOp::Br)) {
                if (push_stmt(ast, stack, seen, find_label_stmt(ast, entry, ast_stmt_sym(ast, pc))) != Status::Ok) return Status::Full;
                if (push_stmt(ast, stack, seen, find_label_stmt(ast, entry, ast_stmt_dst(ast, pc))) != Status::Ok) return Status::Full;
            }
            if (!ast_stmt_none(ast_stmt_next(ast, pc)) && push_stmt(ast, stack, seen, ast_stmt_next(ast, pc)) != Status::Ok) return Status::Full;
        }
    }

    for (AstExprId lit = ast_expr_first(ast); !ast_expr_none(lit); lit = ast_next_expr(ast, lit)) {
        if (ast_expr_op(ast, lit) != static_cast<U8>(ExprOp::Int)) continue;
        U8 type = ast_expr_type(ast, lit);
        if ((type != static_cast<U8>(AstType::Int) && type != static_cast<U8>(AstType::I64)) || ast_expr_payload(ast, lit) >= 0) continue;
        Bool used = false;
        Bool allowed = false;
        for (AstExprId parent = ast_expr_first(ast); !ast_expr_none(parent); parent = ast_next_expr(ast, parent)) {
            if (ast_expr_a(ast, parent) == lit || ast_expr_b(ast, parent) == lit || (ast_expr_op(ast, parent) == static_cast<U8>(ExprOp::Select) && ast_expr_select_alt(ast, parent) == lit)) used = true;
            if (ast_expr_a(ast, parent) != lit) continue;
            U8 pop = ast_expr_op(ast, parent);
            U8 ptype = ast_expr_type(ast, parent);
            if (pop == static_cast<U8>(ExprOp::Neg) && (ptype == static_cast<U8>(AstType::Int) || ptype == static_cast<U8>(AstType::I64)) && static_cast<U64>(ast_expr_payload(ast, lit)) == 0x8000000000000000ull) allowed = true;
            if (pop == static_cast<U8>(ExprOp::Cast) && ast_type_is_uint(ptype) && ast_literal_fits(ast_expr_payload(ast, lit), type, ptype)) allowed = true;
        }
        for (AstStmtId stmt = ast_stmt_first(ast); !ast_stmt_none(stmt); stmt = ast_next_stmt(ast, stmt)) {
            if (ast_stmt_a_expr(ast, stmt) == lit || ast_stmt_b_expr(ast, stmt) == lit || ast_stmt_c_expr(ast, stmt) == lit) used = true;
            for (AstArgId a = ast_stmt_arg_first(ast, stmt); !ast_arg_none(a); a = ast_stmt_arg_next(ast, stmt, a)) {
                if (ast_arg_expr(ast, a) == lit) used = true;
            }
        }
        if (used && !allowed) {
            ast_error(error, "integer literal is out of range");
            return Status::Parse;
        }
    }
    return Status::Ok;
}

static Status ensure_routines(Ast* ast) noexcept {
    if (ast->routine_count < ast->routine_cap) return Status::Ok;
    U32 cap = next_cap(ast->routine_cap);
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->routine_name), sizeof(SymId), ast->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->routine_param_begin), sizeof(U32), ast->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->routine_param_count), sizeof(U32), ast->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->routine_entry), sizeof(U32), ast->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->routine_result), sizeof(U8), ast->routine_cap, cap) != Status::Ok) return Status::Full;
    ast->routine_cap = cap;
    return Status::Ok;
}

AstRoutineId ast_add_routine(Ast* ast, SymId name) noexcept {
    if (ensure_routines(ast) != Status::Ok) return AstRoutineId{};
    U32 id = ast->routine_count++;
    ast->routine_name[id] = name;
    ast->routine_param_begin[id] = ast->param_count;
    ast->routine_param_count[id] = 0;
    ast->routine_entry[id] = id_none();
    ast->routine_result[id] = static_cast<U8>(AstType::Int);
    return ast_routine_from_idx(id);
}

static Status ensure_sprites(Ast* ast) noexcept {
    if (ast->sprite_count < ast->sprite_cap) return Status::Ok;
    U32 cap = next_cap(ast->sprite_cap);
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->sprite_name), sizeof(SymId), ast->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->sprite_param_begin), sizeof(U32), ast->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->sprite_param_count), sizeof(U32), ast->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->sprite_slot_begin), sizeof(U32), ast->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->sprite_slot_count), sizeof(U32), ast->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->sprite_entry), sizeof(U32), ast->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->sprite_class), sizeof(U32), ast->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->sprite_class_name), sizeof(SymId), ast->sprite_cap, cap) != Status::Ok) return Status::Full;
    ast->sprite_cap = cap;
    return Status::Ok;
}

AstSpriteId ast_add_sprite(Ast* ast, SymId name) noexcept {
    if (ensure_sprites(ast) != Status::Ok) return AstSpriteId{};
    U32 id = ast->sprite_count++;
    ast->sprite_name[id] = name;
    ast->sprite_param_begin[id] = ast->param_count;
    ast->sprite_param_count[id] = 0;
    ast->sprite_slot_begin[id] = ast->slot_count;
    ast->sprite_slot_count[id] = 0;
    ast->sprite_entry[id] = id_none();
    ast->sprite_class[id] = id_none();
    ast->sprite_class_name[id] = SymId{};
    return ast_sprite_from_idx(id);
}

static Status ensure_classes(Ast* ast) noexcept {
    if (ast->class_count < ast->class_cap) return Status::Ok;
    U32 cap = next_cap(ast->class_cap);
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->class_name), sizeof(SymId), ast->class_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->class_slot_count), sizeof(U32), ast->class_cap, cap) != Status::Ok) return Status::Full;
    ast->class_cap = cap;
    return Status::Ok;
}

AstClassId ast_add_class(Ast* ast, SymId name) noexcept {
    if (ensure_classes(ast) != Status::Ok) return AstClassId{};
    U32 id = ast->class_count++;
    ast->class_name[id] = name;
    ast->class_slot_count[id] = 0;
    return ast_class_from_idx(id);
}

static Status ensure_bufs(Ast* ast) noexcept {
    if (ast->buf_count < ast->buf_cap) return Status::Ok;
    U32 cap = next_cap(ast->buf_cap);
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->buf_name), sizeof(SymId), ast->buf_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->buf_bt), sizeof(U8), ast->buf_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->buf_kind), sizeof(U8), ast->buf_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->buf_size), sizeof(U32), ast->buf_cap, cap) != Status::Ok) return Status::Full;
    ast->buf_cap = cap;
    return Status::Ok;
}

AstBufId ast_add_buf(Ast* ast, SymId name) noexcept {
    if (ensure_bufs(ast) != Status::Ok) return AstBufId{};
    U32 id = ast->buf_count++;
    ast->buf_name[id] = name;
    ast->buf_bt[id] = static_cast<U8>(AstBindTime::Infer);
    ast->buf_kind[id] = static_cast<U8>(AstBufKind::Explicit);
    ast->buf_size[id] = 0;
    return ast_buf_from_idx(id);
}

AstParamId ast_add_param(Ast* ast, SymId name) noexcept {
    if (ast == nullptr) return AstParamId{};
    if (ast->param_count == ast->param_cap) {
        U32 cap = next_cap(ast->param_cap);
        if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->param_name), sizeof(SymId), ast->param_cap, cap) != Status::Ok) return AstParamId{};
        if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->param_type), sizeof(U8), ast->param_cap, cap) != Status::Ok) return AstParamId{};
        if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->param_class), sizeof(U32), ast->param_cap, cap) != Status::Ok) return AstParamId{};
        if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->param_class_name), sizeof(SymId), ast->param_cap, cap) != Status::Ok) return AstParamId{};
        if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->param_bt), sizeof(U8), ast->param_cap, cap) != Status::Ok) return AstParamId{};
        ast->param_cap = cap;
    }
    U32 id = ast->param_count;
    ast->param_name[id] = name;
    ast->param_type[id] = static_cast<U8>(AstType::Int);
    ast->param_class[id] = id_none();
    ast->param_class_name[id] = SymId{};
    ast->param_bt[id] = static_cast<U8>(AstBindTime::Infer);
    ast->param_count += 1;
    return ast_param_from_idx(id);
}

AstSlotId ast_add_slot(Ast* ast, SymId sprite, SymId var_name) noexcept {
    if (ast == nullptr) return AstSlotId{};
    if (ast->slot_count == ast->slot_cap) {
        U32 cap = next_cap(ast->slot_cap);
        if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->slot_sprite), sizeof(U32), ast->slot_cap, cap) != Status::Ok) return AstSlotId{};
        if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->slot_owner_name), sizeof(SymId), ast->slot_cap, cap) != Status::Ok) return AstSlotId{};
        if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->slot_name), sizeof(SymId), ast->slot_cap, cap) != Status::Ok) return AstSlotId{};
        if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->slot_class), sizeof(U32), ast->slot_cap, cap) != Status::Ok) return AstSlotId{};
        if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->slot_offset), sizeof(U32), ast->slot_cap, cap) != Status::Ok) return AstSlotId{};
        if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->slot_type), sizeof(U8), ast->slot_cap, cap) != Status::Ok) return AstSlotId{};
        if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->slot_bt), sizeof(U8), ast->slot_cap, cap) != Status::Ok) return AstSlotId{};
        if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->slot_init_data), sizeof(I64), ast->slot_cap, cap) != Status::Ok) return AstSlotId{};
        if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->slot_init_kind), sizeof(U8), ast->slot_cap, cap) != Status::Ok) return AstSlotId{};
        ast->slot_cap = cap;
    }
    ast->slot_sprite[ast->slot_count] = id_none();
    ast->slot_owner_name[ast->slot_count] = sprite;
    ast->slot_name[ast->slot_count] = var_name;
    ast->slot_class[ast->slot_count] = id_none();
    ast->slot_offset[ast->slot_count] = 0;
    ast->slot_type[ast->slot_count] = static_cast<U8>(AstType::Int);
    ast->slot_bt[ast->slot_count] = static_cast<U8>(AstBindTime::Infer);
    ast->slot_init_data[ast->slot_count] = 0;
    ast->slot_init_kind[ast->slot_count] = static_cast<U8>(AstValKind::Int);
    U32 id = ast->slot_count;
    ast->slot_count += 1;
    return ast_slot_from_idx(id);
}

Status ast_layout_classes(ArcState* st) noexcept {
    if (st == nullptr) return Status::BadArg;
    Ast* ast = arc_ast(st);
    if (ast == nullptr) return Status::BadArg;
    for (AstClassId c = ast_class_first(ast); !ast_class_none(c); c = ast_next_class(ast, c)) ast_set_class_slot_count(ast, c, 0);
    for (AstSlotId i = ast_slot_first(ast); !ast_slot_none(i); i = ast_next_slot(ast, i)) {
        AstSpriteId sprite = ast_slot_sprite(ast, i);
        if (!ast_sprite_live(ast, sprite)) return Status::BadArg;
        AstClassId cls = ast_sprite_class(ast, sprite);
        if (!ast_class_live(ast, cls)) return Status::BadArg;
        ast_set_slot_class(ast, i, cls);
        ast_set_slot_offset(ast, i, 1u + ast_class_slot_count(ast, cls));
        ast_set_class_slot_count(ast, cls, ast_class_slot_count(ast, cls) + 1u);
    }
    return Status::Ok;
}

AstRoutineId ast_find_routine(const Ast* ast, SymId name) noexcept {
    for (AstRoutineId i = ast_routine_first(ast); !ast_routine_none(i); i = ast_next_routine(ast, i)) {
        if (ast_routine_name(ast, i) == name) return i;
    }
    return AstRoutineId{};
}

AstSpriteId ast_find_sprite(const Ast* ast, SymId name) noexcept {
    for (AstSpriteId i = ast_sprite_first(ast); !ast_sprite_none(i); i = ast_next_sprite(ast, i)) {
        if (ast_sprite_name(ast, i) == name) return i;
    }
    return AstSpriteId{};
}

AstClassId ast_find_class(const Ast* ast, SymId name) noexcept {
    for (AstClassId i = ast_class_first(ast); !ast_class_none(i); i = ast_next_class(ast, i)) {
        if (ast_class_name(ast, i) == name) return i;
    }
    return AstClassId{};
}

AstBufId ast_find_buf(const Ast* ast, SymId name) noexcept {
    for (AstBufId i = ast_buf_first(ast); !ast_buf_none(i); i = ast_next_buf(ast, i)) {
        if (ast_buf_name(ast, i) == name) return i;
    }
    return AstBufId{};
}

AstSlotId ast_find_slot(const Ast* ast, SymId sprite_name, SymId var_name) noexcept {
    for (AstSlotId i = ast_slot_first(ast); !ast_slot_none(i); i = ast_next_slot(ast, i)) {
        if (ast_slot_name(ast, i) != var_name) continue;
        if (ast_slots_indexed(ast)) {
            AstSpriteId owner = ast_slot_sprite(ast, i);
            if (ast_sprite_live(ast, owner) && ast_sprite_name(ast, owner) == sprite_name) return i;
        } else if (sym_eq(ast_slot_owner_name(ast, i), sprite_name)) {
            return i;
        }
    }
    return AstSlotId{};
}

} // namespace pe

