#include "pe/api.hpp"
#include "pe/ir_gen.hpp"
#include "pe/num.hpp"
#include "pe/sym.hpp"

namespace pe {

static StmtOp ir_stmt_op(U8 ast_op) noexcept {
    if (ast_op == static_cast<U8>(AstStmtOp::Let)) return StmtOp::Let;
    if (ast_op == static_cast<U8>(AstStmtOp::Add)) return StmtOp::Add;
    if (ast_op == static_cast<U8>(AstStmtOp::Sub)) return StmtOp::Sub;
    if (ast_op == static_cast<U8>(AstStmtOp::Mul)) return StmtOp::Mul;
    if (ast_op == static_cast<U8>(AstStmtOp::Eq)) return StmtOp::Eq;
    if (ast_op == static_cast<U8>(AstStmtOp::Lt)) return StmtOp::Lt;
    if (ast_op == static_cast<U8>(AstStmtOp::Store)) return StmtOp::Store;
    if (ast_op == static_cast<U8>(AstStmtOp::If)) return StmtOp::If;
    if (ast_op == static_cast<U8>(AstStmtOp::Call)) return StmtOp::Call;
    if (ast_op == static_cast<U8>(AstStmtOp::Tail)) return StmtOp::Tail;
    if (ast_op == static_cast<U8>(AstStmtOp::Return)) return StmtOp::Return;
    if (ast_op == static_cast<U8>(AstStmtOp::Halt)) return StmtOp::Halt;
    if (ast_op == static_cast<U8>(AstStmtOp::Frame)) return StmtOp::Frame;
    if (ast_op == static_cast<U8>(AstStmtOp::TailFrame)) return StmtOp::TailFrame;
    if (ast_op == static_cast<U8>(AstStmtOp::Alloc)) return StmtOp::Alloc;
    if (ast_op == static_cast<U8>(AstStmtOp::Label)) return StmtOp::Label;
    if (ast_op == static_cast<U8>(AstStmtOp::Jmp)) return StmtOp::Jmp;
    if (ast_op == static_cast<U8>(AstStmtOp::Br)) return StmtOp::Br;
    if (ast_op == static_cast<U8>(AstStmtOp::Phi)) return StmtOp::Phi;
    if (ast_op == static_cast<U8>(AstStmtOp::Load)) return StmtOp::Load;
    if (ast_op == static_cast<U8>(AstStmtOp::AddrStore)) return StmtOp::AddrStore;
    if (ast_op == static_cast<U8>(AstStmtOp::Div)) return StmtOp::Div;
    if (ast_op == static_cast<U8>(AstStmtOp::Mod)) return StmtOp::Mod;
    if (ast_op == static_cast<U8>(AstStmtOp::Ne)) return StmtOp::Ne;
    if (ast_op == static_cast<U8>(AstStmtOp::Gt)) return StmtOp::Gt;
    if (ast_op == static_cast<U8>(AstStmtOp::Le)) return StmtOp::Le;
    if (ast_op == static_cast<U8>(AstStmtOp::Ge)) return StmtOp::Ge;
    if (ast_op == static_cast<U8>(AstStmtOp::Shl)) return StmtOp::Shl;
    if (ast_op == static_cast<U8>(AstStmtOp::Shr)) return StmtOp::Shr;
    if (ast_op == static_cast<U8>(AstStmtOp::BitAnd)) return StmtOp::BitAnd;
    if (ast_op == static_cast<U8>(AstStmtOp::BitXor)) return StmtOp::BitXor;
    if (ast_op == static_cast<U8>(AstStmtOp::BitOr)) return StmtOp::BitOr;
    if (ast_op == static_cast<U8>(AstStmtOp::LogAnd)) return StmtOp::LogAnd;
    if (ast_op == static_cast<U8>(AstStmtOp::LogOr)) return StmtOp::LogOr;
    if (ast_op == static_cast<U8>(AstStmtOp::Neg)) return StmtOp::Neg;
    if (ast_op == static_cast<U8>(AstStmtOp::Not)) return StmtOp::Not;
    if (ast_op == static_cast<U8>(AstStmtOp::BitNot)) return StmtOp::BitNot;
    if (ast_op == static_cast<U8>(AstStmtOp::Pos)) return StmtOp::Pos;
    if (ast_op == static_cast<U8>(AstStmtOp::Select)) return StmtOp::Select;
    if (ast_op == static_cast<U8>(AstStmtOp::Cast)) return StmtOp::Cast;
    if (ast_op == static_cast<U8>(AstStmtOp::Sizeof)) return StmtOp::Sizeof;
    if (ast_op == static_cast<U8>(AstStmtOp::Comma)) return StmtOp::Comma;
    if (ast_op == static_cast<U8>(AstStmtOp::BufAlloc)) return StmtOp::BufAlloc;
    if (ast_op == static_cast<U8>(AstStmtOp::BufFree)) return StmtOp::BufFree;
    if (ast_op == static_cast<U8>(AstStmtOp::BufRealloc)) return StmtOp::BufRealloc;
    return StmtOp::Let;
}

static U8 ir_type(U8 ast_type) noexcept {
    if (ast_type == static_cast<U8>(AstType::Bool)) return static_cast<U8>(Type::Bool);
    if (ast_type == static_cast<U8>(AstType::Frame)) return static_cast<U8>(Type::Frame);
    if (ast_type == static_cast<U8>(AstType::Addr)) return static_cast<U8>(Type::Addr);
    if (ast_type == static_cast<U8>(AstType::I8)) return static_cast<U8>(Type::I8);
    if (ast_type == static_cast<U8>(AstType::I16)) return static_cast<U8>(Type::I16);
    if (ast_type == static_cast<U8>(AstType::I32)) return static_cast<U8>(Type::I32);
    if (ast_type == static_cast<U8>(AstType::U8)) return static_cast<U8>(Type::U8);
    if (ast_type == static_cast<U8>(AstType::U16)) return static_cast<U8>(Type::U16);
    if (ast_type == static_cast<U8>(AstType::U32)) return static_cast<U8>(Type::U32);
    if (ast_type == static_cast<U8>(AstType::U64)) return static_cast<U8>(Type::U64);
    if (ast_type == static_cast<U8>(AstType::F16)) return static_cast<U8>(Type::F16);
    if (ast_type == static_cast<U8>(AstType::F32)) return static_cast<U8>(Type::F32);
    if (ast_type == static_cast<U8>(AstType::F64)) return static_cast<U8>(Type::F64);
    if (ast_type == static_cast<U8>(AstType::Buffer)) return static_cast<U8>(Type::Buffer);
    return static_cast<U8>(Type::Int);
}

static U8 ir_bind(U8 ast_bt) noexcept {
    if (ast_bt == static_cast<U8>(AstBindTime::Static)) return static_cast<U8>(BindTime::Static);
    if (ast_bt == static_cast<U8>(AstBindTime::Dynamic)) return static_cast<U8>(BindTime::Dynamic);
    return static_cast<U8>(BindTime::Infer);
}

static U8 ir_buf_kind(U8 ast_kind) noexcept {
    if (ast_kind == static_cast<U8>(AstBufKind::Lazy)) return static_cast<U8>(BufKind::Lazy);
    if (ast_kind == static_cast<U8>(AstBufKind::Fixed)) return static_cast<U8>(BufKind::Fixed);
    return static_cast<U8>(BufKind::Explicit);
}

static U8 ir_kind(U8 ast_kind) noexcept {
    if (ast_kind == static_cast<U8>(AstValKind::Bool)) return static_cast<U8>(ValKind::Bool);
    if (ast_kind == static_cast<U8>(AstValKind::Frame)) return static_cast<U8>(ValKind::Frame);
    if (ast_kind == static_cast<U8>(AstValKind::Addr)) return static_cast<U8>(ValKind::Addr);
    if (ast_kind == static_cast<U8>(AstValKind::I8)) return static_cast<U8>(ValKind::I8);
    if (ast_kind == static_cast<U8>(AstValKind::I16)) return static_cast<U8>(ValKind::I16);
    if (ast_kind == static_cast<U8>(AstValKind::I32)) return static_cast<U8>(ValKind::I32);
    if (ast_kind == static_cast<U8>(AstValKind::U8)) return static_cast<U8>(ValKind::U8);
    if (ast_kind == static_cast<U8>(AstValKind::U16)) return static_cast<U8>(ValKind::U16);
    if (ast_kind == static_cast<U8>(AstValKind::U32)) return static_cast<U8>(ValKind::U32);
    if (ast_kind == static_cast<U8>(AstValKind::U64)) return static_cast<U8>(ValKind::U64);
    if (ast_kind == static_cast<U8>(AstValKind::F16)) return static_cast<U8>(ValKind::F16);
    if (ast_kind == static_cast<U8>(AstValKind::F32)) return static_cast<U8>(ValKind::F32);
    if (ast_kind == static_cast<U8>(AstValKind::F64)) return static_cast<U8>(ValKind::F64);
    if (ast_kind == static_cast<U8>(AstValKind::BufDesc)) return static_cast<U8>(ValKind::BufDesc);
    return static_cast<U8>(ValKind::Int);
}


static SymId intern_text(Program* program, const Char* text, U32 len) noexcept {
    if (program == nullptr || program->syms == nullptr) return kNoSym;
    return sym_intern(program->syms, text, len);
}

static Void type_error(ParseError* error, const Char* msg) noexcept {
    if (error == nullptr || error->message[0] != 0) return;
    U32 n = 0;
    while (msg[n] != 0 && n + 1u < sizeof(error->message)) {
        error->message[n] = msg[n];
        ++n;
    }
    error->message[n] = 0;
}

static SymId fresh_named(Program* program, Char a, Char b, U32* seq) noexcept {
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
        U32 mark = program->syms == nullptr ? 0 : program->syms->sym_count;
        SymId id = intern_text(program, buf, p);
        if (!sym_none(id) && program->syms != nullptr && program->syms->sym_count > mark) return id;
    }
}

static SymId fresh_tmp(Program* program, U32* seq) noexcept { return fresh_named(program, 't', 'm', seq); }

static SymId fresh_label(Program* program, U32* seq) noexcept { return fresh_named(program, 'L', 'b', seq); }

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
                atom[at] = program_add_atom(program, AtomOp::Int, ast->expr_payload[at]).idx;
                program_set_atom_kind(program, ir_atom_id(atom[at]), ir_kind(ast->expr_kind[at]));
            } else if (op == static_cast<U8>(ExprOp::Float)) {
                atom[at] = program_add_atom(program, AtomOp::Float, ast->expr_payload[at]).idx;
                program_set_atom_kind(program, ir_atom_id(atom[at]), ir_kind(ast->expr_kind[at]));
            } else if (op == static_cast<U8>(ExprOp::Bool)) {
                atom[at] = program_add_atom(program, AtomOp::Bool, ast->expr_payload[at]).idx;
            } else if (op == static_cast<U8>(ExprOp::Slot)) {
                atom[at] = program_add_atom(program, AtomOp::Slot, ast->expr_payload[at]).idx;
                if (ast->expr_a[at] < ast->expr_count && ast->expr_op[ast->expr_a[at]] == static_cast<U8>(ExprOp::Local)) {
                    program_set_atom_frame(program, ir_atom_id(atom[at]), ast->expr_name[ast->expr_a[at]]);
                }
            } else if (op == static_cast<U8>(ExprOp::Buf)) {
                atom[at] = program_add_atom(program, AtomOp::Buf, ast->expr_payload[at]).idx;
            } else {
                atom[at] = program_add_local(program, ast->expr_name[at]).idx;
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
            atom[at] = program_add_atom(program, AtomOp::Int, ast->expr_payload[at]).idx;
            program_set_atom_kind(program, ir_atom_id(atom[at]), static_cast<U8>(ValKind::Int));
            continue;
        }
        if (short_circuit) {
            SymId yes_lab = fresh_label(program, seq);
            SymId no_lab = fresh_label(program, seq);
            SymId yes_exit = fresh_label(program, seq);
            SymId no_exit = fresh_label(program, seq);
            SymId join_lab = fresh_label(program, seq);
            U32 br = program_add_stmt(program, StmtOp::Br).idx;
            program->stmt_a[br] = atom[ast->expr_a[at]];
            if (program_set_br(program, ir_stmt_id(br), yes_lab, no_lab) != Status::Ok) return kNone;
            chain_append(program, head, tail, br);

            U32 yes_stmt = program_add_stmt(program, StmtOp::Label).idx;
            program->stmt_dst[yes_stmt] = yes_lab;
            chain_append(program, head, tail, yes_stmt);
            U32 yes_atom = kNone;
            if (op == static_cast<U8>(ExprOp::Select)) {
                yes_atom = lower_expr(ast, program, ast->expr_b[at], head, tail, seq);
            } else if (op == static_cast<U8>(ExprOp::LogAnd)) {
                yes_atom = lower_expr(ast, program, ast->expr_b[at], head, tail, seq);
            } else {
                yes_atom = program_add_atom(program, AtomOp::Bool, 1).idx;
            }
            U32 yes_jmp_exit = program_add_stmt(program, StmtOp::Jmp).idx;
            program->stmt_sym[yes_jmp_exit] = yes_exit;
            chain_append(program, head, tail, yes_jmp_exit);
            U32 yes_exit_stmt = program_add_stmt(program, StmtOp::Label).idx;
            program->stmt_dst[yes_exit_stmt] = yes_exit;
            chain_append(program, head, tail, yes_exit_stmt);
            U32 yes_jmp_join = program_add_stmt(program, StmtOp::Jmp).idx;
            program->stmt_sym[yes_jmp_join] = join_lab;
            chain_append(program, head, tail, yes_jmp_join);

            U32 no_stmt = program_add_stmt(program, StmtOp::Label).idx;
            program->stmt_dst[no_stmt] = no_lab;
            chain_append(program, head, tail, no_stmt);
            U32 no_atom = kNone;
            if (op == static_cast<U8>(ExprOp::Select)) {
                no_atom = lower_expr(ast, program, static_cast<U32>(ast->expr_payload[at]), head, tail, seq);
            } else if (op == static_cast<U8>(ExprOp::LogOr)) {
                no_atom = lower_expr(ast, program, ast->expr_b[at], head, tail, seq);
            } else {
                no_atom = program_add_atom(program, AtomOp::Bool, 0).idx;
            }
            U32 no_jmp_exit = program_add_stmt(program, StmtOp::Jmp).idx;
            program->stmt_sym[no_jmp_exit] = no_exit;
            chain_append(program, head, tail, no_jmp_exit);
            U32 no_exit_stmt = program_add_stmt(program, StmtOp::Label).idx;
            program->stmt_dst[no_exit_stmt] = no_exit;
            chain_append(program, head, tail, no_exit_stmt);
            U32 no_jmp_join = program_add_stmt(program, StmtOp::Jmp).idx;
            program->stmt_sym[no_jmp_join] = join_lab;
            chain_append(program, head, tail, no_jmp_join);

            U32 join_stmt = program_add_stmt(program, StmtOp::Label).idx;
            program->stmt_dst[join_stmt] = join_lab;
            chain_append(program, head, tail, join_stmt);
            SymId tmp = fresh_tmp(program, seq);
            U32 phi = program_add_stmt(program, StmtOp::Phi).idx;
            program->stmt_dst[phi] = tmp;
            program->stmt_type[phi] = ir_type(ast->expr_type[at]);
            program->stmt_arg_begin[phi] = program->arg_count;
            program_add_phi_pred(program, ir_atom_id(yes_atom), yes_exit);
            program_add_phi_pred(program, ir_atom_id(no_atom), no_exit);
            program->stmt_arg_count[phi] = 2;
            chain_append(program, head, tail, phi);
            atom[at] = program_add_local(program, tmp).idx;
            continue;
        }
        SymId tmp = fresh_tmp(program, seq);
        U32 st = program_add_stmt(program, stmt_op).idx;
        program->stmt_dst[st] = tmp;
        if (ast->expr_a[at] < ast->expr_count) program->stmt_a[st] = atom[ast->expr_a[at]];
        if (ast->expr_b[at] < ast->expr_count) program->stmt_b[st] = atom[ast->expr_b[at]];
        if (op == static_cast<U8>(ExprOp::Select)) program->stmt_c[st] = atom[static_cast<U32>(ast->expr_payload[at])];
        if (op == static_cast<U8>(ExprOp::Sizeof)) program->stmt_c[st] = static_cast<U32>(ast->expr_payload[at]);
        program->stmt_type[st] = ir_type(ast->expr_type[at]);
        chain_append(program, head, tail, st);
        atom[at] = program_add_local(program, tmp).idx;
    }
    return atom[expr];
}

static Status ir_lower(Ast* ast, Program* program, ParseError* error) noexcept {
    if (ast == nullptr || program == nullptr) return Status::BadArg;
    U32* map = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * (ast->stmt_count + 1u), 4));
    U32* body = static_cast<U32*>(arena_alloc(ast->arena, sizeof(U32) * (ast->stmt_count + 1u), 4));
    if (map == nullptr || body == nullptr) return Status::Full;
    U32 seq = 0;
    for (U32 i = 0; i < ast->stmt_count; ++i) {
        U32 head = kNone;
        U32 tail = kNone;
        U8 op = ast->stmt_op[i];
        U32 st = program_add_stmt(program, ir_stmt_op(op)).idx;
        if (st == kNone) return Status::Full;
        map[i] = st;
        body[i] = st;
        program->stmt_dst[st] = ast->stmt_dst[i];
        program->stmt_slot[st] = ast->stmt_slot[i];
        program->stmt_sym[st] = ast->stmt_sym[i];
        program->stmt_type[st] = ir_type(ast->stmt_type[i]);
        program->stmt_bt[st] = ir_bind(ast->stmt_bt[i]);
        program->stmt_flags[st] = demand_flags(program->stmt_bt[st]);
        program->stmt_c[st] = ast->stmt_c[i];
        if (op == static_cast<U8>(AstStmtOp::Let) || op == static_cast<U8>(AstStmtOp::Store) || op == static_cast<U8>(AstStmtOp::Halt) || op == static_cast<U8>(AstStmtOp::Return) || op == static_cast<U8>(AstStmtOp::If) || op == static_cast<U8>(AstStmtOp::Br) || op == static_cast<U8>(AstStmtOp::TailFrame) || op == static_cast<U8>(AstStmtOp::BufAlloc) || op == static_cast<U8>(AstStmtOp::BufRealloc)) {
            program->stmt_a[st] = lower_expr(ast, program, ast->stmt_a[i], &head, &tail, &seq);
        }
        if (op == static_cast<U8>(AstStmtOp::Store)) program->stmt_b[st] = lower_expr(ast, program, ast->stmt_b[i], &head, &tail, &seq);
        if (op == static_cast<U8>(AstStmtOp::Load) || op == static_cast<U8>(AstStmtOp::AddrStore)) {
            program->stmt_a[st] = lower_expr(ast, program, ast->stmt_a[i], &head, &tail, &seq);
            program->stmt_b[st] = lower_expr(ast, program, ast->stmt_b[i], &head, &tail, &seq);
        }
        if (op == static_cast<U8>(AstStmtOp::AddrStore)) program->stmt_c[st] = lower_expr(ast, program, ast->stmt_c[i], &head, &tail, &seq);
        if (op == static_cast<U8>(AstStmtOp::Call) || op == static_cast<U8>(AstStmtOp::Tail) || op == static_cast<U8>(AstStmtOp::TailFrame) || op == static_cast<U8>(AstStmtOp::Phi)) {
            program->stmt_arg_begin[st] = program->arg_count;
            for (U32 a = 0; a < ast->stmt_arg_count[i]; ++a) {
                U32 atom = lower_expr(ast, program, ast->arg_expr[ast->stmt_arg_begin[i] + a], &head, &tail, &seq);
                if (op == static_cast<U8>(AstStmtOp::Phi)) program_add_phi_pred(program, ir_atom_id(atom), ast->arg_pred[ast->stmt_arg_begin[i] + a]);
                else program_add_arg(program, ir_atom_id(atom));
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
        if (ast->stmt_op[i] == static_cast<U8>(AstStmtOp::If)) {
            if (ast->stmt_b[i] >= ast->stmt_count || ast->stmt_c[i] >= ast->stmt_count) return Status::Parse;
            program->stmt_b[st] = map[ast->stmt_b[i]];
            program->stmt_c[st] = map[ast->stmt_c[i]];
        } else if (ast->stmt_op[i] == static_cast<U8>(AstStmtOp::Br)) {
            if (program_set_br(program, ir_stmt_id(st), ast->stmt_sym[i], ast->stmt_dst[i]) != Status::Ok) return Status::Full;
        }
    }
    for (U32 r = 0; r < program->routine_count; ++r) program->routine_entry[r] = ast->routine_entry[r] == kNone ? kNone : map[ast->routine_entry[r]];
    for (U32 s = 0; s < program->sprite_count; ++s) program->sprite_entry[s] = ast->sprite_entry[s] == kNone ? kNone : map[ast->sprite_entry[s]];
    return Status::Ok;
}

static U32 find_unit_label(const Program* program, U32 entry, SymId name) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    U32* stack = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    if (seen == nullptr || stack == nullptr) return kNone;
    mem_set(seen, 0, program->stmt_count);
    U32 sp = 0;
    if (entry != kNone) stack[sp++] = entry;
    U32 found = kNone;
    while (sp != 0) {
        U32 pc = stack[--sp];
        if (pc == kNone || pc >= program->stmt_count || seen[pc]) continue;
        seen[pc] = 1;
        U8 op = program->stmt_op[pc];
        if (op == static_cast<U8>(StmtOp::Label) && program->stmt_dst[pc] == name) {
            if (found != kNone && found != pc) return kNone;
            found = pc;
        }
        if (op == static_cast<U8>(StmtOp::If)) {
            if (program->stmt_b[pc] < program->stmt_count && !seen[program->stmt_b[pc]] && sp < program->stmt_count + 1u) stack[sp++] = program->stmt_b[pc];
            if (program->stmt_c[pc] < program->stmt_count && !seen[program->stmt_c[pc]] && sp < program->stmt_count + 1u) stack[sp++] = program->stmt_c[pc];
        } else if ((op == static_cast<U8>(StmtOp::Br) || op == static_cast<U8>(StmtOp::Jmp)) && program->stmt_b[pc] < program->stmt_count && program->stmt_op[program->stmt_b[pc]] == static_cast<U8>(StmtOp::Label)) {
            if (!seen[program->stmt_b[pc]] && sp < program->stmt_count + 1u) stack[sp++] = program->stmt_b[pc];
            if (op == static_cast<U8>(StmtOp::Br) && program->stmt_c[pc] < program->stmt_count && !seen[program->stmt_c[pc]] && sp < program->stmt_count + 1u) stack[sp++] = program->stmt_c[pc];
        }
        if (program->stmt_next[pc] != kNone && program->stmt_next[pc] < program->stmt_count && !seen[program->stmt_next[pc]] && sp < program->stmt_count + 1u) stack[sp++] = program->stmt_next[pc];
    }
    return found;
}

static Status resolve_calls(Program* program, ParseError* error) noexcept {
    for (U32 i = 0; i < program->stmt_count; ++i) {
        U8 op = program->stmt_op[i];
        if (op == static_cast<U8>(StmtOp::Call)) {
            if (program_find_sprite(program, program->stmt_sym[i]).idx != kNone) {
                if (error != nullptr) {
                    const Char* msg = "sprite calls must use tail";
                    U32 n = 0;
                    while (msg[n] != 0 && n + 1u < sizeof(error->message)) {
                        error->message[n] = msg[n];
                        ++n;
                    }
                    error->message[n] = 0;
                }
                return Status::Parse;
            }
            U32 routine = program_find_routine(program, program->stmt_sym[i]).idx;
            if (routine == kNone) {
                if (error != nullptr) {
                    error->message[0] = 'u';
                    error->message[1] = 'n';
                    error->message[2] = 'k';
                    error->message[3] = 'n';
                    error->message[4] = 'o';
                    error->message[5] = 'w';
                    error->message[6] = 'n';
                    error->message[7] = ' ';
                    error->message[8] = 'r';
                    error->message[9] = 'o';
                    error->message[10] = 'u';
                    error->message[11] = 't';
                    error->message[12] = 'i';
                    error->message[13] = 'n';
                    error->message[14] = 'e';
                    error->message[15] = 0;
                }
                return Status::Parse;
            }
            program->stmt_c[i] = routine;
        } else if (op == static_cast<U8>(StmtOp::Let) && program->stmt_type[i] == static_cast<U8>(Type::Frame)) {
            U32 cls = program_find_class(program, program->stmt_sym[i]).idx;
            if (cls == kNone) {
                if (error != nullptr) {
                    const Char* msg = "unknown sprite class";
                    U32 n = 0;
                    while (msg[n] != 0 && n + 1u < sizeof(error->message)) {
                        error->message[n] = msg[n];
                        ++n;
                    }
                    error->message[n] = 0;
                }
                return Status::Parse;
            }
            program->stmt_c[i] = cls;
        } else if (op == static_cast<U8>(StmtOp::Alloc)) {
            U32 cls = program_find_class(program, program->stmt_sym[i]).idx;
            if (cls == kNone) {
                if (error != nullptr) {
                    const Char* msg = "unknown sprite class";
                    U32 n = 0;
                    while (msg[n] != 0 && n + 1u < sizeof(error->message)) {
                        error->message[n] = msg[n];
                        ++n;
                    }
                    error->message[n] = 0;
                }
                return Status::Parse;
            }
            program->stmt_c[i] = cls;
        } else if (op == static_cast<U8>(StmtOp::Frame) || op == static_cast<U8>(StmtOp::Tail)) {
            U32 sprite = program_find_sprite(program, program->stmt_sym[i]).idx;
            if (sprite == kNone && op == static_cast<U8>(StmtOp::Tail)) {
                program->stmt_op[i] = static_cast<U8>(StmtOp::TailFrame);
                program->stmt_a[i] = program_add_local(program, program->stmt_sym[i]).idx;
                program->stmt_c[i] = kNone;
                continue;
            }
            if (sprite == kNone) {
                if (error != nullptr) {
                    const Char* msg = "unknown sprite";
                    U32 n = 0;
                    while (msg[n] != 0 && n + 1u < sizeof(error->message)) {
                        error->message[n] = msg[n];
                        ++n;
                    }
                    error->message[n] = 0;
                }
                return Status::Parse;
            }
            program->stmt_c[i] = sprite;
        }
    }
    return Status::Ok;
}

static Status resolve_unit_labels(Program* program, U32 entry, ParseError* error) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    U32* stack = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    if (seen == nullptr || stack == nullptr) return Status::Full;
    mem_set(seen, 0, program->stmt_count);
    U32 sp = 0;
    if (entry != kNone) stack[sp++] = entry;
    while (sp != 0) {
        U32 pc = stack[--sp];
        if (pc == kNone || pc >= program->stmt_count || seen[pc]) continue;
        seen[pc] = 1;
        U8 op = program->stmt_op[pc];
        if (op == static_cast<U8>(StmtOp::Jmp)) {
            U32 target = kNone;
            if (!sym_none(program->stmt_sym[pc])) target = find_unit_label(program, entry, program->stmt_sym[pc]);
            if (target == kNone && program->stmt_b[pc] < program->stmt_count && program->stmt_op[program->stmt_b[pc]] == static_cast<U8>(StmtOp::Label)) target = program->stmt_b[pc];
            if (target == kNone) {
                type_error(error, "unknown jump label");
                return Status::Parse;
            }
            program->stmt_b[pc] = target;
            if (target < program->stmt_count && !seen[target] && sp < program->stmt_count + 1u) stack[sp++] = target;
        } else if (op == static_cast<U8>(StmtOp::Br)) {
            U32 then_pc = kNone;
            U32 else_pc = kNone;
            if (program->stmt_arg_count[pc] == 2) {
                then_pc = find_unit_label(program, entry, program->arg_pred_name[program->stmt_arg_begin[pc]]);
                else_pc = find_unit_label(program, entry, program->arg_pred_name[program->stmt_arg_begin[pc] + 1u]);
            } else {
                if (program->stmt_b[pc] < program->stmt_count && program->stmt_op[program->stmt_b[pc]] == static_cast<U8>(StmtOp::Label)) then_pc = program->stmt_b[pc];
                else then_pc = find_unit_label(program, entry, program->stmt_sym[pc]);
                if (program->stmt_c[pc] < program->stmt_count && program->stmt_op[program->stmt_c[pc]] == static_cast<U8>(StmtOp::Label)) else_pc = program->stmt_c[pc];
                else else_pc = find_unit_label(program, entry, program->stmt_dst[pc]);
            }
            if (then_pc == kNone || else_pc == kNone) {
                type_error(error, "unknown branch label");
                return Status::Parse;
            }
            program->stmt_b[pc] = then_pc;
            program->stmt_c[pc] = else_pc;
            if (then_pc < program->stmt_count && !seen[then_pc] && sp < program->stmt_count + 1u) stack[sp++] = then_pc;
            if (else_pc < program->stmt_count && !seen[else_pc] && sp < program->stmt_count + 1u) stack[sp++] = else_pc;
        } else if (op == static_cast<U8>(StmtOp::Phi)) {
            for (U32 i = 0; i < program->stmt_arg_count[pc]; ++i) {
                U32 at = program->stmt_arg_begin[pc] + i;
                SymId pred_name = program->arg_pred_name[at];
                U32 pred = kNone;
                if (!sym_none(pred_name)) {
                    pred = find_unit_label(program, entry, pred_name);
                    if (pred == kNone) {
                        if (program->syms == nullptr || !sym_is(program->syms, pred_name, "entry", 5)) {
                            type_error(error, "unknown phi predecessor");
                            return Status::Parse;
                        }
                    }
                }
                program->arg_pred[at] = pred;
            }
        }
        if (op == static_cast<U8>(StmtOp::If)) {
            if (program->stmt_b[pc] < program->stmt_count && !seen[program->stmt_b[pc]] && sp < program->stmt_count + 1u) stack[sp++] = program->stmt_b[pc];
            if (program->stmt_c[pc] < program->stmt_count && !seen[program->stmt_c[pc]] && sp < program->stmt_count + 1u) stack[sp++] = program->stmt_c[pc];
        }
        if (program->stmt_next[pc] != kNone && program->stmt_next[pc] < program->stmt_count && !seen[program->stmt_next[pc]] && sp < program->stmt_count + 1u) {
            stack[sp++] = program->stmt_next[pc];
        }
    }
    return Status::Ok;
}

Status program_resolve_labels(Program* program, ParseError* error) noexcept {
    if (program == nullptr) return Status::BadArg;
    for (U32 r = 0; r < program->routine_count; ++r) {
        Status st = resolve_unit_labels(program, program->routine_entry[r], error);
        if (st != Status::Ok) return st;
    }
    for (U32 s = 0; s < program->sprite_count; ++s) {
        Status st = resolve_unit_labels(program, program->sprite_entry[s], error);
        if (st != Status::Ok) return st;
    }
    return Status::Ok;
}

struct TypeEnv {
    SymId* name;
    U8* type;
    U32* cls;
    U32 count;
    U32 cap;
};

static Status type_env_bind(Program* program, TypeEnv* env, SymId name, U8 type) noexcept {
    if (env->count == env->cap) {
        U32 cap = env->cap == 0 ? 8u : env->cap * 2u;
        SymId* names = static_cast<SymId*>(arena_alloc(program->arena, sizeof(SymId) * cap, 4));
        U8* types = static_cast<U8*>(arena_alloc(program->arena, cap, 1));
        U32* classes = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * cap, 4));
        if (names == nullptr || types == nullptr || classes == nullptr) return Status::Full;
        for (U32 i = 0; i < env->count; ++i) {
            names[i] = env->name[i];
            types[i] = env->type[i];
            classes[i] = env->cls[i];
        }
        env->name = names;
        env->type = types;
        env->cls = classes;
        env->cap = cap;
    }
    env->name[env->count] = name;
    env->type[env->count] = type;
    env->cls[env->count] = kNone;
    env->count += 1;
    return Status::Ok;
}

static Bool type_env_get_class(const TypeEnv* env, SymId name, U32* cls) noexcept {
    for (U32 i = env->count; i > 0; --i) {
        if (env->name[i - 1u] == name) {
            *cls = env->cls[i - 1u];
            return *cls != kNone;
        }
    }
    return false;
}

static Bool type_env_get(const TypeEnv* env, SymId name, U8* type) noexcept {
    for (U32 i = env->count; i > 0; --i) {
        if (env->name[i - 1u] == name) {
            *type = env->type[i - 1u];
            return true;
        }
    }
    return false;
}

static Bool atom_type(const Program* program, const TypeEnv* env, U32 atom, U8* type) noexcept {
    if (atom >= program->atom_count) return false;
    U8 op = program->atom_op[atom];
    if (op == static_cast<U8>(AtomOp::Int)) {
        *type = program->atom_kind[atom];
        return true;
    }
    if (op == static_cast<U8>(AtomOp::Float)) {
        *type = program->atom_kind[atom];
        return true;
    }
    if (op == static_cast<U8>(AtomOp::Bool)) {
        *type = static_cast<U8>(Type::Bool);
        return true;
    }
    if (op == static_cast<U8>(AtomOp::Slot)) {
        U32 slot = static_cast<U32>(program->atom_payload[atom]);
        if (slot >= program->slot_count) return false;
        U8 frame_type = 0;
        U32 frame_class = kNone;
        if (sym_none(program->atom_frame[atom]) || !type_env_get(env, program->atom_frame[atom], &frame_type) || frame_type != static_cast<U8>(Type::Frame)) return false;
        if (!type_env_get_class(env, program->atom_frame[atom], &frame_class) || frame_class != program->slot_class[slot]) return false;
        *type = program->slot_type[slot];
        return true;
    }
    if (op == static_cast<U8>(AtomOp::Local)) return type_env_get(env, program->atom_name[atom], type);
    if (op == static_cast<U8>(AtomOp::Buf)) {
        U32 buf = static_cast<U32>(program->atom_payload[atom]);
        if (buf >= program->buf_count) return false;
        *type = static_cast<U8>(Type::Buffer);
        return true;
    }
    return false;
}

static Bool type_assignable(U8 got, U8 want) noexcept {
    if (got == want) return true;
    if (literal_fits(0, got, want) && (got == static_cast<U8>(Type::Int) || type_is_float(got))) return got != want ? false : true;
    return want == static_cast<U8>(Type::Addr) && got == static_cast<U8>(Type::Frame);
}

static Void coerce_literal(Program* program, U32 atom, U8 want) noexcept {
    if (atom >= program->atom_count) return;
    U8 op = program->atom_op[atom];
    if (op != static_cast<U8>(AtomOp::Int) && op != static_cast<U8>(AtomOp::Float)) return;
    if (program->atom_kind[atom] == type_kind(want)) return;
    if (!literal_fits(program->atom_payload[atom], program->atom_kind[atom], want)) return;
    if (type_is_float(want)) {
        Value in{program->atom_payload[atom], program->atom_kind[atom]};
        Value out{};
        if (!num_cast(in, want, &out)) return;
        program->atom_op[atom] = static_cast<U8>(AtomOp::Float);
        program->atom_payload[atom] = out.data;
        program->atom_kind[atom] = out.kind;
        return;
    }
    program->atom_kind[atom] = type_kind(want);
}

static Bool atom_assignable(const Program* program, const TypeEnv* env, U32 atom, U8 want) noexcept {
    U8 got = 0;
    if (!atom_type(program, env, atom, &got)) return false;
    if (atom < program->atom_count && (program->atom_op[atom] == static_cast<U8>(AtomOp::Int) || program->atom_op[atom] == static_cast<U8>(AtomOp::Float))) {
        return literal_fits(program->atom_payload[atom], got, want);
    }
    if (got == want) return true;
    return type_assignable(got, want);
}

static Bool atom_is_literal(const Program* program, U32 atom) noexcept {
    if (atom >= program->atom_count) return false;
    U8 op = program->atom_op[atom];
    return op == static_cast<U8>(AtomOp::Int) || op == static_cast<U8>(AtomOp::Float);
}

static U32 local_definition(const Program* program, SymId name) noexcept {
    for (U32 pc = 0; pc < program->stmt_count; ++pc) {
        U8 op = program->stmt_op[pc];
        if (op == static_cast<U8>(StmtOp::Label) || op == static_cast<U8>(StmtOp::Store) || op == static_cast<U8>(StmtOp::AddrStore)) continue;
        if (program->stmt_dst[pc] == name) return pc;
    }
    return kNone;
}

static Bool fit_atom(Program* program, const TypeEnv* env, U32 atom, U8 want, U32 depth) noexcept {
    if (depth > program->stmt_count) return false;
    if (atom_assignable(program, env, atom, want)) {
        coerce_literal(program, atom, want);
        return true;
    }
    if (atom >= program->atom_count || program->atom_op[atom] != static_cast<U8>(AtomOp::Local)) return false;
    U32 def = local_definition(program, program->atom_name[atom]);
    if (def == kNone) return false;
    U8 op = program->stmt_op[def];
    Bool integer_fit = op == static_cast<U8>(StmtOp::Mod) || op == static_cast<U8>(StmtOp::Shl) || op == static_cast<U8>(StmtOp::Shr) || op == static_cast<U8>(StmtOp::BitAnd) || op == static_cast<U8>(StmtOp::BitXor) || op == static_cast<U8>(StmtOp::BitOr) || op == static_cast<U8>(StmtOp::BitNot);
    if (op == static_cast<U8>(StmtOp::Neg) && (want == static_cast<U8>(Type::Int) || want == static_cast<U8>(Type::I64))) {
        U32 inner = program->stmt_a[def];
        if (inner < program->atom_count && program->atom_op[inner] == static_cast<U8>(AtomOp::Int) && program->atom_payload[inner] < 0 && static_cast<U64>(program->atom_payload[inner]) == 0x8000000000000000ull) {
            program->atom_kind[inner] = type_kind(want);
            program->stmt_type[def] = want;
            return true;
        }
    }
    if (stmt_is_num_fit(op) && type_is_num(want) && (!integer_fit || type_is_int(want))) {
        if (!fit_atom(program, env, program->stmt_a[def], want, depth + 1u)) return false;
        if (stmt_is_bin(op) && !fit_atom(program, env, program->stmt_b[def], want, depth + 1u)) return false;
        program->stmt_type[def] = want;
        return true;
    }
    if (op == static_cast<U8>(StmtOp::Select)) {
        if (!fit_atom(program, env, program->stmt_b[def], want, depth + 1u)) return false;
        if (!fit_atom(program, env, program->stmt_c[def], want, depth + 1u)) return false;
        program->stmt_type[def] = want;
        return true;
    }
    if (op == static_cast<U8>(StmtOp::Comma)) return fit_atom(program, env, program->stmt_b[def], want, depth + 1u);
    return false;
}

static Bool addr_type(U8 type) noexcept { return type == static_cast<U8>(Type::Addr) || type == static_cast<U8>(Type::Frame) || type == static_cast<U8>(Type::Buffer); }

static Status type_env_copy(Program* program, TypeEnv* dst, const TypeEnv* src) noexcept {
    *dst = TypeEnv{};
    for (U32 i = 0; i < src->count; ++i) {
        if (type_env_bind(program, dst, src->name[i], src->type[i]) != Status::Ok) return Status::Full;
    }
    return Status::Ok;
}

static Status typecheck_one(Program* program, U32 pc, const TypeEnv* env, U8 result, ParseError* error, U32* next_a, U32* next_b, Bool* stop) noexcept {
    *next_a = kNone;
    *next_b = kNone;
    *stop = false;
    U8 op = program->stmt_op[pc];
    if (op == static_cast<U8>(StmtOp::Label)) {
        *next_a = program->stmt_next[pc];
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
        U8 cond = 0;
        if (!atom_type(program, env, program->stmt_a[pc], &cond) || cond != static_cast<U8>(Type::Bool)) {
            type_error(error, "condition must be bool");
            return Status::Parse;
        }
        *next_a = program->stmt_b[pc];
        *next_b = program->stmt_c[pc];
        *stop = true;
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::Jmp)) {
        if (program->stmt_b[pc] >= program->stmt_count) {
            type_error(error, "unknown jump label");
            return Status::Parse;
        }
        *next_a = program->stmt_b[pc];
        *stop = true;
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::Let) || stmt_is_bin(op) || stmt_is_unary(op) || stmt_is_cast(op) || stmt_is_sizeof(op) || stmt_is_comma(op) || op == static_cast<U8>(StmtOp::Select) || op == static_cast<U8>(StmtOp::Call) || op == static_cast<U8>(StmtOp::Alloc) || op == static_cast<U8>(StmtOp::Load) || op == static_cast<U8>(StmtOp::Phi)) {
        if (op == static_cast<U8>(StmtOp::Let)) {
            U8 got = 0;
                if (atom_type(program, env, program->stmt_a[pc], &got) && got == static_cast<U8>(Type::Buffer)) {
                    type_error(error, "buffer handle cannot be captured");
                    return Status::Parse;
                }
                if (!fit_atom(program, env, program->stmt_a[pc], program->stmt_type[pc], 0)) {
                    type_error(error, "local initializer does not match its type");
                    return Status::Parse;
                }
        }
        if (stmt_is_unary(op)) {
            U8 a = 0;
            if (!atom_type(program, env, program->stmt_a[pc], &a)) {
                type_error(error, "unknown value");
                return Status::Parse;
            }
            if (op == static_cast<U8>(StmtOp::Not) && a != static_cast<U8>(Type::Bool)) {
                type_error(error, "logical operand must be bool");
                return Status::Parse;
            }
            if (op == static_cast<U8>(StmtOp::BitNot) && !type_is_int(a)) {
                type_error(error, "bitwise operand must be integer");
                return Status::Parse;
            }
            if ((op == static_cast<U8>(StmtOp::Neg) || op == static_cast<U8>(StmtOp::Pos)) && !type_is_num(a)) {
                type_error(error, "arithmetic operand must be numeric");
                return Status::Parse;
            }
            program->stmt_type[pc] = op == static_cast<U8>(StmtOp::Not) ? static_cast<U8>(Type::Bool) : a;
        }
        if (op == static_cast<U8>(StmtOp::Select)) {
            U8 cond = 0;
            U8 yes = 0;
            U8 no = 0;
            if (!atom_type(program, env, program->stmt_a[pc], &cond) || cond != static_cast<U8>(Type::Bool) || !atom_type(program, env, program->stmt_b[pc], &yes) || !atom_type(program, env, program->stmt_c[pc], &no)) {
                type_error(error, "conditional expression types do not match");
                return Status::Parse;
            }
            U8 want = yes;
            if (yes != no) {
                if (fit_atom(program, env, program->stmt_c[pc], yes, 0)) want = yes;
                else if (fit_atom(program, env, program->stmt_b[pc], no, 0)) want = no;
                else {
                    type_error(error, "conditional expression types do not match");
                    return Status::Parse;
                }
            }
            program->stmt_type[pc] = want;
        }
        if (stmt_is_cast(op)) {
            U8 from = 0;
            if (!atom_type(program, env, program->stmt_a[pc], &from)) {
                type_error(error, "unknown value");
                return Status::Parse;
            }
            Bool ident_addr = from == program->stmt_type[pc] && (from == static_cast<U8>(Type::Addr) || from == static_cast<U8>(Type::Frame));
            Bool from_ok = type_is_num(from) || from == static_cast<U8>(Type::Bool) || ident_addr;
            Bool want_ok = type_is_num(program->stmt_type[pc]) || program->stmt_type[pc] == static_cast<U8>(Type::Bool) || ident_addr;
            if (!from_ok || !want_ok) {
                type_error(error, "cast types are incompatible");
                return Status::Parse;
            }
        }
        if (stmt_is_sizeof(op)) {
            U8 from = 0;
            if (program->stmt_a[pc] != kNone && !atom_type(program, env, program->stmt_a[pc], &from)) {
                type_error(error, "unknown value");
                return Status::Parse;
            }
            program->stmt_type[pc] = static_cast<U8>(Type::Int);
        }
        if (stmt_is_comma(op)) {
            U8 left = 0;
            U8 right = 0;
            if (!atom_type(program, env, program->stmt_a[pc], &left) || !atom_type(program, env, program->stmt_b[pc], &right)) {
                type_error(error, "unknown value");
                return Status::Parse;
            }
            program->stmt_type[pc] = right;
        }
        if (op == static_cast<U8>(StmtOp::LogAnd) || op == static_cast<U8>(StmtOp::LogOr)) {
            U8 a = 0;
            U8 b = 0;
            if (!atom_type(program, env, program->stmt_a[pc], &a) || !atom_type(program, env, program->stmt_b[pc], &b) || a != static_cast<U8>(Type::Bool) || b != static_cast<U8>(Type::Bool)) {
                type_error(error, "logical operands must be bool");
                return Status::Parse;
            }
            program->stmt_type[pc] = static_cast<U8>(Type::Bool);
        }
        if (stmt_is_bin(op) && op != static_cast<U8>(StmtOp::Eq) && op != static_cast<U8>(StmtOp::Ne) && op != static_cast<U8>(StmtOp::LogAnd) && op != static_cast<U8>(StmtOp::LogOr)) {
            U8 a = 0;
            U8 b = 0;
            Bool integer_only = op == static_cast<U8>(StmtOp::Mod) || op == static_cast<U8>(StmtOp::Shl) || op == static_cast<U8>(StmtOp::Shr) || op == static_cast<U8>(StmtOp::BitAnd) || op == static_cast<U8>(StmtOp::BitXor) || op == static_cast<U8>(StmtOp::BitOr);
                if (!atom_type(program, env, program->stmt_a[pc], &a) || !atom_type(program, env, program->stmt_b[pc], &b) || (integer_only ? (!type_is_int(a) || !type_is_int(b)) : (!type_is_num(a) || !type_is_num(b)))) {
                    type_error(error, integer_only ? "integer operands required" : "arithmetic operands must be numeric");
                    return Status::Parse;
                }
                U8 want = 0;
                if (!atom_is_literal(program, program->stmt_a[pc]) && type_is_num(a) && fit_atom(program, env, program->stmt_b[pc], a, 0)) want = a;
                else if (!atom_is_literal(program, program->stmt_b[pc]) && type_is_num(b) && fit_atom(program, env, program->stmt_a[pc], b, 0)) want = b;
                else if (a == b && type_is_num(a)) want = a;
                else if (fit_atom(program, env, program->stmt_a[pc], a, 0) && fit_atom(program, env, program->stmt_b[pc], a, 0)) want = a;
                else {
                    type_error(error, "arithmetic operands must have the same numeric type");
                    return Status::Parse;
                }
                if (!stmt_is_cmp(op)) program->stmt_type[pc] = want;
                else program->stmt_type[pc] = static_cast<U8>(Type::Bool);
        }
        if (op == static_cast<U8>(StmtOp::Eq) || op == static_cast<U8>(StmtOp::Ne)) {
            U8 a = 0;
            U8 b = 0;
                if (!atom_type(program, env, program->stmt_a[pc], &a) || !atom_type(program, env, program->stmt_b[pc], &b)) {
                    type_error(error, "equality operands must have the same primitive type");
                    return Status::Parse;
                }
                U8 want = a;
                if (atom_is_literal(program, program->stmt_a[pc])) want = b;
                if (!fit_atom(program, env, program->stmt_a[pc], want, 0) || !fit_atom(program, env, program->stmt_b[pc], want, 0)) {
                    type_error(error, "equality operands must have the same primitive type");
                    return Status::Parse;
                }
            }
            if (op == static_cast<U8>(StmtOp::Call)) {
            U32 routine = program->stmt_c[pc];
            if (routine >= program->routine_count || program->stmt_arg_count[pc] != program->routine_param_count[routine]) {
                type_error(error, "routine call does not match its arguments");
                return Status::Parse;
            }
            for (U32 i = 0; i < program->stmt_arg_count[pc]; ++i) {
                U8 got = 0;
                U8 want = program->param_type[program->routine_param_begin[routine] + i];
                    if (!fit_atom(program, env, program->arg_atom[program->stmt_arg_begin[pc] + i], want, 0)) {
                        type_error(error, "argument type does not match");
                        return Status::Parse;
                    }
                }
                if (program->stmt_type[pc] != program->routine_result[routine]) {
                type_error(error, "routine result does not match the local type");
                return Status::Parse;
            }
        }
        if (op == static_cast<U8>(StmtOp::Load)) {
            U8 addr = 0;
            U8 off = 0;
            if (!atom_type(program, env, program->stmt_a[pc], &addr) || !addr_type(addr)) {
                type_error(error, "load address must be addr, frame, or buffer");
                return Status::Parse;
            }
            if (!fit_atom(program, env, program->stmt_b[pc], static_cast<U8>(Type::Int), 0) || !atom_type(program, env, program->stmt_b[pc], &off) || !type_is_int(off)) {
                type_error(error, "load offset must be int");
                return Status::Parse;
            }
        }
        if (op == static_cast<U8>(StmtOp::Phi)) {
            if (program->stmt_arg_count[pc] == 0) {
                type_error(error, "phi must name at least one predecessor");
                return Status::Parse;
            }
            for (U32 i = 0; i < program->stmt_arg_count[pc]; ++i) {
                U8 got = 0;
                if (!fit_atom(program, env, program->arg_atom[program->stmt_arg_begin[pc] + i], program->stmt_type[pc], 0)) {
                    type_error(error, "phi argument type does not match");
                    return Status::Parse;
                }
            }
        }
        *next_a = program->stmt_next[pc];
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::Store)) {
        U8 got = 0;
        U32 slot = program->stmt_slot[pc];
            if (slot >= program->slot_count || !fit_atom(program, env, program->stmt_a[pc], program->slot_type[slot], 0)) {
                type_error(error, "store type does not match the variable");
                return Status::Parse;
            }
        U8 frame_type = 0;
        U32 frame_class = kNone;
        if (program->stmt_b[pc] >= program->atom_count || program->atom_op[program->stmt_b[pc]] != static_cast<U8>(AtomOp::Local)) {
            type_error(error, "sprite variable must name a frame instance");
            return Status::Parse;
        }
        SymId frame_name = program->atom_name[program->stmt_b[pc]];
        if (!atom_type(program, env, program->stmt_b[pc], &frame_type) || frame_type != static_cast<U8>(Type::Frame) || !type_env_get_class(env, frame_name, &frame_class) || frame_class != program->slot_class[slot]) {
            type_error(error, "sprite variable must name a frame instance");
            return Status::Parse;
        }
        *next_a = program->stmt_next[pc];
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::AddrStore)) {
        U8 addr = 0;
        U8 off = 0;
        U8 value = 0;
        if (!atom_type(program, env, program->stmt_a[pc], &addr) || !addr_type(addr)) {
            type_error(error, "store address must be addr, frame, or buffer");
            return Status::Parse;
        }
        if (!fit_atom(program, env, program->stmt_b[pc], static_cast<U8>(Type::Int), 0) || !atom_type(program, env, program->stmt_b[pc], &off) || !type_is_int(off)) {
            type_error(error, "store offset must be int");
            return Status::Parse;
        }
        if (!atom_type(program, env, program->stmt_c[pc], &value)) {
            type_error(error, "unknown value");
            return Status::Parse;
        }
        if (value == static_cast<U8>(Type::Buffer)) {
            type_error(error, "buffer handle cannot be stored");
            return Status::Parse;
        }
        if (!fit_atom(program, env, program->stmt_c[pc], value, 0)) {
            type_error(error, "unknown value");
            return Status::Parse;
        }
        program->stmt_type[pc] = value;
        *next_a = program->stmt_next[pc];
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame)) {
        if (op == static_cast<U8>(StmtOp::Tail)) {
            U32 sprite = program->stmt_c[pc];
            if (sprite >= program->sprite_count || program->stmt_arg_count[pc] != program->sprite_param_count[sprite]) {
                type_error(error, "sprite call does not match its arguments");
                return Status::Parse;
            }
            for (U32 i = 0; i < program->stmt_arg_count[pc]; ++i) {
                U8 got = 0;
                U8 want = program->param_type[program->sprite_param_begin[sprite] + i];
                    if (!fit_atom(program, env, program->arg_atom[program->stmt_arg_begin[pc] + i], want, 0)) {
                        type_error(error, "argument type does not match");
                        return Status::Parse;
                    }
                }
            } else {
            U8 target = 0;
            if (!atom_type(program, env, program->stmt_a[pc], &target) || target != static_cast<U8>(Type::Frame)) {
                type_error(error, "tail target must be a frame instance");
                return Status::Parse;
            }
            if (program->stmt_arg_count[pc] == 0) {
                type_error(error, "sprite call must pass a frame instance");
                return Status::Parse;
            }
            U8 first = 0;
            if (!atom_type(program, env, program->arg_atom[program->stmt_arg_begin[pc]], &first) || first != static_cast<U8>(Type::Frame)) {
                type_error(error, "argument type does not match");
                return Status::Parse;
            }
        }
        *stop = true;
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufRealloc)) {
        U8 size = 0;
        if (program->stmt_c[pc] >= program->buf_count) {
            type_error(error, "unknown buffer");
            return Status::Parse;
        }
        if (!fit_atom(program, env, program->stmt_a[pc], static_cast<U8>(Type::Int), 0) || !atom_type(program, env, program->stmt_a[pc], &size) || !type_is_int(size)) {
            type_error(error, "buffer size must be int");
            return Status::Parse;
        }
        *next_a = program->stmt_next[pc];
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::BufFree)) {
        if (program->stmt_c[pc] >= program->buf_count) {
            type_error(error, "unknown buffer");
            return Status::Parse;
        }
        *next_a = program->stmt_next[pc];
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::Return) || op == static_cast<U8>(StmtOp::Halt)) {
        U8 got = 0;
        if (!atom_type(program, env, program->stmt_a[pc], &got)) {
            type_error(error, "unknown value");
            return Status::Parse;
        }
        if (got == static_cast<U8>(Type::Buffer)) {
            type_error(error, "buffer handle cannot be captured");
            return Status::Parse;
        }
        if (op == static_cast<U8>(StmtOp::Return) && !fit_atom(program, env, program->stmt_a[pc], result, 0)) {
            type_error(error, "return type does not match the routine");
            return Status::Parse;
        }
        *stop = true;
        return Status::Ok;
    }
    type_error(error, "unknown statement");
    return Status::Parse;
}

static Status bind_unit_defs(Program* program, U32 entry, TypeEnv* env) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    U32* stack = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    if (seen == nullptr || stack == nullptr) return Status::Full;
    mem_set(seen, 0, program->stmt_count);
    U32 sp = 0;
    if (entry != kNone) stack[sp++] = entry;
    while (sp != 0) {
        U32 pc = stack[--sp];
        if (pc == kNone || pc >= program->stmt_count || seen[pc]) continue;
        seen[pc] = 1;
        U8 op = program->stmt_op[pc];
        if (!sym_none(program->stmt_dst[pc]) && op != static_cast<U8>(StmtOp::Label) && op != static_cast<U8>(StmtOp::Store) && op != static_cast<U8>(StmtOp::Br)) {
            U8 have = 0;
            if (!type_env_get(env, program->stmt_dst[pc], &have)) {
                if (type_env_bind(program, env, program->stmt_dst[pc], program->stmt_type[pc]) != Status::Ok) return Status::Full;
                if (program->stmt_type[pc] == static_cast<U8>(Type::Frame) && env->count != 0) env->cls[env->count - 1u] = program->stmt_c[pc];
            }
        }
        if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
            stack[sp++] = program->stmt_b[pc];
            stack[sp++] = program->stmt_c[pc];
        } else if (op == static_cast<U8>(StmtOp::Jmp)) {
            stack[sp++] = program->stmt_b[pc];
        } else if (program->stmt_next[pc] != kNone) {
            stack[sp++] = program->stmt_next[pc];
        }
    }
    return Status::Ok;
}

static Status typecheck_chain(Program* program, U32 pc, const TypeEnv* env, U8 result, ParseError* error) noexcept {
    U32* stack_pc = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    U8* seen = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    if (stack_pc == nullptr || seen == nullptr) return Status::Full;
    mem_set(seen, 0, program->stmt_count);
    U32 sp = 0;
    if (pc != kNone) stack_pc[sp++] = pc;
    while (sp != 0) {
        --sp;
        U32 at = stack_pc[sp];
        U32 guard = 0;
        while (at != kNone && guard++ < program->stmt_count + 1u) {
            if (at >= program->stmt_count) {
                type_error(error, "unknown statement");
                return Status::Parse;
            }
            if (seen[at]) break;
            seen[at] = 1;
            U32 next_a = kNone;
            U32 next_b = kNone;
            Bool stop = false;
            Status st = typecheck_one(program, at, env, result, error, &next_a, &next_b, &stop);
            if (st != Status::Ok) return st;
            if (next_b != kNone) {
                if (sp >= program->stmt_count) return Status::Full;
                stack_pc[sp++] = next_b;
            }
            if (stop) {
                at = next_a;
                continue;
            }
            at = next_a;
        }
    }
    return Status::Ok;
}

static Status copy_decls(Ast* ast, Program* program) noexcept {
    for (U32 c = 0; c < ast->class_count; ++c) {
        U32 id = program_add_class(program, ast->class_name[c]).idx;
        if (id == kNone) return Status::Full;
        program->class_slot_count[id] = ast->class_slot_count[c];
    }
    for (U32 b = 0; b < ast->buf_count; ++b) {
        U32 id = program_add_buf(program, ast->buf_name[b]).idx;
        if (id == kNone) return Status::Full;
        program->buf_bt[id] = ir_bind(ast->buf_bt[b]);
        program->buf_kind[id] = ir_buf_kind(ast->buf_kind[b]);
        program->buf_size[id] = ast->buf_size[b];
    }
    for (U32 p = 0; p < ast->param_count; ++p) {
        if (program_add_param(program, ast->param_name[p]) != Status::Ok) return Status::Full;
        program->param_type[p] = ir_type(ast->param_type[p]);
        program->param_class[p] = ast->param_class[p];
        program->param_bt[p] = ir_bind(ast->param_bt[p]);
    }
    for (U32 r = 0; r < ast->routine_count; ++r) {
        U32 id = program_add_routine(program, ast->routine_name[r]).idx;
        if (id == kNone) return Status::Full;
        program->routine_param_begin[id] = ast->routine_param_begin[r];
        program->routine_param_count[id] = ast->routine_param_count[r];
        program->routine_result[id] = ir_type(ast->routine_result[r]);
        program->routine_entry[id] = ast->routine_entry[r];
    }
    for (U32 s = 0; s < ast->sprite_count; ++s) {
        U32 id = program_add_sprite(program, ast->sprite_name[s]).idx;
        if (id == kNone) return Status::Full;
        program->sprite_param_begin[id] = ast->sprite_param_begin[s];
        program->sprite_param_count[id] = ast->sprite_param_count[s];
        program->sprite_slot_begin[id] = ast->sprite_slot_begin[s];
        program->sprite_slot_count[id] = ast->sprite_slot_count[s];
        program->sprite_class[id] = ast->sprite_class[s];
        program->sprite_entry[id] = ast->sprite_entry[s];
        program->sprite_origin[id] = s;
    }
    for (U32 i = 0; i < ast->slot_count; ++i) {
        if (program_add_slot(program, ir_sprite_id(ast->slot_sprite[i]), ast->slot_name[i]) != Status::Ok) return Status::Full;
        program->slot_sprite[i] = ast->slot_sprite[i];
        program->slot_owner_name[i] = ast->slot_owner_name[i];
        program->slot_class[i] = ast->slot_class[i];
        program->slot_offset[i] = ast->slot_offset[i];
        program->slot_type[i] = ir_type(ast->slot_type[i]);
        program->slot_bt[i] = ir_bind(ast->slot_bt[i]);
        program->slot_init_data[i] = ast->slot_init_data[i];
        program->slot_init_kind[i] = ir_kind(ast->slot_init_kind[i]);
    }
    program->slots_indexed = ast->slots_indexed;
    program->main_sprite = ast->main_sprite;
    return Status::Ok;
}

static Status bind_unit_params(Program* program, U32 begin, U32 count, TypeEnv* env) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 at = begin + i;
        if (type_env_bind(program, env, program->param_name[at], program->param_type[at]) != Status::Ok) return Status::Full;
        env->cls[env->count - 1u] = program->param_type[at] == static_cast<U8>(Type::Frame) ? program->param_class[at] : kNone;
    }
    return Status::Ok;
}


Status ir_gen_tables(Ast* ast, Program* program, ParseError* error) noexcept {
    if (ast == nullptr || program == nullptr) return Status::BadArg;
    Status copied = copy_decls(ast, program);
    if (copied != Status::Ok) return copied;
    Status lowered = ir_lower(ast, program, error);
    if (lowered != Status::Ok) return lowered;
    Status calls = resolve_calls(program, error);
    if (calls != Status::Ok) return calls;
    return program_resolve_labels(program, error);
}


Status ir_gen(ArcState* st, ParseError* error) noexcept {
    if (st == nullptr) return Status::BadArg;
    return ir_gen_tables(&st->ast, &st->program, error);
}

Status ir_gen(Ast* ast, Program* program, ParseError* error) noexcept {
    return ir_gen_tables(ast, program, error);
}

Status ir_typecheck(Program* program, ParseError* error) noexcept {
    if (program == nullptr) return Status::BadArg;
    for (U32 r = 0; r < program->routine_count; ++r) {
        TypeEnv env{};
        if (bind_unit_params(program, program->routine_param_begin[r], program->routine_param_count[r], &env) != Status::Ok) return Status::Full;
        if (bind_unit_defs(program, program->routine_entry[r], &env) != Status::Ok) return Status::Full;
        Status st = typecheck_chain(program, program->routine_entry[r], &env, program->routine_result[r], error);
        if (st != Status::Ok) return st;
    }
    for (U32 s = 0; s < program->sprite_count; ++s) {
        TypeEnv env{};
        if (bind_unit_params(program, program->sprite_param_begin[s], program->sprite_param_count[s], &env) != Status::Ok) return Status::Full;
        if (bind_unit_defs(program, program->sprite_entry[s], &env) != Status::Ok) return Status::Full;
        Status st = typecheck_chain(program, program->sprite_entry[s], &env, static_cast<U8>(Type::Int), error);
        if (st != Status::Ok) return st;
    }
    for (U32 lit = 0; lit < program->atom_count; ++lit) {
        if (program->atom_op[lit] != static_cast<U8>(AtomOp::Int)) continue;
        U8 type = program->atom_kind[lit];
        if ((type != static_cast<U8>(Type::Int) && type != static_cast<U8>(Type::I64)) || program->atom_payload[lit] >= 0) continue;
        Bool used = false;
        Bool allowed = false;
        for (U32 pc = 0; pc < program->stmt_count; ++pc) {
            if (program->stmt_a[pc] == lit || program->stmt_b[pc] == lit || program->stmt_c[pc] == lit) used = true;
            for (U32 a = 0; a < program->stmt_arg_count[pc]; ++a) {
                if (program->arg_atom[program->stmt_arg_begin[pc] + a] == lit) used = true;
            }
            if (program->stmt_a[pc] != lit) continue;
            U8 op = program->stmt_op[pc];
            U8 stype = program->stmt_type[pc];
            if (op == static_cast<U8>(StmtOp::Neg) && (stype == static_cast<U8>(Type::Int) || stype == static_cast<U8>(Type::I64)) && static_cast<U64>(program->atom_payload[lit]) == 0x8000000000000000ull) allowed = true;
            if (op == static_cast<U8>(StmtOp::Cast) && type_is_uint(stype) && literal_fits(program->atom_payload[lit], static_cast<U8>(Type::Int), stype)) allowed = true;
        }
        if (used && !allowed) {
            type_error(error, "integer literal is out of range");
            return Status::Parse;
        }
    }
    return Status::Ok;
}

} // namespace pe
