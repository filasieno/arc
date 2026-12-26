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
    if (!ast_expr_none(id)) ast->expr_name[AstStore::expr(id)] = name;
    return id;
}

AstExprId ast_add_expr(Ast* ast, ExprOp op, I64 payload) noexcept {
    if (ensure_expr(ast) != Status::Ok) return AstExprId{};
    U32 id = ast->expr_count++;
    ast->expr_op[id] = static_cast<U8>(op);
    ast->expr_payload[id] = payload;
    ast->expr_name[id] = SymId{0xffffffffu};
    ast->expr_a[id] = id_none();
    ast->expr_b[id] = id_none();
    ast->expr_type[id] = static_cast<U8>(AstType::Int);
    if (op == ExprOp::Bool) ast->expr_kind[id] = static_cast<U8>(AstValKind::Bool);
    else if (op == ExprOp::Float) ast->expr_kind[id] = static_cast<U8>(AstValKind::F64);
    else ast->expr_kind[id] = static_cast<U8>(AstValKind::Int);
    if (op == ExprOp::Bool) ast->expr_type[id] = static_cast<U8>(AstType::Bool);
    if (op == ExprOp::Float) ast->expr_type[id] = static_cast<U8>(AstType::F64);
    return AstStore::make_expr(id);
}

AstStmtId ast_add_stmt(Ast* ast, AstStmtOp op) noexcept {
    if (ensure_stmt(ast) != Status::Ok) return AstStmtId{};
    U32 id = ast->stmt_count++;
    ast->stmt_op[id] = static_cast<U8>(op);
    ast->stmt_dst[id] = SymId{0xffffffffu};
    ast->stmt_slot[id] = id_none();
    ast->stmt_a[id] = id_none();
    ast->stmt_b[id] = id_none();
    ast->stmt_c[id] = id_none();
    ast->stmt_sym[id] = SymId{0xffffffffu};
    ast->stmt_next[id] = id_none();
    ast->stmt_arg_begin[id] = 0;
    ast->stmt_arg_count[id] = 0;
    ast->stmt_type[id] = static_cast<U8>(AstType::Int);
    ast->stmt_bt[id] = static_cast<U8>(AstBindTime::Infer);
    return AstStore::make_stmt(id);
}

AstArgId ast_add_arg(Ast* ast, AstExprId expr, SymId pred) noexcept {
    if (ast == nullptr || ensure_arg(ast) != Status::Ok) return AstArgId{};
    U32 id = ast->arg_count;
    ast->arg_expr[id] = AstStore::expr(expr);
    ast->arg_pred[id] = pred;
    ast->arg_count += 1;
    return AstStore::make_arg(id);
}

static Bool expr_is_literal(const Ast* ast, U32 expr) noexcept {
    if (expr >= ast->expr_count) return false;
    U8 op = ast->expr_op[expr];
    return op == static_cast<U8>(ExprOp::Int) || op == static_cast<U8>(ExprOp::Float);
}

static Bool fit_literal(Ast* ast, U32 expr, U8 want) noexcept {
    if (!expr_is_literal(ast, expr)) return false;
    if (ast->expr_type[expr] == want && ast_literal_fits(ast->expr_payload[expr], ast->expr_type[expr], want)) return true;
    if (!ast_literal_fits(ast->expr_payload[expr], ast->expr_type[expr], want)) return false;
    if (ast_type_is_float(want)) {
        AstValue in{ast->expr_payload[expr], ast->expr_kind[expr]};
        AstValue out{};
        if (!ast_num_cast(in, want, &out)) return false;
        ast->expr_op[expr] = static_cast<U8>(ExprOp::Float);
        ast->expr_payload[expr] = out.data;
        ast->expr_kind[expr] = out.kind;
    } else {
        ast->expr_kind[expr] = ast_type_kind(want);
    }
    ast->expr_type[expr] = want;
    return true;
}

static Bool expr_is_num_tree(U8 op) noexcept {
    return op == static_cast<U8>(ExprOp::Add) || op == static_cast<U8>(ExprOp::Sub) || op == static_cast<U8>(ExprOp::Mul) || op == static_cast<U8>(ExprOp::Div) || op == static_cast<U8>(ExprOp::Mod) || op == static_cast<U8>(ExprOp::Shl) || op == static_cast<U8>(ExprOp::Shr) || op == static_cast<U8>(ExprOp::BitAnd) || op == static_cast<U8>(ExprOp::BitXor) || op == static_cast<U8>(ExprOp::BitOr);
}

static Bool fit_expr(Ast* ast, U32 expr, U8 want, U32 depth) noexcept {
    if (expr >= ast->expr_count || depth > ast->expr_count) return false;
    if (expr_is_literal(ast, expr)) return fit_literal(ast, expr, want);
    U8 op = ast->expr_op[expr];
    Bool integer_tree = op == static_cast<U8>(ExprOp::Mod) || op == static_cast<U8>(ExprOp::Shl) || op == static_cast<U8>(ExprOp::Shr) || op == static_cast<U8>(ExprOp::BitAnd) || op == static_cast<U8>(ExprOp::BitXor) || op == static_cast<U8>(ExprOp::BitOr);
    if (expr_is_num_tree(op) && ast_type_is_num(want) && (!integer_tree || ast_type_is_int(want))) {
        if (!fit_expr(ast, ast->expr_a[expr], want, depth + 1u)) return false;
        if (!fit_expr(ast, ast->expr_b[expr], want, depth + 1u)) return false;
        ast->expr_type[expr] = want;
        return true;
    }
    if ((op == static_cast<U8>(ExprOp::Neg) || op == static_cast<U8>(ExprOp::Pos) || op == static_cast<U8>(ExprOp::BitNot)) && ast_type_is_num(want) && (op != static_cast<U8>(ExprOp::BitNot) || ast_type_is_int(want))) {
        U32 inner = ast->expr_a[expr];
        Bool signed_min = op == static_cast<U8>(ExprOp::Neg) && (want == static_cast<U8>(AstType::Int) || want == static_cast<U8>(AstType::I64)) && inner < ast->expr_count && ast->expr_op[inner] == static_cast<U8>(ExprOp::Int) && ast->expr_payload[inner] < 0 && static_cast<U64>(ast->expr_payload[inner]) == 0x8000000000000000ull;
        if (!signed_min && !fit_expr(ast, inner, want, depth + 1u)) return false;
        if (signed_min) {
            ast->expr_type[inner] = want;
            ast->expr_kind[inner] = ast_type_kind(want);
        }
        ast->expr_type[expr] = want;
        return true;
    }
    if (op == static_cast<U8>(ExprOp::Select)) {
        U32 other = static_cast<U32>(ast->expr_payload[expr]);
        if (!fit_expr(ast, ast->expr_b[expr], want, depth + 1u)) return false;
        if (!fit_expr(ast, other, want, depth + 1u)) return false;
        ast->expr_type[expr] = want;
        return true;
    }
    if (op == static_cast<U8>(ExprOp::Comma)) return fit_expr(ast, ast->expr_b[expr], want, depth + 1u);
    return ast->expr_type[expr] == want || (want == static_cast<U8>(AstType::Addr) && ast->expr_type[expr] == static_cast<U8>(AstType::Frame));
}

struct NameTab {
    SymId* name;
    U8* type;
    U32* cls;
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

static Bool name_get_class(const NameTab* tab, SymId name, U32* cls) noexcept {
    for (U32 i = 0; i < tab->count; ++i) {
        if (sym_eq(tab->name[i], name)) {
            *cls = tab->cls[i];
            return true;
        }
    }
    return false;
}

static Bool slot_instance_ok(Ast* ast, U32 slot, U32 instance, const NameTab* tab, ParseError* error) noexcept {
    if (slot >= ast->slot_count) {
        ast_error(error, "unknown sprite variable");
        return false;
    }
    if (instance >= ast->expr_count || ast->expr_op[instance] != static_cast<U8>(ExprOp::Local)) {
        ast_error(error, "sprite variable must name a frame instance");
        return false;
    }
    U8 type = 0;
    U32 cls = id_none();
    SymId name = ast->expr_name[instance];
    if (!name_get(tab, name, &type) || type != static_cast<U8>(AstType::Frame) || !name_get_class(tab, name, &cls)) {
        ast_error(error, "sprite variable must name a frame instance");
        return false;
    }
    if (cls != ast->slot_class[slot]) {
        ast_error(error, "frame instance class does not match the sprite variable");
        return false;
    }
    return true;
}

static Status type_expr(Ast* ast, U32 expr, const NameTab* tab, ParseError* error) noexcept {
    U32* stack = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * (ast->expr_count + 1u), 4));
    U8* seen = static_cast<U8*>(arena_alloc(ast->arena, ast->expr_count + 1u, 1));
    if (stack == nullptr || seen == nullptr) return Status::Full;
    mem_set(seen, 0, ast->expr_count);
    U32 sp = 0;
    if (expr != id_none()) stack[sp++] = expr;
    while (sp != 0) {
        U32 at = stack[sp - 1u];
        if (at >= ast->expr_count) {
            ast_error(error, "unknown value");
            return Status::Parse;
        }
        U8 op = ast->expr_op[at];
        if ((expr_is_bin(op) || expr_is_unary(op) || expr_is_cast(op) || expr_is_sizeof(op) || expr_is_comma(op) || op == static_cast<U8>(ExprOp::Select) || op == static_cast<U8>(ExprOp::Slot)) && seen[at] == 0) {
            seen[at] = 1;
            if (ast->expr_a[at] < ast->expr_count) stack[sp++] = ast->expr_a[at];
            if (ast->expr_b[at] < ast->expr_count) stack[sp++] = ast->expr_b[at];
            if (op == static_cast<U8>(ExprOp::Select) && static_cast<U32>(ast->expr_payload[at]) < ast->expr_count) stack[sp++] = static_cast<U32>(ast->expr_payload[at]);
            continue;
        }
        --sp;
        if (op == static_cast<U8>(ExprOp::Buf)) {
            U32 buf = static_cast<U32>(ast->expr_payload[at]);
            if (buf >= ast->buf_count) {
                ast_error(error, "unknown buffer");
                return Status::Parse;
            }
            ast->expr_type[at] = static_cast<U8>(AstType::Buffer);
        } else if (op == static_cast<U8>(ExprOp::Local)) {
            U8 type = 0;
            if (!name_get(tab, ast->expr_name[at], &type)) {
                ast_error(error, "unresolved name");
                return Status::Parse;
            }
            ast->expr_type[at] = type;
        } else if (op == static_cast<U8>(ExprOp::Slot)) {
            U32 slot = static_cast<U32>(ast->expr_payload[at]);
            if (!slot_instance_ok(ast, slot, ast->expr_a[at], tab, error)) return Status::Parse;
            ast->expr_type[at] = ast->slot_type[slot];
        } else if (expr_is_unary(op)) {
            U8 a = ast->expr_type[ast->expr_a[at]];
            if (op == static_cast<U8>(ExprOp::Not)) {
                if (a != static_cast<U8>(AstType::Bool)) { ast_error(error, "logical operand must be bool"); return Status::Parse; }
                ast->expr_type[at] = static_cast<U8>(AstType::Bool);
            } else if (op == static_cast<U8>(ExprOp::BitNot)) {
                if (!ast_type_is_int(a)) { ast_error(error, "bitwise operand must be integer"); return Status::Parse; }
                ast->expr_type[at] = a;
            } else {
                if (!ast_type_is_num(a)) { ast_error(error, "arithmetic operand must be numeric"); return Status::Parse; }
                ast->expr_type[at] = a;
            }
        } else if (op == static_cast<U8>(ExprOp::Select)) {
            U32 other = static_cast<U32>(ast->expr_payload[at]);
            if (ast->expr_a[at] >= ast->expr_count || ast->expr_type[ast->expr_a[at]] != static_cast<U8>(AstType::Bool)) {
                ast_error(error, "conditional expression types do not match");
                return Status::Parse;
            }
            U8 yes = ast->expr_type[ast->expr_b[at]];
            U8 no = other < ast->expr_count ? ast->expr_type[other] : yes;
            U8 want = yes;
            if (yes != no) {
                if (fit_expr(ast, other, yes, 0)) want = yes;
                else if (fit_expr(ast, ast->expr_b[at], no, 0)) want = no;
                else {
                    ast_error(error, "conditional expression types do not match");
                    return Status::Parse;
                }
            }
            ast->expr_type[at] = want;
        } else if (expr_is_cast(op)) {
            if (ast->expr_a[at] >= ast->expr_count) {
                ast_error(error, "cast operand is missing");
                return Status::Parse;
            }
            U8 from = ast->expr_type[ast->expr_a[at]];
            U8 want = static_cast<U8>(ast->expr_payload[at]);
            Bool ident_addr = from == want && (from == static_cast<U8>(AstType::Addr) || from == static_cast<U8>(AstType::Frame));
            Bool from_ok = ast_type_is_num(from) || from == static_cast<U8>(AstType::Bool) || ident_addr;
            Bool want_ok = ast_type_is_num(want) || want == static_cast<U8>(AstType::Bool) || ident_addr;
            if (!from_ok || !want_ok) {
                ast_error(error, "cast types are incompatible");
                return Status::Parse;
            }
            if (expr_is_literal(ast, ast->expr_a[at]) || ast->expr_op[ast->expr_a[at]] == static_cast<U8>(ExprOp::Bool)) {
                AstValue in{ast->expr_payload[ast->expr_a[at]], ast->expr_kind[ast->expr_a[at]]};
                AstValue out{};
                if (ast_num_convert(in, want, &out)) {
                    ast->expr_op[at] = want == static_cast<U8>(AstType::Bool) ? static_cast<U8>(ExprOp::Bool) : (ast_type_is_float(want) ? static_cast<U8>(ExprOp::Float) : static_cast<U8>(ExprOp::Int));
                    ast->expr_payload[at] = out.data;
                    ast->expr_kind[at] = out.kind;
                    ast->expr_a[at] = id_none();
                }
            }
            ast->expr_type[at] = want;
        } else if (expr_is_sizeof(op)) {
            if (ast->expr_a[at] < ast->expr_count) ast->expr_payload[at] = static_cast<I64>(ast_type_size(ast->expr_type[ast->expr_a[at]]));
            ast->expr_type[at] = static_cast<U8>(AstType::Int);
        } else if (expr_is_comma(op)) {
            if (ast->expr_b[at] >= ast->expr_count) {
                ast_error(error, "comma operand is missing");
                return Status::Parse;
            }
            ast->expr_type[at] = ast->expr_type[ast->expr_b[at]];
        } else if (expr_is_bin(op)) {
            U32 left = ast->expr_a[at];
            U32 right = ast->expr_b[at];
            U8 a = ast->expr_type[left];
            U8 b = ast->expr_type[right];
            if (op == static_cast<U8>(ExprOp::LogAnd) || op == static_cast<U8>(ExprOp::LogOr)) {
                if (a != static_cast<U8>(AstType::Bool) || b != static_cast<U8>(AstType::Bool)) { ast_error(error, "logical operands must be bool"); return Status::Parse; }
                ast->expr_type[at] = static_cast<U8>(AstType::Bool);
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
            ast->expr_type[at] = (compare || op == static_cast<U8>(ExprOp::Eq) || op == static_cast<U8>(ExprOp::Ne)) ? static_cast<U8>(AstType::Bool) : want;
        }
    }
    return Status::Ok;
}

static U32 unit_stmt_end(const Ast* ast, U32 entry) noexcept {
    U32 end = ast->stmt_count;
    
    for (U32 r = 0; r < ast->routine_count; ++r) {
        U32 other = ast->routine_entry[r];
        if (other != id_none() && other > entry && other < end) end = other;
    }
    for (U32 s = 0; s < ast->sprite_count; ++s) {
        U32 other = ast->sprite_entry[s];
        if (other != id_none() && other > entry && other < end) end = other;
    }
    return end;
}

static Bool find_label(const Ast* ast, U32 entry, SymId name) noexcept {
    if (entry == id_none()) return false;
    U32 end = unit_stmt_end(ast, entry);
    for (U32 i = entry; i < end; ++i) {
        if (ast->stmt_op[i] == static_cast<U8>(AstStmtOp::Label) && sym_eq(ast->stmt_dst[i], name)) return true;
    }
    return false;
}

static U32 find_label_stmt(const Ast* ast, U32 entry, SymId name) noexcept {
    if (entry == id_none()) return id_none();
    U32 end = unit_stmt_end(ast, entry);
    for (U32 i = entry; i < end; ++i) {
        if (ast->stmt_op[i] == static_cast<U8>(AstStmtOp::Label) && sym_eq(ast->stmt_dst[i], name)) return i;
    }
    return id_none();
}

static Bool push_stmt(U32* stack, U32* sp, U32 cap, U8* seen, U32 stmt, U32 stmt_count) noexcept {
    if (stmt >= stmt_count || seen[stmt]) return true;
    if (*sp >= cap) return false;
    seen[stmt] = 1;
    stack[(*sp)++] = stmt;
    return true;
}

Status ast_typecheck(ArcState* st, ParseError* error) noexcept {
    if (st == nullptr) return Status::BadArg;
    Ast* ast = &st->ast;
    if (ast->syms == nullptr) return Status::BadArg;
    
    for (U32 unit = 0; unit < ast->routine_count + ast->sprite_count; ++unit) {
        Bool sprite = unit >= ast->routine_count;
        U32 id = sprite ? unit - ast->routine_count : unit;
        U32 entry = sprite ? ast->sprite_entry[id] : ast->routine_entry[id];
        U8 result = sprite ? static_cast<U8>(AstType::Int) : ast->routine_result[id];
        NameTab tab{};
        tab.name = static_cast<SymId*>(arena_alloc(ast->arena, sizeof(SymId) * (ast->stmt_count + ast->param_count + 1u), 4));
        tab.type = static_cast<U8*>(arena_alloc(ast->arena, ast->stmt_count + ast->param_count + 1u, 1));
        tab.cls = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * (ast->stmt_count + ast->param_count + 1u), 4));
        if (tab.name == nullptr || tab.type == nullptr || tab.cls == nullptr) return Status::Full;
        U32 param_begin = sprite ? ast->sprite_param_begin[id] : ast->routine_param_begin[id];
        U32 param_count = sprite ? ast->sprite_param_count[id] : ast->routine_param_count[id];
        for (U32 p = 0; p < param_count; ++p) {
            tab.name[tab.count] = ast->param_name[param_begin + p];
            tab.type[tab.count] = ast->param_type[param_begin + p];
            tab.cls[tab.count] = ast->param_type[param_begin + p] == static_cast<U8>(AstType::Frame) ? ast->param_class[param_begin + p] : id_none();
            tab.count += 1;
        }
        U32 walk_cap = ast->stmt_count + 1u;
        U8* unit_seen = static_cast<U8*>(arena_alloc(ast->arena, walk_cap, 1));
        U32* unit_stack = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * walk_cap, 4));
        if (unit_seen == nullptr || unit_stack == nullptr) return Status::Full;
        mem_set(unit_seen, 0, ast->stmt_count);
        U32 unit_sp = 0;
        if (entry != id_none()) {
            unit_seen[entry] = 1;
            unit_stack[unit_sp++] = entry;
        }
        while (unit_sp != 0) {
            U32 s = unit_stack[--unit_sp];
            if (s >= ast->stmt_count) continue;
            U8 sop = ast->stmt_op[s];
            if (!sym_none(ast->stmt_dst[s]) && sop != static_cast<U8>(AstStmtOp::Label) && sop != static_cast<U8>(AstStmtOp::Store)) {
                tab.name[tab.count] = ast->stmt_dst[s];
                tab.type[tab.count] = ast->stmt_type[s];
                tab.cls[tab.count] = id_none();
                if (ast->stmt_type[s] == static_cast<U8>(AstType::Frame) && !sym_none(ast->stmt_sym[s])) {
                    AstClassId cls = ast_find_class(ast, ast->stmt_sym[s]);
                    if (!ast_class_none(cls)) tab.cls[tab.count] = AstStore::cls(cls);
                }
                tab.count += 1;
            }
            if (sop == static_cast<U8>(AstStmtOp::If)) {
                if (!push_stmt(unit_stack, &unit_sp, walk_cap, unit_seen, ast->stmt_b[s], ast->stmt_count)) return Status::Full;
                if (!push_stmt(unit_stack, &unit_sp, walk_cap, unit_seen, ast->stmt_c[s], ast->stmt_count)) return Status::Full;
            } else if (sop == static_cast<U8>(AstStmtOp::Jmp)) {
                if (!push_stmt(unit_stack, &unit_sp, walk_cap, unit_seen, find_label_stmt(ast, entry, ast->stmt_sym[s]), ast->stmt_count)) return Status::Full;
            } else if (sop == static_cast<U8>(AstStmtOp::Br)) {
                if (!push_stmt(unit_stack, &unit_sp, walk_cap, unit_seen, find_label_stmt(ast, entry, ast->stmt_sym[s]), ast->stmt_count)) return Status::Full;
                if (!push_stmt(unit_stack, &unit_sp, walk_cap, unit_seen, find_label_stmt(ast, entry, ast->stmt_dst[s]), ast->stmt_count)) return Status::Full;
            }
            if (ast->stmt_next[s] != id_none() && !push_stmt(unit_stack, &unit_sp, walk_cap, unit_seen, ast->stmt_next[s], ast->stmt_count)) return Status::Full;
        }
        U32* stack = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * walk_cap, 4));
        U8* seen = static_cast<U8*>(arena_alloc(ast->arena, walk_cap, 1));
        if (stack == nullptr || seen == nullptr) return Status::Full;
        mem_set(seen, 0, ast->stmt_count);
        U32 sp = 0;
        if (entry != id_none()) {
            seen[entry] = 1;
            stack[sp++] = entry;
        }
        while (sp != 0) {
            U32 pc = stack[--sp];
            if (pc >= ast->stmt_count) continue;
            U8 op = ast->stmt_op[pc];
            if (op == static_cast<U8>(AstStmtOp::Let) || op == static_cast<U8>(AstStmtOp::Store) || op == static_cast<U8>(AstStmtOp::Halt) || op == static_cast<U8>(AstStmtOp::Return) || op == static_cast<U8>(AstStmtOp::If) || op == static_cast<U8>(AstStmtOp::Br) || op == static_cast<U8>(AstStmtOp::TailFrame) || op == static_cast<U8>(AstStmtOp::BufAlloc) || op == static_cast<U8>(AstStmtOp::BufRealloc)) {
                Status typed = type_expr(ast, ast->stmt_a[pc], &tab, error);
                if (typed != Status::Ok) return typed;
            }
            if (op == static_cast<U8>(AstStmtOp::Load) || op == static_cast<U8>(AstStmtOp::AddrStore) || op == static_cast<U8>(AstStmtOp::Store)) {
                Status typed = type_expr(ast, ast->stmt_a[pc], &tab, error);
                if (typed != Status::Ok) return typed;
                typed = type_expr(ast, ast->stmt_b[pc], &tab, error);
                if (typed != Status::Ok) return typed;
            }
            if (op == static_cast<U8>(AstStmtOp::AddrStore)) {
                Status typed = type_expr(ast, ast->stmt_c[pc], &tab, error);
                if (typed != Status::Ok) return typed;
                if (ast->stmt_c[pc] < ast->expr_count && ast->expr_op[ast->stmt_c[pc]] == static_cast<U8>(ExprOp::Buf)) {
                    ast_error(error, "buffer handle cannot be stored");
                    return Status::Parse;
                }
            }
            for (U32 a = 0; a < ast->stmt_arg_count[pc]; ++a) {
                Status typed = type_expr(ast, ast->arg_expr[ast->stmt_arg_begin[pc] + a], &tab, error);
                if (typed != Status::Ok) return typed;
            }
            if (op == static_cast<U8>(AstStmtOp::Let)) {
                if (ast->stmt_a[pc] < ast->expr_count && ast->expr_op[ast->stmt_a[pc]] == static_cast<U8>(ExprOp::Buf)) {
                    ast_error(error, "buffer handle cannot be captured");
                    return Status::Parse;
                }
                if (!fit_expr(ast, ast->stmt_a[pc], ast->stmt_type[pc], 0)) {
                    ast_error(error, "local initializer does not match its type");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::Store)) {
                U32 slot = ast->stmt_slot[pc];
                if (slot >= ast->slot_count || !fit_expr(ast, ast->stmt_a[pc], ast->slot_type[slot], 0)) {
                    ast_error(error, "store type does not match the variable");
                    return Status::Parse;
                }
                if (!slot_instance_ok(ast, slot, ast->stmt_b[pc], &tab, error)) return Status::Parse;
            } else if (op == static_cast<U8>(AstStmtOp::Return) || op == static_cast<U8>(AstStmtOp::Halt)) {
                if (ast->stmt_a[pc] < ast->expr_count && ast->expr_op[ast->stmt_a[pc]] == static_cast<U8>(ExprOp::Buf)) {
                    ast_error(error, "buffer handle cannot be captured");
                    return Status::Parse;
                }
                if (op == static_cast<U8>(AstStmtOp::Return) && !fit_expr(ast, ast->stmt_a[pc], result, 0)) {
                    ast_error(error, "return type does not match the routine");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::Call)) {
                if (!ast_sprite_none(ast_find_sprite(ast, ast->stmt_sym[pc]))) {
                    ast_error(error, "sprite calls must use tail");
                    return Status::Parse;
                }
                AstRoutineId routine = ast_find_routine(ast, ast->stmt_sym[pc]);
                if (ast_routine_none(routine) || ast->stmt_arg_count[pc] != ast->routine_param_count[AstStore::routine(routine)]) {
                    ast_error(error, "routine call does not match its arguments");
                    return Status::Parse;
                }
                for (U32 a = 0; a < ast->stmt_arg_count[pc]; ++a) {
                    U8 want = ast->param_type[ast->routine_param_begin[AstStore::routine(routine)] + a];
                    if (!fit_expr(ast, ast->arg_expr[ast->stmt_arg_begin[pc] + a], want, 0)) {
                        ast_error(error, "argument type does not match");
                        return Status::Parse;
                    }
                }
                if (ast->stmt_type[pc] != ast->routine_result[AstStore::routine(routine)]) {
                    ast_error(error, "routine result does not match the local type");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::Phi)) {
                for (U32 a = 0; a < ast->stmt_arg_count[pc]; ++a) {
                    if (!fit_expr(ast, ast->arg_expr[ast->stmt_arg_begin[pc] + a], ast->stmt_type[pc], 0)) {
                        ast_error(error, "phi argument type does not match");
                        return Status::Parse;
                    }
                }
            } else if (op == static_cast<U8>(AstStmtOp::Tail)) {
                AstSpriteId callee = ast_find_sprite(ast, ast->stmt_sym[pc]);
                if (ast_sprite_none(callee)) {
                    U8 target = 0;
                    if (!name_get(&tab, ast->stmt_sym[pc], &target) || target != static_cast<U8>(AstType::Frame)) {
                        ast_error(error, "sprite call does not match its arguments");
                        return Status::Parse;
                    }
                } else if (ast->stmt_arg_count[pc] != ast->sprite_param_count[AstStore::sprite(callee)]) {
                    ast_error(error, "sprite call does not match its arguments");
                    return Status::Parse;
                } else {
                    for (U32 a = 0; a < ast->stmt_arg_count[pc]; ++a) {
                        U8 want = ast->param_type[ast->sprite_param_begin[AstStore::sprite(callee)] + a];
                        if (!fit_expr(ast, ast->arg_expr[ast->stmt_arg_begin[pc] + a], want, 0)) {
                            ast_error(error, "argument type does not match");
                            return Status::Parse;
                        }
                    }
                }
            } else if (op == static_cast<U8>(AstStmtOp::Load) || op == static_cast<U8>(AstStmtOp::AddrStore)) {
                U8 addr = ast->expr_type[ast->stmt_a[pc]];
                if (addr != static_cast<U8>(AstType::Addr) && addr != static_cast<U8>(AstType::Frame) && addr != static_cast<U8>(AstType::Buffer)) {
                    ast_error(error, "memory address must be addr, frame, or buffer");
                    return Status::Parse;
                }
                if (!fit_expr(ast, ast->stmt_b[pc], static_cast<U8>(AstType::Int), 0)) {
                    ast_error(error, "memory offset must be int");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::BufAlloc) || op == static_cast<U8>(AstStmtOp::BufRealloc)) {
                if (ast->stmt_c[pc] >= ast->buf_count) {
                    ast_error(error, "unknown buffer");
                    return Status::Parse;
                }
                if (!fit_expr(ast, ast->stmt_a[pc], static_cast<U8>(AstType::Int), 0)) {
                    ast_error(error, "buffer size must be int");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::BufFree)) {
                if (ast->stmt_c[pc] >= ast->buf_count) {
                    ast_error(error, "unknown buffer");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::TailFrame)) {
                if (ast->stmt_a[pc] >= ast->expr_count || ast->expr_type[ast->stmt_a[pc]] != static_cast<U8>(AstType::Frame)) {
                    ast_error(error, "tail target must be a frame instance");
                    return Status::Parse;
                }
                if (ast->stmt_arg_count[pc] == 0 || ast->expr_type[ast->arg_expr[ast->stmt_arg_begin[pc]]] != static_cast<U8>(AstType::Frame)) {
                    ast_error(error, "sprite call must pass a frame instance");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(AstStmtOp::If) || op == static_cast<U8>(AstStmtOp::Br)) {
                if (ast->expr_type[ast->stmt_a[pc]] != static_cast<U8>(AstType::Bool)) {
                    ast_error(error, "condition must be bool");
                    return Status::Parse;
                }
            }
            if (op == static_cast<U8>(AstStmtOp::Jmp) && !find_label(ast, entry, ast->stmt_sym[pc])) {
                ast_error(error, "unknown jump label");
                return Status::Parse;
            }
            if (op == static_cast<U8>(AstStmtOp::Br)) {
                if (!find_label(ast, entry, ast->stmt_sym[pc]) || !find_label(ast, entry, ast->stmt_dst[pc])) {
                    ast_error(error, "unknown branch label");
                    return Status::Parse;
                }
            }
            if (op == static_cast<U8>(AstStmtOp::If)) {
                if (!push_stmt(stack, &sp, walk_cap, seen, ast->stmt_b[pc], ast->stmt_count)) return Status::Full;
                if (!push_stmt(stack, &sp, walk_cap, seen, ast->stmt_c[pc], ast->stmt_count)) return Status::Full;
            } else if (op == static_cast<U8>(AstStmtOp::Jmp)) {
                if (!push_stmt(stack, &sp, walk_cap, seen, find_label_stmt(ast, entry, ast->stmt_sym[pc]), ast->stmt_count)) return Status::Full;
            } else if (op == static_cast<U8>(AstStmtOp::Br)) {
                if (!push_stmt(stack, &sp, walk_cap, seen, find_label_stmt(ast, entry, ast->stmt_sym[pc]), ast->stmt_count)) return Status::Full;
                if (!push_stmt(stack, &sp, walk_cap, seen, find_label_stmt(ast, entry, ast->stmt_dst[pc]), ast->stmt_count)) return Status::Full;
            }
            if (ast->stmt_next[pc] != id_none() && !push_stmt(stack, &sp, walk_cap, seen, ast->stmt_next[pc], ast->stmt_count)) return Status::Full;
        }
    }
    for (U32 lit = 0; lit < ast->expr_count; ++lit) {
        if (ast->expr_op[lit] != static_cast<U8>(ExprOp::Int)) continue;
        U8 type = ast->expr_type[lit];
        if ((type != static_cast<U8>(AstType::Int) && type != static_cast<U8>(AstType::I64)) || ast->expr_payload[lit] >= 0) continue;
        Bool used = false;
        Bool allowed = false;
        for (U32 parent = 0; parent < ast->expr_count; ++parent) {
            if (ast->expr_a[parent] == lit || ast->expr_b[parent] == lit || (ast->expr_op[parent] == static_cast<U8>(ExprOp::Select) && static_cast<U32>(ast->expr_payload[parent]) == lit)) used = true;
            if (ast->expr_a[parent] != lit) continue;
            U8 pop = ast->expr_op[parent];
            U8 ptype = ast->expr_type[parent];
            if (pop == static_cast<U8>(ExprOp::Neg) && (ptype == static_cast<U8>(AstType::Int) || ptype == static_cast<U8>(AstType::I64)) && static_cast<U64>(ast->expr_payload[lit]) == 0x8000000000000000ull) allowed = true;
            if (pop == static_cast<U8>(ExprOp::Cast) && ast_type_is_uint(ptype) && ast_literal_fits(ast->expr_payload[lit], type, ptype)) allowed = true;
        }
        for (U32 s = 0; s < ast->stmt_count; ++s) {
            if (ast->stmt_a[s] == lit || ast->stmt_b[s] == lit || ast->stmt_c[s] == lit) used = true;
            for (U32 a = 0; a < ast->stmt_arg_count[s]; ++a) {
                if (ast->arg_expr[ast->stmt_arg_begin[s] + a] == lit) used = true;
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
    return AstStore::make_routine(id);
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
    ast->sprite_class_name[id] = SymId{0xffffffffu};
    return AstStore::make_sprite(id);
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
    return AstStore::make_class(id);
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
    return AstStore::make_buf(id);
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
    ast->param_class_name[id] = SymId{0xffffffffu};
    ast->param_bt[id] = static_cast<U8>(AstBindTime::Infer);
    ast->param_count += 1;
    return AstStore::make_param(id);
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
    return AstStore::make_slot(id);
}

Status ast_layout_classes(Ast* ast) noexcept {
    if (ast == nullptr) return Status::BadArg;
    for (U32 c = 0; c < ast->class_count; ++c) ast->class_slot_count[c] = 0;
    for (U32 i = 0; i < ast->slot_count; ++i) {
        U32 sprite = ast->slot_sprite[i];
        if (sprite >= ast->sprite_count) return Status::BadArg;
        U32 cls = ast->sprite_class[sprite];
        if (cls >= ast->class_count) return Status::BadArg;
        ast->slot_class[i] = cls;
        ast->slot_offset[i] = 1u + ast->class_slot_count[cls];
        ast->class_slot_count[cls] += 1;
    }
    return Status::Ok;
}

AstRoutineId ast_find_routine(const Ast* ast, SymId name) noexcept {
    for (U32 i = 0; i < ast->routine_count; ++i) {
        if (ast->routine_name[i] == name) return AstStore::make_routine(i);
    }
    return AstRoutineId{};
}

AstSpriteId ast_find_sprite(const Ast* ast, SymId name) noexcept {
    for (U32 i = 0; i < ast->sprite_count; ++i) {
        if (ast->sprite_name[i] == name) return AstStore::make_sprite(i);
    }
    return AstSpriteId{};
}

AstClassId ast_find_class(const Ast* ast, SymId name) noexcept {
    for (U32 i = 0; i < ast->class_count; ++i) {
        if (ast->class_name[i] == name) return AstStore::make_class(i);
    }
    return AstClassId{};
}

AstBufId ast_find_buf(const Ast* ast, SymId name) noexcept {
    for (U32 i = 0; i < ast->buf_count; ++i) {
        if (ast->buf_name[i] == name) return AstStore::make_buf(i);
    }
    return AstBufId{};
}

AstSlotId ast_find_slot(const Ast* ast, SymId sprite_name, SymId var_name) noexcept {
    for (U32 i = 0; i < ast->slot_count; ++i) {
        if (ast->slot_name[i] != var_name) continue;
        U32 owner = ast->slot_sprite[i];
        if (ast->slots_indexed) {
            if (owner < ast->sprite_count && ast->sprite_name[owner] == sprite_name) return AstStore::make_slot(i);
        } else if (sym_eq(ast->slot_owner_name[i], sprite_name)) {
            return AstStore::make_slot(i);
        }
    }
    return AstSlotId{};
}

} // namespace pe

