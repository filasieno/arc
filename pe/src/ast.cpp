#include "pe/ast.hpp"
#include "pe/num.hpp"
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

Status ast_init(Ast* ast, Program* program) noexcept {
    if (ast == nullptr || program == nullptr) return Status::BadArg;
    mem_set(ast, 0, sizeof(Ast));
    ast->arena = program->arena;
    ast->program = program;
    return Status::Ok;
}

static Status ensure_expr(Ast* ast) noexcept {
    if (ast->expr_count < ast->expr_cap) return Status::Ok;
    U32 cap = next_cap(ast->expr_cap);
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->expr_op), 1, ast->expr_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->expr_kind), 1, ast->expr_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->expr_type), 1, ast->expr_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->expr_payload), sizeof(I64), ast->expr_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->expr_a), sizeof(U32), ast->expr_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->expr_b), sizeof(U32), ast->expr_cap, cap) != Status::Ok) return Status::Full;
    ast->expr_cap = cap;
    return Status::Ok;
}

static Status ensure_stmt(Ast* ast) noexcept {
    if (ast->stmt_count < ast->stmt_cap) return Status::Ok;
    U32 cap = next_cap(ast->stmt_cap);
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->stmt_op), 1, ast->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->stmt_dst), sizeof(U32), ast->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->stmt_a), sizeof(U32), ast->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->stmt_b), sizeof(U32), ast->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->stmt_c), sizeof(U32), ast->stmt_cap, cap) != Status::Ok) return Status::Full;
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
    if (grow_bytes(ast->arena, reinterpret_cast<Void**>(&ast->arg_pred), sizeof(U32), ast->arg_cap, cap) != Status::Ok) return Status::Full;
    ast->arg_cap = cap;
    return Status::Ok;
}

U32 ast_add_expr(Ast* ast, ExprOp op, I64 payload) noexcept {
    if (ensure_expr(ast) != Status::Ok) return kNone;
    U32 id = ast->expr_count++;
    ast->expr_op[id] = static_cast<U8>(op);
    ast->expr_payload[id] = payload;
    ast->expr_a[id] = kNone;
    ast->expr_b[id] = kNone;
    ast->expr_type[id] = static_cast<U8>(Type::Int);
    if (op == ExprOp::Bool) ast->expr_kind[id] = static_cast<U8>(ValKind::Bool);
    else if (op == ExprOp::Float) ast->expr_kind[id] = static_cast<U8>(ValKind::F64);
    else ast->expr_kind[id] = static_cast<U8>(ValKind::Int);
    if (op == ExprOp::Bool) ast->expr_type[id] = static_cast<U8>(Type::Bool);
    if (op == ExprOp::Float) ast->expr_type[id] = static_cast<U8>(Type::F64);
    return id;
}

U32 ast_add_stmt(Ast* ast, StmtOp op) noexcept {
    if (ensure_stmt(ast) != Status::Ok) return kNone;
    U32 id = ast->stmt_count++;
    ast->stmt_op[id] = static_cast<U8>(op);
    ast->stmt_dst[id] = kNone;
    ast->stmt_a[id] = kNone;
    ast->stmt_b[id] = kNone;
    ast->stmt_c[id] = kNone;
    ast->stmt_next[id] = kNone;
    ast->stmt_arg_begin[id] = 0;
    ast->stmt_arg_count[id] = 0;
    ast->stmt_type[id] = static_cast<U8>(Type::Int);
    ast->stmt_bt[id] = static_cast<U8>(BindTime::Infer);
    return id;
}

Status ast_add_arg(Ast* ast, U32 expr, U32 pred) noexcept {
    if (ensure_arg(ast) != Status::Ok) return Status::Full;
    ast->arg_expr[ast->arg_count] = expr;
    ast->arg_pred[ast->arg_count] = pred;
    ast->arg_count += 1;
    return Status::Ok;
}

static Bool expr_is_literal(const Ast* ast, U32 expr) noexcept {
    if (expr >= ast->expr_count) return false;
    U8 op = ast->expr_op[expr];
    return op == static_cast<U8>(ExprOp::Int) || op == static_cast<U8>(ExprOp::Float);
}

static Bool fit_literal(Ast* ast, U32 expr, U8 want) noexcept {
    if (!expr_is_literal(ast, expr)) return false;
    if (ast->expr_type[expr] == want && literal_fits(ast->expr_payload[expr], ast->expr_type[expr], want)) return true;
    if (!literal_fits(ast->expr_payload[expr], ast->expr_type[expr], want)) return false;
    if (type_is_float(want)) {
        Value in{ast->expr_payload[expr], ast->expr_kind[expr]};
        Value out{};
        if (!num_cast(in, want, &out)) return false;
        ast->expr_op[expr] = static_cast<U8>(ExprOp::Float);
        ast->expr_payload[expr] = out.data;
        ast->expr_kind[expr] = out.kind;
    } else {
        ast->expr_kind[expr] = type_kind(want);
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
    if (expr_is_num_tree(op) && type_is_num(want) && (!integer_tree || type_is_int(want))) {
        if (!fit_expr(ast, ast->expr_a[expr], want, depth + 1u)) return false;
        if (!fit_expr(ast, ast->expr_b[expr], want, depth + 1u)) return false;
        ast->expr_type[expr] = want;
        return true;
    }
    if ((op == static_cast<U8>(ExprOp::Neg) || op == static_cast<U8>(ExprOp::Pos) || op == static_cast<U8>(ExprOp::BitNot)) && type_is_num(want) && (op != static_cast<U8>(ExprOp::BitNot) || type_is_int(want))) {
        U32 inner = ast->expr_a[expr];
        Bool signed_min = op == static_cast<U8>(ExprOp::Neg) && (want == static_cast<U8>(Type::Int) || want == static_cast<U8>(Type::I64)) && inner < ast->expr_count && ast->expr_op[inner] == static_cast<U8>(ExprOp::Int) && ast->expr_payload[inner] < 0 && static_cast<U64>(ast->expr_payload[inner]) == 0x8000000000000000ull;
        if (!signed_min && !fit_expr(ast, inner, want, depth + 1u)) return false;
        if (signed_min) {
            ast->expr_type[inner] = want;
            ast->expr_kind[inner] = type_kind(want);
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
    return ast->expr_type[expr] == want || (want == static_cast<U8>(Type::Addr) && ast->expr_type[expr] == static_cast<U8>(Type::Frame));
}

struct NameTab {
    U32* name;
    U8* type;
    U32* cls;
    U32 count;
};

static Bool name_get(const NameTab* tab, U32 name, U8* type) noexcept {
    for (U32 i = 0; i < tab->count; ++i) {
        if (tab->name[i] == name) {
            *type = tab->type[i];
            return true;
        }
    }
    return false;
}

static Bool name_get_class(const NameTab* tab, U32 name, U32* cls) noexcept {
    for (U32 i = 0; i < tab->count; ++i) {
        if (tab->name[i] == name) {
            *cls = tab->cls[i];
            return true;
        }
    }
    return false;
}

static Bool slot_instance_ok(Ast* ast, U32 slot, U32 instance, const NameTab* tab, ParseError* error) noexcept {
    if (slot >= ast->program->slot_count) {
        ast_error(error, "unknown sprite variable");
        return false;
    }
    if (instance >= ast->expr_count || ast->expr_op[instance] != static_cast<U8>(ExprOp::Local)) {
        ast_error(error, "sprite variable must name a frame instance");
        return false;
    }
    U8 type = 0;
    U32 cls = kNone;
    U32 name = static_cast<U32>(ast->expr_payload[instance]);
    if (!name_get(tab, name, &type) || type != static_cast<U8>(Type::Frame) || !name_get_class(tab, name, &cls)) {
        ast_error(error, "sprite variable must name a frame instance");
        return false;
    }
    if (cls != ast->program->slot_class[slot]) {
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
    if (expr != kNone) stack[sp++] = expr;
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
            if (buf >= ast->program->buf_count) {
                ast_error(error, "unknown buffer");
                return Status::Parse;
            }
            ast->expr_type[at] = static_cast<U8>(Type::Buffer);
        } else if (op == static_cast<U8>(ExprOp::Local)) {
            U8 type = 0;
            if (!name_get(tab, static_cast<U32>(ast->expr_payload[at]), &type)) {
                ast_error(error, "unresolved name");
                return Status::Parse;
            }
            ast->expr_type[at] = type;
        } else if (op == static_cast<U8>(ExprOp::Slot)) {
            U32 slot = static_cast<U32>(ast->expr_payload[at]);
            if (!slot_instance_ok(ast, slot, ast->expr_a[at], tab, error)) return Status::Parse;
            ast->expr_type[at] = ast->program->slot_type[slot];
        } else if (expr_is_unary(op)) {
            U8 a = ast->expr_type[ast->expr_a[at]];
            if (op == static_cast<U8>(ExprOp::Not)) {
                if (a != static_cast<U8>(Type::Bool)) { ast_error(error, "logical operand must be bool"); return Status::Parse; }
                ast->expr_type[at] = static_cast<U8>(Type::Bool);
            } else if (op == static_cast<U8>(ExprOp::BitNot)) {
                if (!type_is_int(a)) { ast_error(error, "bitwise operand must be integer"); return Status::Parse; }
                ast->expr_type[at] = a;
            } else {
                if (!type_is_num(a)) { ast_error(error, "arithmetic operand must be numeric"); return Status::Parse; }
                ast->expr_type[at] = a;
            }
        } else if (op == static_cast<U8>(ExprOp::Select)) {
            U32 other = static_cast<U32>(ast->expr_payload[at]);
            if (ast->expr_a[at] >= ast->expr_count || ast->expr_type[ast->expr_a[at]] != static_cast<U8>(Type::Bool)) {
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
            Bool ident_addr = from == want && (from == static_cast<U8>(Type::Addr) || from == static_cast<U8>(Type::Frame));
            Bool from_ok = type_is_num(from) || from == static_cast<U8>(Type::Bool) || ident_addr;
            Bool want_ok = type_is_num(want) || want == static_cast<U8>(Type::Bool) || ident_addr;
            if (!from_ok || !want_ok) {
                ast_error(error, "cast types are incompatible");
                return Status::Parse;
            }
            if (expr_is_literal(ast, ast->expr_a[at]) || ast->expr_op[ast->expr_a[at]] == static_cast<U8>(ExprOp::Bool)) {
                Value in{ast->expr_payload[ast->expr_a[at]], ast->expr_kind[ast->expr_a[at]]};
                Value out{};
                if (num_convert(in, want, &out)) {
                    ast->expr_op[at] = want == static_cast<U8>(Type::Bool) ? static_cast<U8>(ExprOp::Bool) : (type_is_float(want) ? static_cast<U8>(ExprOp::Float) : static_cast<U8>(ExprOp::Int));
                    ast->expr_payload[at] = out.data;
                    ast->expr_kind[at] = out.kind;
                    ast->expr_a[at] = kNone;
                }
            }
            ast->expr_type[at] = want;
        } else if (expr_is_sizeof(op)) {
            if (ast->expr_a[at] < ast->expr_count) ast->expr_payload[at] = static_cast<I64>(type_size(ast->expr_type[ast->expr_a[at]]));
            ast->expr_type[at] = static_cast<U8>(Type::Int);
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
                if (a != static_cast<U8>(Type::Bool) || b != static_cast<U8>(Type::Bool)) { ast_error(error, "logical operands must be bool"); return Status::Parse; }
                ast->expr_type[at] = static_cast<U8>(Type::Bool);
                continue;
            }
            Bool integer_only = op == static_cast<U8>(ExprOp::Mod) || op == static_cast<U8>(ExprOp::Shl) || op == static_cast<U8>(ExprOp::Shr) || op == static_cast<U8>(ExprOp::BitAnd) || op == static_cast<U8>(ExprOp::BitXor) || op == static_cast<U8>(ExprOp::BitOr);
            Bool compare = op == static_cast<U8>(ExprOp::Lt) || op == static_cast<U8>(ExprOp::Gt) || op == static_cast<U8>(ExprOp::Le) || op == static_cast<U8>(ExprOp::Ge);
            if (integer_only && (!type_is_int(a) || !type_is_int(b))) { ast_error(error, "integer operands required"); return Status::Parse; }
            if ((compare || !integer_only) && op != static_cast<U8>(ExprOp::Eq) && op != static_cast<U8>(ExprOp::Ne) && (!type_is_num(a) || !type_is_num(b))) {
                ast_error(error, "arithmetic operands must be numeric");
                return Status::Parse;
            }
            U8 want = a;
            if (!expr_is_literal(ast, left) && (type_is_num(a) || a == b) && fit_expr(ast, right, a, 0)) want = a;
            else if (!expr_is_literal(ast, right) && (type_is_num(b) || a == b) && fit_expr(ast, left, b, 0)) want = b;
            else if (a == b && type_is_num(a)) want = a;
            else if (fit_expr(ast, left, a, 0) && fit_expr(ast, right, a, 0)) want = a;
            else {
                ast_error(error, (op == static_cast<U8>(ExprOp::Eq) || op == static_cast<U8>(ExprOp::Ne)) ? "equality operands must have the same primitive type" : "arithmetic operands must have the same numeric type");
                return Status::Parse;
            }
            ast->expr_type[at] = (compare || op == static_cast<U8>(ExprOp::Eq) || op == static_cast<U8>(ExprOp::Ne)) ? static_cast<U8>(Type::Bool) : want;
        }
    }
    return Status::Ok;
}

static U32 unit_stmt_end(const Ast* ast, U32 entry) noexcept {
    U32 end = ast->stmt_count;
    Program* program = ast->program;
    for (U32 r = 0; r < program->routine_count; ++r) {
        U32 other = ast->routine_entry[r];
        if (other != kNone && other > entry && other < end) end = other;
    }
    for (U32 s = 0; s < program->sprite_count; ++s) {
        U32 other = ast->sprite_entry[s];
        if (other != kNone && other > entry && other < end) end = other;
    }
    return end;
}

static Bool find_label(const Ast* ast, U32 entry, U32 name) noexcept {
    if (entry == kNone) return false;
    U32 end = unit_stmt_end(ast, entry);
    for (U32 i = entry; i < end; ++i) {
        if (ast->stmt_op[i] == static_cast<U8>(StmtOp::Label) && ast->stmt_dst[i] == name) return true;
    }
    return false;
}

static U32 find_label_stmt(const Ast* ast, U32 entry, U32 name) noexcept {
    if (entry == kNone) return kNone;
    U32 end = unit_stmt_end(ast, entry);
    for (U32 i = entry; i < end; ++i) {
        if (ast->stmt_op[i] == static_cast<U8>(StmtOp::Label) && ast->stmt_dst[i] == name) return i;
    }
    return kNone;
}

static Bool push_stmt(U32* stack, U32* sp, U32 cap, U8* seen, U32 stmt, U32 stmt_count) noexcept {
    if (stmt >= stmt_count || seen[stmt]) return true;
    if (*sp >= cap) return false;
    seen[stmt] = 1;
    stack[(*sp)++] = stmt;
    return true;
}

Status ast_typecheck(Ast* ast, ParseError* error) noexcept {
    if (ast == nullptr || ast->program == nullptr) return Status::BadArg;
    Program* program = ast->program;
    for (U32 unit = 0; unit < program->routine_count + program->sprite_count; ++unit) {
        Bool sprite = unit >= program->routine_count;
        U32 id = sprite ? unit - program->routine_count : unit;
        U32 entry = sprite ? ast->sprite_entry[id] : ast->routine_entry[id];
        U8 result = sprite ? static_cast<U8>(Type::Int) : program->routine_result[id];
        NameTab tab{};
        tab.name = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * (ast->stmt_count + program->param_count + 1u), 4));
        tab.type = static_cast<U8*>(arena_alloc(ast->arena, ast->stmt_count + program->param_count + 1u, 1));
        tab.cls = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * (ast->stmt_count + program->param_count + 1u), 4));
        if (tab.name == nullptr || tab.type == nullptr || tab.cls == nullptr) return Status::Full;
        U32 param_begin = sprite ? program->sprite_param_begin[id] : program->routine_param_begin[id];
        U32 param_count = sprite ? program->sprite_param_count[id] : program->routine_param_count[id];
        for (U32 p = 0; p < param_count; ++p) {
            tab.name[tab.count] = program->param_name[param_begin + p];
            tab.type[tab.count] = program->param_type[param_begin + p];
            tab.cls[tab.count] = program->param_type[param_begin + p] == static_cast<U8>(Type::Frame) ? program->param_class[param_begin + p] : kNone;
            tab.count += 1;
        }
        U32 walk_cap = ast->stmt_count + 1u;
        U8* unit_seen = static_cast<U8*>(arena_alloc(ast->arena, walk_cap, 1));
        U32* unit_stack = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * walk_cap, 4));
        if (unit_seen == nullptr || unit_stack == nullptr) return Status::Full;
        mem_set(unit_seen, 0, ast->stmt_count);
        U32 unit_sp = 0;
        if (entry != kNone) {
            unit_seen[entry] = 1;
            unit_stack[unit_sp++] = entry;
        }
        while (unit_sp != 0) {
            U32 s = unit_stack[--unit_sp];
            if (s >= ast->stmt_count) continue;
            U8 sop = ast->stmt_op[s];
            if (ast->stmt_dst[s] != kNone && sop != static_cast<U8>(StmtOp::Label) && sop != static_cast<U8>(StmtOp::Store)) {
                tab.name[tab.count] = ast->stmt_dst[s];
                tab.type[tab.count] = ast->stmt_type[s];
                tab.cls[tab.count] = kNone;
                if (ast->stmt_type[s] == static_cast<U8>(Type::Frame) && ast->stmt_c[s] != kNone) {
                    U32 cls = program_find_class(program, ast->stmt_c[s]);
                    tab.cls[tab.count] = cls == kNone ? ast->stmt_c[s] : cls;
                }
                tab.count += 1;
            }
            if (sop == static_cast<U8>(StmtOp::If)) {
                if (!push_stmt(unit_stack, &unit_sp, walk_cap, unit_seen, ast->stmt_b[s], ast->stmt_count)) return Status::Full;
                if (!push_stmt(unit_stack, &unit_sp, walk_cap, unit_seen, ast->stmt_c[s], ast->stmt_count)) return Status::Full;
            } else if (sop == static_cast<U8>(StmtOp::Jmp)) {
                if (!push_stmt(unit_stack, &unit_sp, walk_cap, unit_seen, find_label_stmt(ast, entry, ast->stmt_a[s]), ast->stmt_count)) return Status::Full;
            } else if (sop == static_cast<U8>(StmtOp::Br)) {
                if (!push_stmt(unit_stack, &unit_sp, walk_cap, unit_seen, find_label_stmt(ast, entry, ast->stmt_b[s]), ast->stmt_count)) return Status::Full;
                if (!push_stmt(unit_stack, &unit_sp, walk_cap, unit_seen, find_label_stmt(ast, entry, ast->stmt_c[s]), ast->stmt_count)) return Status::Full;
            }
            if (ast->stmt_next[s] != kNone && !push_stmt(unit_stack, &unit_sp, walk_cap, unit_seen, ast->stmt_next[s], ast->stmt_count)) return Status::Full;
        }
        U32* stack = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * walk_cap, 4));
        U8* seen = static_cast<U8*>(arena_alloc(ast->arena, walk_cap, 1));
        if (stack == nullptr || seen == nullptr) return Status::Full;
        mem_set(seen, 0, ast->stmt_count);
        U32 sp = 0;
        if (entry != kNone) {
            seen[entry] = 1;
            stack[sp++] = entry;
        }
        while (sp != 0) {
            U32 pc = stack[--sp];
            if (pc >= ast->stmt_count) continue;
            U8 op = ast->stmt_op[pc];
            if (op == static_cast<U8>(StmtOp::Let) || op == static_cast<U8>(StmtOp::Store) || op == static_cast<U8>(StmtOp::Halt) || op == static_cast<U8>(StmtOp::Return) || op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br) || op == static_cast<U8>(StmtOp::TailFrame) || op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufRealloc)) {
                Status typed = type_expr(ast, ast->stmt_a[pc], &tab, error);
                if (typed != Status::Ok) return typed;
            }
            if (op == static_cast<U8>(StmtOp::Load) || op == static_cast<U8>(StmtOp::AddrStore) || op == static_cast<U8>(StmtOp::Store)) {
                Status typed = type_expr(ast, ast->stmt_a[pc], &tab, error);
                if (typed != Status::Ok) return typed;
                typed = type_expr(ast, ast->stmt_b[pc], &tab, error);
                if (typed != Status::Ok) return typed;
            }
            if (op == static_cast<U8>(StmtOp::AddrStore)) {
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
            if (op == static_cast<U8>(StmtOp::Let)) {
                if (ast->stmt_a[pc] < ast->expr_count && ast->expr_op[ast->stmt_a[pc]] == static_cast<U8>(ExprOp::Buf)) {
                    ast_error(error, "buffer handle cannot be captured");
                    return Status::Parse;
                }
                if (!fit_expr(ast, ast->stmt_a[pc], ast->stmt_type[pc], 0)) {
                    ast_error(error, "local initializer does not match its type");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(StmtOp::Store)) {
                U32 slot = ast->stmt_dst[pc];
                if (slot >= program->slot_count || !fit_expr(ast, ast->stmt_a[pc], program->slot_type[slot], 0)) {
                    ast_error(error, "store type does not match the variable");
                    return Status::Parse;
                }
                if (!slot_instance_ok(ast, slot, ast->stmt_b[pc], &tab, error)) return Status::Parse;
            } else if (op == static_cast<U8>(StmtOp::Return) || op == static_cast<U8>(StmtOp::Halt)) {
                if (ast->stmt_a[pc] < ast->expr_count && ast->expr_op[ast->stmt_a[pc]] == static_cast<U8>(ExprOp::Buf)) {
                    ast_error(error, "buffer handle cannot be captured");
                    return Status::Parse;
                }
                if (op == static_cast<U8>(StmtOp::Return) && !fit_expr(ast, ast->stmt_a[pc], result, 0)) {
                    ast_error(error, "return type does not match the routine");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(StmtOp::Call)) {
                if (program_find_sprite(program, ast->stmt_c[pc]) != kNone) {
                    ast_error(error, "sprite calls must use tail");
                    return Status::Parse;
                }
                U32 routine = program_find_routine(program, ast->stmt_c[pc]);
                if (routine == kNone || ast->stmt_arg_count[pc] != program->routine_param_count[routine]) {
                    ast_error(error, "routine call does not match its arguments");
                    return Status::Parse;
                }
                for (U32 a = 0; a < ast->stmt_arg_count[pc]; ++a) {
                    U8 want = program->param_type[program->routine_param_begin[routine] + a];
                    if (!fit_expr(ast, ast->arg_expr[ast->stmt_arg_begin[pc] + a], want, 0)) {
                        ast_error(error, "argument type does not match");
                        return Status::Parse;
                    }
                }
                if (ast->stmt_type[pc] != program->routine_result[routine]) {
                    ast_error(error, "routine result does not match the local type");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(StmtOp::Phi)) {
                for (U32 a = 0; a < ast->stmt_arg_count[pc]; ++a) {
                    if (!fit_expr(ast, ast->arg_expr[ast->stmt_arg_begin[pc] + a], ast->stmt_type[pc], 0)) {
                        ast_error(error, "phi argument type does not match");
                        return Status::Parse;
                    }
                }
            } else if (op == static_cast<U8>(StmtOp::Tail)) {
                U32 callee = program_find_sprite(program, ast->stmt_c[pc]);
                if (callee == kNone) {
                    U8 target = 0;
                    if (!name_get(&tab, ast->stmt_c[pc], &target) || target != static_cast<U8>(Type::Frame)) {
                        ast_error(error, "sprite call does not match its arguments");
                        return Status::Parse;
                    }
                } else if (ast->stmt_arg_count[pc] != program->sprite_param_count[callee]) {
                    ast_error(error, "sprite call does not match its arguments");
                    return Status::Parse;
                } else {
                    for (U32 a = 0; a < ast->stmt_arg_count[pc]; ++a) {
                        U8 want = program->param_type[program->sprite_param_begin[callee] + a];
                        if (!fit_expr(ast, ast->arg_expr[ast->stmt_arg_begin[pc] + a], want, 0)) {
                            ast_error(error, "argument type does not match");
                            return Status::Parse;
                        }
                    }
                }
            } else if (op == static_cast<U8>(StmtOp::Load) || op == static_cast<U8>(StmtOp::AddrStore)) {
                U8 addr = ast->expr_type[ast->stmt_a[pc]];
                if (addr != static_cast<U8>(Type::Addr) && addr != static_cast<U8>(Type::Frame) && addr != static_cast<U8>(Type::Buffer)) {
                    ast_error(error, "memory address must be addr, frame, or buffer");
                    return Status::Parse;
                }
                if (!fit_expr(ast, ast->stmt_b[pc], static_cast<U8>(Type::Int), 0)) {
                    ast_error(error, "memory offset must be int");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufRealloc)) {
                if (ast->stmt_c[pc] >= program->buf_count) {
                    ast_error(error, "unknown buffer");
                    return Status::Parse;
                }
                if (!fit_expr(ast, ast->stmt_a[pc], static_cast<U8>(Type::Int), 0)) {
                    ast_error(error, "buffer size must be int");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(StmtOp::BufFree)) {
                if (ast->stmt_c[pc] >= program->buf_count) {
                    ast_error(error, "unknown buffer");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(StmtOp::TailFrame)) {
                if (ast->stmt_a[pc] >= ast->expr_count || ast->expr_type[ast->stmt_a[pc]] != static_cast<U8>(Type::Frame)) {
                    ast_error(error, "tail target must be a frame instance");
                    return Status::Parse;
                }
                if (ast->stmt_arg_count[pc] == 0 || ast->expr_type[ast->arg_expr[ast->stmt_arg_begin[pc]]] != static_cast<U8>(Type::Frame)) {
                    ast_error(error, "sprite call must pass a frame instance");
                    return Status::Parse;
                }
            } else if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
                if (ast->expr_type[ast->stmt_a[pc]] != static_cast<U8>(Type::Bool)) {
                    ast_error(error, "condition must be bool");
                    return Status::Parse;
                }
            }
            if (op == static_cast<U8>(StmtOp::Jmp) && !find_label(ast, entry, ast->stmt_a[pc])) {
                ast_error(error, "unknown jump label");
                return Status::Parse;
            }
            if (op == static_cast<U8>(StmtOp::Br)) {
                if (!find_label(ast, entry, ast->stmt_b[pc]) || !find_label(ast, entry, ast->stmt_c[pc])) {
                    ast_error(error, "unknown branch label");
                    return Status::Parse;
                }
            }
            if (op == static_cast<U8>(StmtOp::If)) {
                if (!push_stmt(stack, &sp, walk_cap, seen, ast->stmt_b[pc], ast->stmt_count)) return Status::Full;
                if (!push_stmt(stack, &sp, walk_cap, seen, ast->stmt_c[pc], ast->stmt_count)) return Status::Full;
            } else if (op == static_cast<U8>(StmtOp::Jmp)) {
                if (!push_stmt(stack, &sp, walk_cap, seen, find_label_stmt(ast, entry, ast->stmt_a[pc]), ast->stmt_count)) return Status::Full;
            } else if (op == static_cast<U8>(StmtOp::Br)) {
                if (!push_stmt(stack, &sp, walk_cap, seen, find_label_stmt(ast, entry, ast->stmt_b[pc]), ast->stmt_count)) return Status::Full;
                if (!push_stmt(stack, &sp, walk_cap, seen, find_label_stmt(ast, entry, ast->stmt_c[pc]), ast->stmt_count)) return Status::Full;
            }
            if (ast->stmt_next[pc] != kNone && !push_stmt(stack, &sp, walk_cap, seen, ast->stmt_next[pc], ast->stmt_count)) return Status::Full;
        }
    }
    for (U32 lit = 0; lit < ast->expr_count; ++lit) {
        if (ast->expr_op[lit] != static_cast<U8>(ExprOp::Int)) continue;
        U8 type = ast->expr_type[lit];
        if ((type != static_cast<U8>(Type::Int) && type != static_cast<U8>(Type::I64)) || ast->expr_payload[lit] >= 0) continue;
        Bool used = false;
        Bool allowed = false;
        for (U32 parent = 0; parent < ast->expr_count; ++parent) {
            if (ast->expr_a[parent] == lit || ast->expr_b[parent] == lit || (ast->expr_op[parent] == static_cast<U8>(ExprOp::Select) && static_cast<U32>(ast->expr_payload[parent]) == lit)) used = true;
            if (ast->expr_a[parent] != lit) continue;
            U8 pop = ast->expr_op[parent];
            U8 ptype = ast->expr_type[parent];
            if (pop == static_cast<U8>(ExprOp::Neg) && (ptype == static_cast<U8>(Type::Int) || ptype == static_cast<U8>(Type::I64)) && static_cast<U64>(ast->expr_payload[lit]) == 0x8000000000000000ull) allowed = true;
            if (pop == static_cast<U8>(ExprOp::Cast) && type_is_uint(ptype) && literal_fits(ast->expr_payload[lit], type, ptype)) allowed = true;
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

static U32 fresh_named(Program* program, Char a, Char b, U32* seq) noexcept {
    for (;;) {
        Char buf[16];
        buf[0] = '$';
        buf[1] = a;
        buf[2] = b;
        U32 n = (*seq)++;
        U32 p = 3;
        Char tmp[12];
        U32 t = 0;
        if (n == 0) tmp[t++] = '0';
        while (n != 0) {
            tmp[t++] = static_cast<Char>('0' + (n % 10u));
            n /= 10u;
        }
        while (t != 0) buf[p++] = tmp[--t];
        U32 mark = program->name_count;
        U32 id = program_intern(program, buf, p);
        if (id != kNone && id >= mark) return id;
    }
}

static U32 fresh_tmp(Program* program, U32* seq) noexcept { return fresh_named(program, 't', 'm', seq); }

static U32 fresh_label(Program* program, U32* seq) noexcept { return fresh_named(program, 'L', 'b', seq); }

static Void chain_append(Program* program, U32* head, U32* tail, U32 stmt) noexcept {
    if (stmt == kNone) return;
    if (*head == kNone) *head = stmt;
    else program->stmt_next[*tail] = stmt;
    *tail = stmt;
}

static U32 lower_expr(Ast* ast, Program* program, U32 expr, U32* head, U32* tail, U32* seq) noexcept {
    U32* stack = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * (ast->expr_count + 1u), 4));
    U32* atom = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * (ast->expr_count + 1u), 4));
    U8* seen = static_cast<U8*>(arena_alloc(ast->arena, ast->expr_count + 1u, 1));
    if (stack == nullptr || atom == nullptr || seen == nullptr) return kNone;
    mem_set(seen, 0, ast->expr_count);
    U32 sp = 0;
    stack[sp++] = expr;
    while (sp != 0) {
        U32 at = stack[sp - 1u];
        U8 op = ast->expr_op[at];
        Bool short_circuit = op == static_cast<U8>(ExprOp::Select) || op == static_cast<U8>(ExprOp::LogAnd) || op == static_cast<U8>(ExprOp::LogOr);
        Bool compound = expr_is_bin(op) || expr_is_unary(op) || expr_is_cast(op) || expr_is_sizeof(op) || expr_is_comma(op) || op == static_cast<U8>(ExprOp::Select);
        if (compound && seen[at] == 0) {
            seen[at] = 1;
            if (short_circuit) {
                if (ast->expr_a[at] < ast->expr_count) stack[sp++] = ast->expr_a[at];
                continue;
            }
            if (ast->expr_b[at] < ast->expr_count) stack[sp++] = ast->expr_b[at];
            if (ast->expr_a[at] < ast->expr_count) stack[sp++] = ast->expr_a[at];
            continue;
        }
        --sp;
        if (!compound) {
            if (op == static_cast<U8>(ExprOp::Int)) {
                atom[at] = program_add_atom(program, AtomOp::Int, ast->expr_payload[at]);
                program_set_atom_kind(program, atom[at], ast->expr_kind[at]);
            } else if (op == static_cast<U8>(ExprOp::Float)) {
                atom[at] = program_add_atom(program, AtomOp::Float, ast->expr_payload[at]);
                program_set_atom_kind(program, atom[at], ast->expr_kind[at]);
            } else if (op == static_cast<U8>(ExprOp::Bool)) {
                atom[at] = program_add_atom(program, AtomOp::Bool, ast->expr_payload[at]);
            } else if (op == static_cast<U8>(ExprOp::Slot)) {
                atom[at] = program_add_atom(program, AtomOp::Slot, ast->expr_payload[at]);
                if (ast->expr_a[at] < ast->expr_count && ast->expr_op[ast->expr_a[at]] == static_cast<U8>(ExprOp::Local)) {
                    program_set_atom_frame(program, atom[at], static_cast<U32>(ast->expr_payload[ast->expr_a[at]]));
                }
            } else if (op == static_cast<U8>(ExprOp::Buf)) {
                atom[at] = program_add_atom(program, AtomOp::Buf, ast->expr_payload[at]);
            } else {
                atom[at] = program_add_atom(program, AtomOp::Local, ast->expr_payload[at]);
            }
            continue;
        }
        StmtOp stmt_op = StmtOp::Add;
        if (op == static_cast<U8>(ExprOp::Sub)) stmt_op = StmtOp::Sub;
        else if (op == static_cast<U8>(ExprOp::Mul)) stmt_op = StmtOp::Mul;
        else if (op == static_cast<U8>(ExprOp::Div)) stmt_op = StmtOp::Div;
        else if (op == static_cast<U8>(ExprOp::Mod)) stmt_op = StmtOp::Mod;
        else if (op == static_cast<U8>(ExprOp::Eq)) stmt_op = StmtOp::Eq;
        else if (op == static_cast<U8>(ExprOp::Ne)) stmt_op = StmtOp::Ne;
        else if (op == static_cast<U8>(ExprOp::Lt)) stmt_op = StmtOp::Lt;
        else if (op == static_cast<U8>(ExprOp::Gt)) stmt_op = StmtOp::Gt;
        else if (op == static_cast<U8>(ExprOp::Le)) stmt_op = StmtOp::Le;
        else if (op == static_cast<U8>(ExprOp::Ge)) stmt_op = StmtOp::Ge;
        else if (op == static_cast<U8>(ExprOp::Shl)) stmt_op = StmtOp::Shl;
        else if (op == static_cast<U8>(ExprOp::Shr)) stmt_op = StmtOp::Shr;
        else if (op == static_cast<U8>(ExprOp::BitAnd)) stmt_op = StmtOp::BitAnd;
        else if (op == static_cast<U8>(ExprOp::BitXor)) stmt_op = StmtOp::BitXor;
        else if (op == static_cast<U8>(ExprOp::BitOr)) stmt_op = StmtOp::BitOr;
        else if (op == static_cast<U8>(ExprOp::LogAnd)) stmt_op = StmtOp::LogAnd;
        else if (op == static_cast<U8>(ExprOp::LogOr)) stmt_op = StmtOp::LogOr;
        else if (op == static_cast<U8>(ExprOp::Neg)) stmt_op = StmtOp::Neg;
        else if (op == static_cast<U8>(ExprOp::Not)) stmt_op = StmtOp::Not;
        else if (op == static_cast<U8>(ExprOp::BitNot)) stmt_op = StmtOp::BitNot;
        else if (op == static_cast<U8>(ExprOp::Pos)) stmt_op = StmtOp::Pos;
        else if (op == static_cast<U8>(ExprOp::Select)) stmt_op = StmtOp::Select;
        else if (op == static_cast<U8>(ExprOp::Cast)) stmt_op = StmtOp::Cast;
        else if (op == static_cast<U8>(ExprOp::Sizeof)) stmt_op = StmtOp::Sizeof;
        else if (op == static_cast<U8>(ExprOp::Comma)) stmt_op = StmtOp::Comma;
        if (op == static_cast<U8>(ExprOp::Sizeof) && ast->expr_a[at] >= ast->expr_count) {
            atom[at] = program_add_atom(program, AtomOp::Int, ast->expr_payload[at]);
            program_set_atom_kind(program, atom[at], static_cast<U8>(ValKind::Int));
            continue;
        }
        if (short_circuit) {
            U32 yes_lab = fresh_label(program, seq);
            U32 no_lab = fresh_label(program, seq);
            U32 yes_exit = fresh_label(program, seq);
            U32 no_exit = fresh_label(program, seq);
            U32 join_lab = fresh_label(program, seq);
            U32 br = program_add_stmt(program, StmtOp::Br);
            program->stmt_a[br] = atom[ast->expr_a[at]];
            if (program_set_br(program, br, yes_lab, no_lab) != Status::Ok) return kNone;
            chain_append(program, head, tail, br);

            U32 yes_stmt = program_add_stmt(program, StmtOp::Label);
            program->stmt_dst[yes_stmt] = yes_lab;
            chain_append(program, head, tail, yes_stmt);
            U32 yes_atom = kNone;
            if (op == static_cast<U8>(ExprOp::Select)) {
                yes_atom = lower_expr(ast, program, ast->expr_b[at], head, tail, seq);
            } else if (op == static_cast<U8>(ExprOp::LogAnd)) {
                yes_atom = lower_expr(ast, program, ast->expr_b[at], head, tail, seq);
            } else {
                yes_atom = program_add_atom(program, AtomOp::Bool, 1);
            }
            U32 yes_jmp_exit = program_add_stmt(program, StmtOp::Jmp);
            program->stmt_a[yes_jmp_exit] = yes_exit;
            chain_append(program, head, tail, yes_jmp_exit);
            U32 yes_exit_stmt = program_add_stmt(program, StmtOp::Label);
            program->stmt_dst[yes_exit_stmt] = yes_exit;
            chain_append(program, head, tail, yes_exit_stmt);
            U32 yes_jmp_join = program_add_stmt(program, StmtOp::Jmp);
            program->stmt_a[yes_jmp_join] = join_lab;
            chain_append(program, head, tail, yes_jmp_join);

            U32 no_stmt = program_add_stmt(program, StmtOp::Label);
            program->stmt_dst[no_stmt] = no_lab;
            chain_append(program, head, tail, no_stmt);
            U32 no_atom = kNone;
            if (op == static_cast<U8>(ExprOp::Select)) {
                no_atom = lower_expr(ast, program, static_cast<U32>(ast->expr_payload[at]), head, tail, seq);
            } else if (op == static_cast<U8>(ExprOp::LogOr)) {
                no_atom = lower_expr(ast, program, ast->expr_b[at], head, tail, seq);
            } else {
                no_atom = program_add_atom(program, AtomOp::Bool, 0);
            }
            U32 no_jmp_exit = program_add_stmt(program, StmtOp::Jmp);
            program->stmt_a[no_jmp_exit] = no_exit;
            chain_append(program, head, tail, no_jmp_exit);
            U32 no_exit_stmt = program_add_stmt(program, StmtOp::Label);
            program->stmt_dst[no_exit_stmt] = no_exit;
            chain_append(program, head, tail, no_exit_stmt);
            U32 no_jmp_join = program_add_stmt(program, StmtOp::Jmp);
            program->stmt_a[no_jmp_join] = join_lab;
            chain_append(program, head, tail, no_jmp_join);

            U32 join_stmt = program_add_stmt(program, StmtOp::Label);
            program->stmt_dst[join_stmt] = join_lab;
            chain_append(program, head, tail, join_stmt);
            U32 tmp = fresh_tmp(program, seq);
            U32 phi = program_add_stmt(program, StmtOp::Phi);
            program->stmt_dst[phi] = tmp;
            program->stmt_type[phi] = ast->expr_type[at];
            program->stmt_arg_begin[phi] = program->arg_count;
            program_add_phi_arg(program, yes_atom, yes_exit);
            program_add_phi_arg(program, no_atom, no_exit);
            program->stmt_arg_count[phi] = 2;
            chain_append(program, head, tail, phi);
            atom[at] = program_add_atom(program, AtomOp::Local, static_cast<I64>(tmp));
            continue;
        }
        U32 tmp = fresh_tmp(program, seq);
        U32 st = program_add_stmt(program, stmt_op);
        program->stmt_dst[st] = tmp;
        if (ast->expr_a[at] < ast->expr_count) program->stmt_a[st] = atom[ast->expr_a[at]];
        if (ast->expr_b[at] < ast->expr_count) program->stmt_b[st] = atom[ast->expr_b[at]];
        if (op == static_cast<U8>(ExprOp::Select)) program->stmt_c[st] = atom[static_cast<U32>(ast->expr_payload[at])];
        if (op == static_cast<U8>(ExprOp::Sizeof)) program->stmt_c[st] = static_cast<U32>(ast->expr_payload[at]);
        program->stmt_type[st] = ast->expr_type[at];
        chain_append(program, head, tail, st);
        atom[at] = program_add_atom(program, AtomOp::Local, static_cast<I64>(tmp));
    }
    return atom[expr];
}

Status ast_lower(Ast* ast, Program* program, ParseError* error) noexcept {
    if (ast == nullptr || program == nullptr) return Status::BadArg;
    U32* map = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * (ast->stmt_count + 1u), 4));
    U32* body = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * (ast->stmt_count + 1u), 4));
    if (map == nullptr || body == nullptr) return Status::Full;
    U32 seq = 0;
    for (U32 i = 0; i < ast->stmt_count; ++i) {
        U32 head = kNone;
        U32 tail = kNone;
        U8 op = ast->stmt_op[i];
        U32 st = program_add_stmt(program, static_cast<StmtOp>(op));
        if (st == kNone) return Status::Full;
        map[i] = st;
        body[i] = st;
        program->stmt_dst[st] = ast->stmt_dst[i];
        program->stmt_type[st] = ast->stmt_type[i];
        program->stmt_bt[st] = ast->stmt_bt[i];
        program->stmt_flags[st] = demand_flags(ast->stmt_bt[i]);
        program->stmt_c[st] = ast->stmt_c[i];
        if (op == static_cast<U8>(StmtOp::Let) || op == static_cast<U8>(StmtOp::Store) || op == static_cast<U8>(StmtOp::Halt) || op == static_cast<U8>(StmtOp::Return) || op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br) || op == static_cast<U8>(StmtOp::TailFrame) || op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufRealloc)) {
            program->stmt_a[st] = lower_expr(ast, program, ast->stmt_a[i], &head, &tail, &seq);
        } else if (op == static_cast<U8>(StmtOp::Jmp)) {
            program->stmt_a[st] = ast->stmt_a[i];
        }
        if (op == static_cast<U8>(StmtOp::Store)) program->stmt_b[st] = lower_expr(ast, program, ast->stmt_b[i], &head, &tail, &seq);
        if (op == static_cast<U8>(StmtOp::Load) || op == static_cast<U8>(StmtOp::AddrStore)) {
            program->stmt_a[st] = lower_expr(ast, program, ast->stmt_a[i], &head, &tail, &seq);
            program->stmt_b[st] = lower_expr(ast, program, ast->stmt_b[i], &head, &tail, &seq);
        }
        if (op == static_cast<U8>(StmtOp::AddrStore)) program->stmt_c[st] = lower_expr(ast, program, ast->stmt_c[i], &head, &tail, &seq);
        if (op == static_cast<U8>(StmtOp::Call) || op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame) || op == static_cast<U8>(StmtOp::Phi)) {
            program->stmt_arg_begin[st] = program->arg_count;
            for (U32 a = 0; a < ast->stmt_arg_count[i]; ++a) {
                U32 atom = lower_expr(ast, program, ast->arg_expr[ast->stmt_arg_begin[i] + a], &head, &tail, &seq);
                if (op == static_cast<U8>(StmtOp::Phi)) program_add_phi_arg(program, atom, ast->arg_pred[ast->stmt_arg_begin[i] + a]);
                else program_add_arg(program, atom);
            }
            program->stmt_arg_count[st] = ast->stmt_arg_count[i];
        }
        if (head != kNone) {
            program->stmt_next[tail] = st;
            map[i] = head;
        }
        (void)error;
    }
    for (U32 i = 0; i < ast->stmt_count; ++i) {
        U32 st = body[i];
        if (ast->stmt_next[i] != kNone) program->stmt_next[st] = map[ast->stmt_next[i]];
        if (ast->stmt_op[i] == static_cast<U8>(StmtOp::If)) {
            if (ast->stmt_b[i] >= ast->stmt_count || ast->stmt_c[i] >= ast->stmt_count) return Status::Parse;
            program->stmt_b[st] = map[ast->stmt_b[i]];
            program->stmt_c[st] = map[ast->stmt_c[i]];
        } else if (ast->stmt_op[i] == static_cast<U8>(StmtOp::Br)) {
            if (program_set_br(program, st, ast->stmt_b[i], ast->stmt_c[i]) != Status::Ok) return Status::Full;
        } else if (ast->stmt_op[i] == static_cast<U8>(StmtOp::Jmp)) {
            program->stmt_b[st] = ast->stmt_b[i];
            program->stmt_c[st] = ast->stmt_c[i];
        }
    }
    for (U32 r = 0; r < program->routine_count; ++r) program->routine_entry[r] = ast->routine_entry[r] == kNone ? kNone : map[ast->routine_entry[r]];
    for (U32 s = 0; s < program->sprite_count; ++s) program->sprite_entry[s] = ast->sprite_entry[s] == kNone ? kNone : map[ast->sprite_entry[s]];
    return Status::Ok;
}

} // namespace pe
