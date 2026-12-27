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
        Bool created = false;
        SymId id = program_syms(program) == nullptr ? SymId{} : sym_intern_created(program_syms(program), buf, p, &created);
        if (!sym_none(id) && created) return id;
    }
}

static SymId fresh_tmp(Program* program, U32* seq) noexcept { return fresh_named(program, 't', 'm', seq); }

static SymId fresh_label(Program* program, U32* seq) noexcept { return fresh_named(program, 'L', 'b', seq); }

static Void chain_append(Program* program, IrStmtId* head, IrStmtId* tail, IrStmtId stmt) noexcept {
    if (ir_stmt_none(stmt)) return;
    if (ir_stmt_none(*head)) *head = stmt;
    else ir_set_stmt_next(program, *tail, stmt);
    *tail = stmt;
}

static IrAtomId atom_map_get(const IdMap* map, AstExprId expr) noexcept {
    IrAtomId atom = IrAtomId{};
    if (!ast_expr_none(expr)) ast_expr_map_get(map, expr, &atom);
    return atom;
}
static Void atom_map_set(IdMap* map, AstExprId expr, IrAtomId atom) noexcept { ast_expr_map_set(map, expr, &atom); }

static IrAtomId lower_expr(Ast* ast, Program* program, AstExprId expr, IrStmtId* head, IrStmtId* tail, U32* seq) noexcept {
    AstExprList* stack = ast_expr_list_alloc(program_arena(program));
    IdMap* atom = id_map_alloc(program_arena(program));
    IdBitSet* seen = id_bitset_alloc(program_arena(program));
    if (ast_expr_list_init(stack, ast) != Status::Ok || ast_expr_map_init(atom, ast, sizeof(IrAtomId)) != Status::Ok || ast_expr_bits_init(seen, ast) != Status::Ok) return IrAtomId{};
    for (AstExprId e = ast_expr_first(ast); !ast_expr_none(e); e = ast_next_expr(ast, e)) atom_map_set(atom, e, IrAtomId{});
    if (ast_expr_list_push(stack, expr) != Status::Ok) return IrAtomId{};
    while (!ast_expr_list_empty(stack)) {
        AstExprId at = ast_expr_list_peek(stack);
        U8 op = ast_expr_op(ast, at);
        Bool short_circuit = op == static_cast<U8>(ExprOp::Select) || op == static_cast<U8>(ExprOp::LogAnd) || op == static_cast<U8>(ExprOp::LogOr);
        Bool compound = expr_is_bin(op) || expr_is_unary(op) || expr_is_cast(op) || expr_is_sizeof(op) || expr_is_comma(op) || op == static_cast<U8>(ExprOp::Select);
        if (compound && !ast_expr_bits_marked(seen, at)) {
            ast_expr_bits_mark(seen, at);
            if (short_circuit) {
                if (ast_expr_live(ast, ast_expr_a(ast, at)) && ast_expr_list_push(stack, ast_expr_a(ast, at)) != Status::Ok) return IrAtomId{};
                continue;
            }
            if (ast_expr_live(ast, ast_expr_b(ast, at)) && ast_expr_list_push(stack, ast_expr_b(ast, at)) != Status::Ok) return IrAtomId{};
            if (ast_expr_live(ast, ast_expr_a(ast, at)) && ast_expr_list_push(stack, ast_expr_a(ast, at)) != Status::Ok) return IrAtomId{};
            continue;
        }
        ast_expr_list_pop(stack);
        if (!compound) {
            if (op == static_cast<U8>(ExprOp::Int)) {
                IrAtomId made = program_add_atom(program, AtomOp::Int, ast_expr_payload(ast, at));
                program_set_atom_kind(program, made, ir_kind(ast_expr_kind(ast, at)));
                atom_map_set(atom, at, made);
            } else if (op == static_cast<U8>(ExprOp::Float)) {
                IrAtomId made = program_add_atom(program, AtomOp::Float, ast_expr_payload(ast, at));
                program_set_atom_kind(program, made, ir_kind(ast_expr_kind(ast, at)));
                atom_map_set(atom, at, made);
            } else if (op == static_cast<U8>(ExprOp::Bool)) {
                atom_map_set(atom, at, program_add_atom(program, AtomOp::Bool, ast_expr_payload(ast, at)));
            } else if (op == static_cast<U8>(ExprOp::Slot)) {
                IrAtomId made = program_add_atom(program, AtomOp::Slot, 0);
                ir_set_atom_slot(program, made, program_find_slot(program, ast_slot_owner_name(ast, ast_expr_slot(ast, at)), ast_slot_name(ast, ast_expr_slot(ast, at))));
                AstExprId frame = ast_expr_a(ast, at);
                if (ast_expr_live(ast, frame) && ast_expr_op(ast, frame) == static_cast<U8>(ExprOp::Local)) {
                    program_set_atom_frame(program, made, ast_expr_name(ast, frame));
                }
                atom_map_set(atom, at, made);
            } else if (op == static_cast<U8>(ExprOp::Buf)) {
                IrAtomId made = program_add_atom(program, AtomOp::Buf, 0);
                ir_set_atom_buf(program, made, program_find_buf(program, ast_buf_name(ast, ast_expr_buf(ast, at))));
                atom_map_set(atom, at, made);
            } else {
                atom_map_set(atom, at, program_add_local(program, ast_expr_name(ast, at)));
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
        if (op == static_cast<U8>(ExprOp::Sizeof) && !ast_expr_live(ast, ast_expr_a(ast, at))) {
            IrAtomId made = program_add_atom(program, AtomOp::Int, ast_expr_payload(ast, at));
            program_set_atom_kind(program, made, static_cast<U8>(ValKind::Int));
            atom_map_set(atom, at, made);
            continue;
        }
        if (short_circuit) {
            SymId yes_lab = fresh_label(program, seq);
            SymId no_lab = fresh_label(program, seq);
            SymId yes_exit = fresh_label(program, seq);
            SymId no_exit = fresh_label(program, seq);
            SymId join_lab = fresh_label(program, seq);
            IrStmtId br = program_add_stmt(program, StmtOp::Br);
            ir_set_stmt_a_atom(program, br, atom_map_get(atom, ast_expr_a(ast, at)));
            if (program_set_br(program, br, yes_lab, no_lab) != Status::Ok) return IrAtomId{};
            chain_append(program, head, tail, br);

            IrStmtId yes_stmt = program_add_stmt(program, StmtOp::Label);
            ir_set_stmt_dst(program, yes_stmt, yes_lab);
            chain_append(program, head, tail, yes_stmt);
            IrAtomId yes_atom = IrAtomId{};
            if (op == static_cast<U8>(ExprOp::Select)) {
                yes_atom = lower_expr(ast, program, ast_expr_b(ast, at), head, tail, seq);
            } else if (op == static_cast<U8>(ExprOp::LogAnd)) {
                yes_atom = lower_expr(ast, program, ast_expr_b(ast, at), head, tail, seq);
            } else {
                yes_atom = program_add_atom(program, AtomOp::Bool, 1);
            }
            IrStmtId yes_jmp_exit = program_add_stmt(program, StmtOp::Jmp);
            ir_set_stmt_sym(program, yes_jmp_exit, yes_exit);
            chain_append(program, head, tail, yes_jmp_exit);
            IrStmtId yes_exit_stmt = program_add_stmt(program, StmtOp::Label);
            ir_set_stmt_dst(program, yes_exit_stmt, yes_exit);
            chain_append(program, head, tail, yes_exit_stmt);
            IrStmtId yes_jmp_join = program_add_stmt(program, StmtOp::Jmp);
            ir_set_stmt_sym(program, yes_jmp_join, join_lab);
            chain_append(program, head, tail, yes_jmp_join);

            IrStmtId no_stmt = program_add_stmt(program, StmtOp::Label);
            ir_set_stmt_dst(program, no_stmt, no_lab);
            chain_append(program, head, tail, no_stmt);
            IrAtomId no_atom = IrAtomId{};
            if (op == static_cast<U8>(ExprOp::Select)) {
                no_atom = lower_expr(ast, program, ast_expr_select_alt(ast, at), head, tail, seq);
            } else if (op == static_cast<U8>(ExprOp::LogOr)) {
                no_atom = lower_expr(ast, program, ast_expr_b(ast, at), head, tail, seq);
            } else {
                no_atom = program_add_atom(program, AtomOp::Bool, 0);
            }
            IrStmtId no_jmp_exit = program_add_stmt(program, StmtOp::Jmp);
            ir_set_stmt_sym(program, no_jmp_exit, no_exit);
            chain_append(program, head, tail, no_jmp_exit);
            IrStmtId no_exit_stmt = program_add_stmt(program, StmtOp::Label);
            ir_set_stmt_dst(program, no_exit_stmt, no_exit);
            chain_append(program, head, tail, no_exit_stmt);
            IrStmtId no_jmp_join = program_add_stmt(program, StmtOp::Jmp);
            ir_set_stmt_sym(program, no_jmp_join, join_lab);
            chain_append(program, head, tail, no_jmp_join);

            IrStmtId join_stmt = program_add_stmt(program, StmtOp::Label);
            ir_set_stmt_dst(program, join_stmt, join_lab);
            chain_append(program, head, tail, join_stmt);
            SymId tmp = fresh_tmp(program, seq);
            IrStmtId phi = program_add_stmt(program, StmtOp::Phi);
            ir_set_stmt_dst(program, phi, tmp);
            ir_set_stmt_type(program, phi, ir_type(ast_expr_type(ast, at)));
            program_add_phi_pred(program, yes_atom, yes_exit);
            program_add_phi_pred(program, no_atom, no_exit);
            ir_set_stmt_arg_count(program, phi, 2);
            chain_append(program, head, tail, phi);
            atom_map_set(atom, at, program_add_local(program, tmp));
            continue;
        }
        SymId tmp = fresh_tmp(program, seq);
        IrStmtId st = program_add_stmt(program, stmt_op);
        ir_set_stmt_dst(program, st, tmp);
        if (ast_expr_live(ast, ast_expr_a(ast, at))) ir_set_stmt_a_atom(program, st, atom_map_get(atom, ast_expr_a(ast, at)));
        if (ast_expr_live(ast, ast_expr_b(ast, at))) ir_set_stmt_b_atom(program, st, atom_map_get(atom, ast_expr_b(ast, at)));
        if (op == static_cast<U8>(ExprOp::Select)) ir_set_stmt_c_atom(program, st, atom_map_get(atom, ast_expr_select_alt(ast, at)));
        if (op == static_cast<U8>(ExprOp::Sizeof)) ir_set_stmt_c_size(program, st, static_cast<U32>(ast_expr_payload(ast, at)));
        ir_set_stmt_type(program, st, ir_type(ast_expr_type(ast, at)));
        chain_append(program, head, tail, st);
        atom_map_set(atom, at, program_add_local(program, tmp));
    }
    return atom_map_get(atom, expr);
}

static IrStmtId stmt_map_get(const IdMap* map, AstStmtId stmt) noexcept {
    IrStmtId ir = IrStmtId{};
    if (!ast_stmt_none(stmt)) ast_stmt_map_get(map, stmt, &ir);
    return ir;
}
static Void stmt_map_set(IdMap* map, AstStmtId stmt, IrStmtId ir) noexcept { ast_stmt_map_set(map, stmt, &ir); }

static Status ir_lower(ArcState* st, ParseError* error) noexcept {
    if (st == nullptr) return Status::BadArg;
    Ast* ast = arc_ast(st);
    Program* program = arc_program(st);
    if (ast == nullptr || program == nullptr) return Status::BadArg;
    IdMap* map = id_map_alloc(program_arena(program));
    IdMap* body = id_map_alloc(program_arena(program));
    if (ast_stmt_map_init(map, ast, sizeof(IrStmtId)) != Status::Ok || ast_stmt_map_init(body, ast, sizeof(IrStmtId)) != Status::Ok) return Status::Full;
    U32 seq = 0;
    for (AstStmtId i = ast_stmt_first(ast); !ast_stmt_none(i); i = ast_next_stmt(ast, i)) {
        IrStmtId head = IrStmtId{};
        IrStmtId tail = IrStmtId{};
        U8 op = ast_stmt_op(ast, i);
        IrStmtId st = program_add_stmt(program, ir_stmt_op(op));
        if (ir_stmt_none(st)) return Status::Full;
        stmt_map_set(map, i, st);
        stmt_map_set(body, i, st);
        ir_set_stmt_dst(program, st, ast_stmt_dst(ast, i));
        ir_set_stmt_slot(program, st, program_find_slot(program, ast_slot_owner_name(ast, ast_stmt_slot(ast, i)), ast_slot_name(ast, ast_stmt_slot(ast, i))));
        ir_set_stmt_sym(program, st, ast_stmt_sym(ast, i));
        ir_set_stmt_type(program, st, ir_type(ast_stmt_type(ast, i)));
        ir_set_stmt_bt(program, st, ir_bind(ast_stmt_bt(ast, i)));
        ir_set_stmt_flags(program, st, demand_flags(ir_stmt_bt(program, st)));
        ir_set_stmt_c_buf(program, st, program_find_buf(program, ast_buf_name(ast, ast_stmt_c_buf(ast, i))));
        if (op == static_cast<U8>(AstStmtOp::Let) || op == static_cast<U8>(AstStmtOp::Store) || op == static_cast<U8>(AstStmtOp::Halt) || op == static_cast<U8>(AstStmtOp::Return) || op == static_cast<U8>(AstStmtOp::If) || op == static_cast<U8>(AstStmtOp::Br) || op == static_cast<U8>(AstStmtOp::TailFrame) || op == static_cast<U8>(AstStmtOp::BufAlloc) || op == static_cast<U8>(AstStmtOp::BufRealloc)) {
            ir_set_stmt_a_atom(program, st, lower_expr(ast, program, ast_stmt_a_expr(ast, i), &head, &tail, &seq));
        }
        if (op == static_cast<U8>(AstStmtOp::Store)) ir_set_stmt_b_atom(program, st, lower_expr(ast, program, ast_stmt_b_expr(ast, i), &head, &tail, &seq));
        if (op == static_cast<U8>(AstStmtOp::Load) || op == static_cast<U8>(AstStmtOp::AddrStore)) {
            ir_set_stmt_a_atom(program, st, lower_expr(ast, program, ast_stmt_a_expr(ast, i), &head, &tail, &seq));
            ir_set_stmt_b_atom(program, st, lower_expr(ast, program, ast_stmt_b_expr(ast, i), &head, &tail, &seq));
        }
        if (op == static_cast<U8>(AstStmtOp::AddrStore)) ir_set_stmt_c_atom(program, st, lower_expr(ast, program, ast_stmt_c_expr(ast, i), &head, &tail, &seq));
        if (op == static_cast<U8>(AstStmtOp::Call) || op == static_cast<U8>(AstStmtOp::Tail) || op == static_cast<U8>(AstStmtOp::TailFrame) || op == static_cast<U8>(AstStmtOp::Phi)) {
            for (AstArgId arg = ast_stmt_arg_first(ast, i); !ast_arg_none(arg); arg = ast_stmt_arg_next(ast, i, arg)) {
                IrAtomId atom = lower_expr(ast, program, ast_arg_expr(ast, arg), &head, &tail, &seq);
                if (op == static_cast<U8>(AstStmtOp::Phi)) program_add_phi_pred(program, atom, ast_arg_pred(ast, arg));
                else program_add_arg(program, atom);
            }
            ir_set_stmt_arg_count(program, st, ast_stmt_arg_count(ast, i));
        }
        if (!ir_stmt_none(head)) {
            ir_set_stmt_next(program, tail, st);
            stmt_map_set(map, i, head);
        }
        (void)error;
    }
    for (AstStmtId i = ast_stmt_first(ast); !ast_stmt_none(i); i = ast_next_stmt(ast, i)) {
        IrStmtId st = stmt_map_get(body, i);
        if (!ast_stmt_none(ast_stmt_next(ast, i))) ir_set_stmt_next(program, st, stmt_map_get(map, ast_stmt_next(ast, i)));
        if (ast_stmt_op(ast, i) == static_cast<U8>(AstStmtOp::If)) {
            if (!ast_stmt_live(ast, ast_stmt_b_stmt(ast, i)) || !ast_stmt_live(ast, ast_stmt_c_stmt(ast, i))) return Status::Parse;
            ir_set_stmt_b_stmt(program, st, stmt_map_get(map, ast_stmt_b_stmt(ast, i)));
            ir_set_stmt_c_stmt(program, st, stmt_map_get(map, ast_stmt_c_stmt(ast, i)));
        } else if (ast_stmt_op(ast, i) == static_cast<U8>(AstStmtOp::Br)) {
            if (program_set_br(program, st, ast_stmt_sym(ast, i), ast_stmt_dst(ast, i)) != Status::Ok) return Status::Full;
        }
    }
    AstRoutineId ar = ast_routine_first(ast);
    for (IrRoutineId r = ir_routine_first(program); !ir_routine_none(r); r = ir_next_routine(program, r)) {
        AstStmtId entry = ast_routine_entry(ast, ar);
        ir_set_routine_entry(program, r, ast_stmt_none(entry) ? IrStmtId{} : stmt_map_get(map, entry));
        ar = ast_next_routine(ast, ar);
    }
    AstSpriteId as = ast_sprite_first(ast);
    for (IrSpriteId s = ir_sprite_first(program); !ir_sprite_none(s); s = ir_next_sprite(program, s)) {
        AstStmtId entry = ast_sprite_entry(ast, as);
        ir_set_sprite_entry(program, s, ast_stmt_none(entry) ? IrStmtId{} : stmt_map_get(map, entry));
        as = ast_next_sprite(ast, as);
    }
    return Status::Ok;
}

static IrStmtId find_unit_label(const Program* program, IrStmtId entry, SymId name) noexcept {
    IdBitSet* seen = id_bitset_alloc(program_arena(program));
    IrStmtList* stack = ir_stmt_list_alloc(program_arena(program));
    if (ir_stmt_list_init(stack, program) != Status::Ok || ir_stmt_bits_init(seen, program) != Status::Ok) return IrStmtId{};
    if (!ir_stmt_none(entry) && ir_stmt_list_push(stack, entry) != Status::Ok) return IrStmtId{};
    IrStmtId found = IrStmtId{};
    while (!ir_stmt_list_empty(stack)) {
        IrStmtId pc = ir_stmt_list_pop(stack);
        if (!ir_stmt_live(program, pc) || ir_stmt_bits_marked(seen, pc)) continue;
        ir_stmt_bits_mark(seen, pc);
        U8 op = ir_stmt_op(program, pc);
        if (op == static_cast<U8>(StmtOp::Label) && ir_stmt_dst(program, pc) == name) {
            if (!ir_stmt_none(found) && found != pc) return IrStmtId{};
            found = pc;
        }
        if (op == static_cast<U8>(StmtOp::If)) {
            IrStmtId then_pc = ir_stmt_b_stmt(program, pc);
            IrStmtId else_pc = ir_stmt_c_stmt(program, pc);
            if (ir_stmt_live(program, then_pc) && !ir_stmt_bits_marked(seen, then_pc) && ir_stmt_list_push(stack, then_pc) != Status::Ok) return IrStmtId{};
            if (ir_stmt_live(program, else_pc) && !ir_stmt_bits_marked(seen, else_pc) && ir_stmt_list_push(stack, else_pc) != Status::Ok) return IrStmtId{};
        } else if ((op == static_cast<U8>(StmtOp::Br) || op == static_cast<U8>(StmtOp::Jmp)) && ir_stmt_live(program, ir_stmt_b_stmt(program, pc)) && ir_stmt_op(program, ir_stmt_b_stmt(program, pc)) == static_cast<U8>(StmtOp::Label)) {
            IrStmtId then_pc = ir_stmt_b_stmt(program, pc);
            if (!ir_stmt_bits_marked(seen, then_pc) && ir_stmt_list_push(stack, then_pc) != Status::Ok) return IrStmtId{};
            IrStmtId else_pc = ir_stmt_c_stmt(program, pc);
            if (op == static_cast<U8>(StmtOp::Br) && ir_stmt_live(program, else_pc) && !ir_stmt_bits_marked(seen, else_pc) && ir_stmt_list_push(stack, else_pc) != Status::Ok) return IrStmtId{};
        }
        IrStmtId next = ir_stmt_next(program, pc);
        if (!ir_stmt_none(next) && ir_stmt_live(program, next) && !ir_stmt_bits_marked(seen, next) && ir_stmt_list_push(stack, next) != Status::Ok) return IrStmtId{};
    }
    return found;
}

static Status resolve_calls(ArcState* st, ParseError* error) noexcept {
    if (st == nullptr) return Status::BadArg;
    Program* program = arc_program(st);
    if (program == nullptr) return Status::BadArg;
    for (IrStmtId i = ir_stmt_first(program); !ir_stmt_none(i); i = ir_next_stmt(program, i)) {
        U8 op = ir_stmt_op(program, i);
        if (op == static_cast<U8>(StmtOp::Call)) {
            if (!ir_sprite_none(program_find_sprite(program, ir_stmt_sym(program, i)))) {
                type_error(error, "sprite calls must use tail");
                return Status::Parse;
            }
            IrRoutineId routine = program_find_routine(program, ir_stmt_sym(program, i));
            if (ir_routine_none(routine)) {
                type_error(error, "unknown routine");
                return Status::Parse;
            }
            ir_set_stmt_c_routine(program, i, routine);
        } else if (op == static_cast<U8>(StmtOp::Let) && ir_stmt_type(program, i) == static_cast<U8>(Type::Frame)) {
            IrClassId cls = program_find_class(program, ir_stmt_sym(program, i));
            if (ir_class_none(cls)) {
                type_error(error, "unknown sprite class");
                return Status::Parse;
            }
            ir_set_stmt_c_class(program, i, cls);
        } else if (op == static_cast<U8>(StmtOp::Alloc)) {
            IrClassId cls = program_find_class(program, ir_stmt_sym(program, i));
            if (ir_class_none(cls)) {
                type_error(error, "unknown sprite class");
                return Status::Parse;
            }
            ir_set_stmt_c_class(program, i, cls);
        } else if (op == static_cast<U8>(StmtOp::Frame) || op == static_cast<U8>(StmtOp::Tail)) {
            IrSpriteId sprite = program_find_sprite(program, ir_stmt_sym(program, i));
            if (ir_sprite_none(sprite) && op == static_cast<U8>(StmtOp::Tail)) {
                ir_set_stmt_op(program, i, static_cast<U8>(StmtOp::TailFrame));
                ir_set_stmt_a_atom(program, i, program_add_local(program, ir_stmt_sym(program, i)));
                ir_set_stmt_c_sprite(program, i, IrSpriteId{});
                continue;
            }
            if (ir_sprite_none(sprite)) {
                type_error(error, "unknown sprite");
                return Status::Parse;
            }
            ir_set_stmt_c_sprite(program, i, sprite);
        }
    }
    return Status::Ok;
}

static Status resolve_unit_labels(Program* program, IrStmtId entry, ParseError* error) noexcept {
    IdBitSet* seen = id_bitset_alloc(program_arena(program));
    IrStmtList* stack = ir_stmt_list_alloc(program_arena(program));
    if (ir_stmt_list_init(stack, program) != Status::Ok || ir_stmt_bits_init(seen, program) != Status::Ok) return Status::Full;
    if (!ir_stmt_none(entry) && ir_stmt_list_push(stack, entry) != Status::Ok) return Status::Full;
    while (!ir_stmt_list_empty(stack)) {
        IrStmtId pc = ir_stmt_list_pop(stack);
        if (!ir_stmt_live(program, pc) || ir_stmt_bits_marked(seen, pc)) continue;
        ir_stmt_bits_mark(seen, pc);
        U8 op = ir_stmt_op(program, pc);
        if (op == static_cast<U8>(StmtOp::Jmp)) {
            IrStmtId target = IrStmtId{};
            if (!sym_none(ir_stmt_sym(program, pc))) target = find_unit_label(program, entry, ir_stmt_sym(program, pc));
            IrStmtId maybe = ir_stmt_b_stmt(program, pc);
            if (ir_stmt_none(target) && ir_stmt_live(program, maybe) && ir_stmt_op(program, maybe) == static_cast<U8>(StmtOp::Label)) target = maybe;
            if (ir_stmt_none(target)) {
                type_error(error, "unknown jump label");
                return Status::Parse;
            }
            ir_set_stmt_b_stmt(program, pc, target);
            if (ir_stmt_live(program, target) && !ir_stmt_bits_marked(seen, target) && ir_stmt_list_push(stack, target) != Status::Ok) return Status::Full;
        } else if (op == static_cast<U8>(StmtOp::Br)) {
            IrStmtId then_pc = IrStmtId{};
            IrStmtId else_pc = IrStmtId{};
            if (ir_stmt_arg_count(program, pc) == 2) {
                then_pc = find_unit_label(program, entry, ir_arg_pred_name(program, ir_stmt_arg_begin(program, pc)));
                else_pc = find_unit_label(program, entry, ir_arg_pred_name(program, ir_stmt_arg_second(program, pc)));
            } else {
                IrStmtId maybe_then = ir_stmt_b_stmt(program, pc);
                IrStmtId maybe_else = ir_stmt_c_stmt(program, pc);
                if (ir_stmt_live(program, maybe_then) && ir_stmt_op(program, maybe_then) == static_cast<U8>(StmtOp::Label)) then_pc = maybe_then;
                else then_pc = find_unit_label(program, entry, ir_stmt_sym(program, pc));
                if (ir_stmt_live(program, maybe_else) && ir_stmt_op(program, maybe_else) == static_cast<U8>(StmtOp::Label)) else_pc = maybe_else;
                else else_pc = find_unit_label(program, entry, ir_stmt_dst(program, pc));
            }
            if (ir_stmt_none(then_pc) || ir_stmt_none(else_pc)) {
                type_error(error, "unknown branch label");
                return Status::Parse;
            }
            ir_set_stmt_b_stmt(program, pc, then_pc);
            ir_set_stmt_c_stmt(program, pc, else_pc);
            if (ir_stmt_live(program, then_pc) && !ir_stmt_bits_marked(seen, then_pc) && ir_stmt_list_push(stack, then_pc) != Status::Ok) return Status::Full;
            if (ir_stmt_live(program, else_pc) && !ir_stmt_bits_marked(seen, else_pc) && ir_stmt_list_push(stack, else_pc) != Status::Ok) return Status::Full;
        } else if (op == static_cast<U8>(StmtOp::Phi)) {
            for (IrArgId at = ir_stmt_arg_first(program, pc); !ir_arg_none(at); at = ir_stmt_arg_next(program, pc, at)) {
                SymId pred_name = ir_arg_pred_name(program, at);
                IrStmtId pred = IrStmtId{};
                if (!sym_none(pred_name)) {
                    pred = find_unit_label(program, entry, pred_name);
                    if (ir_stmt_none(pred)) {
                        if (program_syms(program) == nullptr || !sym_is(program_syms(program), pred_name, "entry", 5)) {
                            type_error(error, "unknown phi predecessor");
                            return Status::Parse;
                        }
                    }
                }
                ir_set_arg_pred(program, at, pred);
            }
        }
        if (op == static_cast<U8>(StmtOp::If)) {
            IrStmtId then_pc = ir_stmt_b_stmt(program, pc);
            IrStmtId else_pc = ir_stmt_c_stmt(program, pc);
            if (ir_stmt_live(program, then_pc) && !ir_stmt_bits_marked(seen, then_pc) && ir_stmt_list_push(stack, then_pc) != Status::Ok) return Status::Full;
            if (ir_stmt_live(program, else_pc) && !ir_stmt_bits_marked(seen, else_pc) && ir_stmt_list_push(stack, else_pc) != Status::Ok) return Status::Full;
        }
        IrStmtId next = ir_stmt_next(program, pc);
        if (!ir_stmt_none(next) && ir_stmt_live(program, next) && !ir_stmt_bits_marked(seen, next)) {
            if (ir_stmt_list_push(stack, next) != Status::Ok) return Status::Full;
        }
    }
    return Status::Ok;
}

static Status resolve_labels_tables(Program* program, ParseError* error) noexcept {
    if (program == nullptr) return Status::BadArg;
    for (IrRoutineId r = ir_routine_first(program); !ir_routine_none(r); r = ir_next_routine(program, r)) {
        Status status = resolve_unit_labels(program, ir_routine_entry(program, r), error);
        if (status != Status::Ok) return status;
    }
    for (IrSpriteId s = ir_sprite_first(program); !ir_sprite_none(s); s = ir_next_sprite(program, s)) {
        Status status = resolve_unit_labels(program, ir_sprite_entry(program, s), error);
        if (status != Status::Ok) return status;
    }
    return Status::Ok;
}

Status program_resolve_labels(ArcState* st, ParseError* error) noexcept {
    if (st == nullptr) return Status::BadArg;
    return resolve_labels_tables(arc_program(st), error);
}

Status residual_resolve_labels(ArcState* st, ParseError* error) noexcept {
    if (st == nullptr) return Status::BadArg;
    return resolve_labels_tables(arc_residual(st), error);
}

struct TypeEnv {
    SymId* name;
    U8* type;
    IrClassId* cls;
    U32 count;
    U32 cap;
};

static Status type_env_bind(Program* program, TypeEnv* env, SymId name, U8 type) noexcept {
    if (env->count == env->cap) {
        U32 cap = env->cap == 0 ? 8u : env->cap * 2u;
        SymId* names = static_cast<SymId*>(arena_alloc(program_arena(program), sizeof(SymId) * cap, 4));
        U8* types = static_cast<U8*>(arena_alloc(program_arena(program), cap, 1));
        IrClassId* classes = static_cast<IrClassId*>(arena_alloc(program_arena(program), sizeof(IrClassId) * cap, 4));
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
    env->cls[env->count] = IrClassId{};
    env->count += 1;
    return Status::Ok;
}

static Bool type_env_get_class(const TypeEnv* env, SymId name, IrClassId* cls) noexcept {
    for (U32 i = env->count; i > 0; --i) {
        if (env->name[i - 1u] == name) {
            *cls = env->cls[i - 1u];
            return !ir_class_none(*cls);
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

static Bool atom_type(const Program* program, const TypeEnv* env, IrAtomId atom, U8* type) noexcept {
    if (!ir_atom_live(program, atom)) return false;
    U8 op = ir_atom_op(program, atom);
    if (op == static_cast<U8>(AtomOp::Int) || op == static_cast<U8>(AtomOp::Float)) {
        *type = ir_atom_kind(program, atom);
        return true;
    }
    if (op == static_cast<U8>(AtomOp::Bool)) {
        *type = static_cast<U8>(Type::Bool);
        return true;
    }
    if (op == static_cast<U8>(AtomOp::Slot)) {
        IrSlotId slot = ir_atom_slot(program, atom);
        if (!ir_slot_live(program, slot)) return false;
        U8 frame_type = 0;
        IrClassId frame_class = IrClassId{};
        if (sym_none(ir_atom_frame(program, atom)) || !type_env_get(env, ir_atom_frame(program, atom), &frame_type) || frame_type != static_cast<U8>(Type::Frame)) return false;
        if (!type_env_get_class(env, ir_atom_frame(program, atom), &frame_class) || frame_class != ir_slot_class(program, slot)) return false;
        *type = ir_slot_type(program, slot);
        return true;
    }
    if (op == static_cast<U8>(AtomOp::Local)) return type_env_get(env, ir_atom_name(program, atom), type);
    if (op == static_cast<U8>(AtomOp::Buf)) {
        IrBufId buf = ir_atom_buf(program, atom);
        if (!ir_buf_live(program, buf)) return false;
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

static Void coerce_literal(Program* program, IrAtomId atom, U8 want) noexcept {
    if (!ir_atom_live(program, atom)) return;
    U8 op = ir_atom_op(program, atom);
    if (op != static_cast<U8>(AtomOp::Int) && op != static_cast<U8>(AtomOp::Float)) return;
    if (ir_atom_kind(program, atom) == type_kind(want)) return;
    if (!literal_fits(ir_atom_payload(program, atom), ir_atom_kind(program, atom), want)) return;
    if (type_is_float(want)) {
        Value in{ir_atom_payload(program, atom), ir_atom_kind(program, atom)};
        Value out{};
        if (!num_cast(in, want, &out)) return;
        ir_set_atom_op(program, atom, static_cast<U8>(AtomOp::Float));
        ir_set_atom_payload(program, atom, out.data);
        ir_set_atom_kind(program, atom, out.kind);
        return;
    }
    ir_set_atom_kind(program, atom, type_kind(want));
}

static Bool atom_assignable(const Program* program, const TypeEnv* env, IrAtomId atom, U8 want) noexcept {
    U8 got = 0;
    if (!atom_type(program, env, atom, &got)) return false;
    if (ir_atom_live(program, atom) && (ir_atom_op(program, atom) == static_cast<U8>(AtomOp::Int) || ir_atom_op(program, atom) == static_cast<U8>(AtomOp::Float))) {
        return literal_fits(ir_atom_payload(program, atom), got, want);
    }
    if (got == want) return true;
    return type_assignable(got, want);
}

static Bool atom_is_literal(const Program* program, IrAtomId atom) noexcept {
    if (!ir_atom_live(program, atom)) return false;
    U8 op = ir_atom_op(program, atom);
    return op == static_cast<U8>(AtomOp::Int) || op == static_cast<U8>(AtomOp::Float);
}

static IrStmtId local_definition(const Program* program, SymId name) noexcept {
    for (IrStmtId pc = ir_stmt_first(program); !ir_stmt_none(pc); pc = ir_next_stmt(program, pc)) {
        U8 op = ir_stmt_op(program, pc);
        if (op == static_cast<U8>(StmtOp::Label) || op == static_cast<U8>(StmtOp::Store) || op == static_cast<U8>(StmtOp::AddrStore)) continue;
        if (ir_stmt_dst(program, pc) == name) return pc;
    }
    return IrStmtId{};
}

static Bool fit_atom(Program* program, const TypeEnv* env, IrAtomId atom, U8 want, U32 depth) noexcept {
    if (depth > 4096u) return false;
    if (atom_assignable(program, env, atom, want)) {
        coerce_literal(program, atom, want);
        return true;
    }
    if (!ir_atom_live(program, atom) || ir_atom_op(program, atom) != static_cast<U8>(AtomOp::Local)) return false;
    IrStmtId def = local_definition(program, ir_atom_name(program, atom));
    if (ir_stmt_none(def)) return false;
    U8 op = ir_stmt_op(program, def);
    Bool integer_fit = op == static_cast<U8>(StmtOp::Mod) || op == static_cast<U8>(StmtOp::Shl) || op == static_cast<U8>(StmtOp::Shr) || op == static_cast<U8>(StmtOp::BitAnd) || op == static_cast<U8>(StmtOp::BitXor) || op == static_cast<U8>(StmtOp::BitOr) || op == static_cast<U8>(StmtOp::BitNot);
    if (op == static_cast<U8>(StmtOp::Neg) && (want == static_cast<U8>(Type::Int) || want == static_cast<U8>(Type::I64))) {
        IrAtomId inner = ir_stmt_a_atom(program, def);
        if (ir_atom_live(program, inner) && ir_atom_op(program, inner) == static_cast<U8>(AtomOp::Int) && ir_atom_payload(program, inner) < 0 && static_cast<U64>(ir_atom_payload(program, inner)) == 0x8000000000000000ull) {
            ir_set_atom_kind(program, inner, type_kind(want));
            ir_set_stmt_type(program, def, want);
            return true;
        }
    }
    if (stmt_is_num_fit(op) && type_is_num(want) && (!integer_fit || type_is_int(want))) {
        if (!fit_atom(program, env, ir_stmt_a_atom(program, def), want, depth + 1u)) return false;
        if (stmt_is_bin(op) && !fit_atom(program, env, ir_stmt_b_atom(program, def), want, depth + 1u)) return false;
        ir_set_stmt_type(program, def, want);
        return true;
    }
    if (op == static_cast<U8>(StmtOp::Select)) {
        if (!fit_atom(program, env, ir_stmt_b_atom(program, def), want, depth + 1u)) return false;
        if (!fit_atom(program, env, ir_stmt_c_atom(program, def), want, depth + 1u)) return false;
        ir_set_stmt_type(program, def, want);
        return true;
    }
    if (op == static_cast<U8>(StmtOp::Comma)) return fit_atom(program, env, ir_stmt_b_atom(program, def), want, depth + 1u);
    return false;
}

static Bool addr_type(U8 type) noexcept { return type == static_cast<U8>(Type::Addr) || type == static_cast<U8>(Type::Frame) || type == static_cast<U8>(Type::Buffer); }

static Status typecheck_one(Program* program, IrStmtId pc, const TypeEnv* env, U8 result, ParseError* error, IrStmtId* next_a, IrStmtId* next_b, Bool* stop) noexcept {
    *next_a = IrStmtId{};
    *next_b = IrStmtId{};
    *stop = false;
    U8 op = ir_stmt_op(program, pc);
    if (op == static_cast<U8>(StmtOp::Label)) {
        *next_a = ir_stmt_next(program, pc);
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
        U8 cond = 0;
        if (!atom_type(program, env, ir_stmt_a_atom(program, pc), &cond) || cond != static_cast<U8>(Type::Bool)) {
            type_error(error, "condition must be bool");
            return Status::Parse;
        }
        *next_a = ir_stmt_b_stmt(program, pc);
        *next_b = ir_stmt_c_stmt(program, pc);
        *stop = true;
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::Jmp)) {
        if (!ir_stmt_live(program, ir_stmt_b_stmt(program, pc))) {
            type_error(error, "unknown jump label");
            return Status::Parse;
        }
        *next_a = ir_stmt_b_stmt(program, pc);
        *stop = true;
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::Let) || stmt_is_bin(op) || stmt_is_unary(op) || stmt_is_cast(op) || stmt_is_sizeof(op) || stmt_is_comma(op) || op == static_cast<U8>(StmtOp::Select) || op == static_cast<U8>(StmtOp::Call) || op == static_cast<U8>(StmtOp::Alloc) || op == static_cast<U8>(StmtOp::Load) || op == static_cast<U8>(StmtOp::Phi)) {
        if (op == static_cast<U8>(StmtOp::Let)) {
            U8 got = 0;
            if (atom_type(program, env, ir_stmt_a_atom(program, pc), &got) && got == static_cast<U8>(Type::Buffer)) {
                type_error(error, "buffer handle cannot be captured");
                return Status::Parse;
            }
            if (!fit_atom(program, env, ir_stmt_a_atom(program, pc), ir_stmt_type(program, pc), 0)) {
                type_error(error, "local initializer does not match its type");
                return Status::Parse;
            }
        }
        if (stmt_is_unary(op)) {
            U8 a = 0;
            if (!atom_type(program, env, ir_stmt_a_atom(program, pc), &a)) {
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
            ir_set_stmt_type(program, pc, op == static_cast<U8>(StmtOp::Not) ? static_cast<U8>(Type::Bool) : a);
        }
        if (op == static_cast<U8>(StmtOp::Select)) {
            U8 cond = 0;
            U8 yes = 0;
            U8 no = 0;
            if (!atom_type(program, env, ir_stmt_a_atom(program, pc), &cond) || cond != static_cast<U8>(Type::Bool) || !atom_type(program, env, ir_stmt_b_atom(program, pc), &yes) || !atom_type(program, env, ir_stmt_c_atom(program, pc), &no)) {
                type_error(error, "conditional expression types do not match");
                return Status::Parse;
            }
            U8 want = yes;
            if (yes != no) {
                if (fit_atom(program, env, ir_stmt_c_atom(program, pc), yes, 0)) want = yes;
                else if (fit_atom(program, env, ir_stmt_b_atom(program, pc), no, 0)) want = no;
                else {
                    type_error(error, "conditional expression types do not match");
                    return Status::Parse;
                }
            }
            ir_set_stmt_type(program, pc, want);
        }
        if (stmt_is_cast(op)) {
            U8 from = 0;
            if (!atom_type(program, env, ir_stmt_a_atom(program, pc), &from)) {
                type_error(error, "unknown value");
                return Status::Parse;
            }
            Bool ident_addr = from == ir_stmt_type(program, pc) && (from == static_cast<U8>(Type::Addr) || from == static_cast<U8>(Type::Frame));
            Bool from_ok = type_is_num(from) || from == static_cast<U8>(Type::Bool) || ident_addr;
            Bool want_ok = type_is_num(ir_stmt_type(program, pc)) || ir_stmt_type(program, pc) == static_cast<U8>(Type::Bool) || ident_addr;
            if (!from_ok || !want_ok) {
                type_error(error, "cast types are incompatible");
                return Status::Parse;
            }
        }
        if (stmt_is_sizeof(op)) {
            U8 from = 0;
            if (!ir_atom_none(ir_stmt_a_atom(program, pc)) && !atom_type(program, env, ir_stmt_a_atom(program, pc), &from)) {
                type_error(error, "unknown value");
                return Status::Parse;
            }
            ir_set_stmt_type(program, pc, static_cast<U8>(Type::Int));
        }
        if (stmt_is_comma(op)) {
            U8 left = 0;
            U8 right = 0;
            if (!atom_type(program, env, ir_stmt_a_atom(program, pc), &left) || !atom_type(program, env, ir_stmt_b_atom(program, pc), &right)) {
                type_error(error, "unknown value");
                return Status::Parse;
            }
            ir_set_stmt_type(program, pc, right);
        }
        if (op == static_cast<U8>(StmtOp::LogAnd) || op == static_cast<U8>(StmtOp::LogOr)) {
            U8 a = 0;
            U8 b = 0;
            if (!atom_type(program, env, ir_stmt_a_atom(program, pc), &a) || !atom_type(program, env, ir_stmt_b_atom(program, pc), &b) || a != static_cast<U8>(Type::Bool) || b != static_cast<U8>(Type::Bool)) {
                type_error(error, "logical operands must be bool");
                return Status::Parse;
            }
            ir_set_stmt_type(program, pc, static_cast<U8>(Type::Bool));
        }
        if (stmt_is_bin(op) && op != static_cast<U8>(StmtOp::Eq) && op != static_cast<U8>(StmtOp::Ne) && op != static_cast<U8>(StmtOp::LogAnd) && op != static_cast<U8>(StmtOp::LogOr)) {
            U8 a = 0;
            U8 b = 0;
            Bool integer_only = op == static_cast<U8>(StmtOp::Mod) || op == static_cast<U8>(StmtOp::Shl) || op == static_cast<U8>(StmtOp::Shr) || op == static_cast<U8>(StmtOp::BitAnd) || op == static_cast<U8>(StmtOp::BitXor) || op == static_cast<U8>(StmtOp::BitOr);
            if (!atom_type(program, env, ir_stmt_a_atom(program, pc), &a) || !atom_type(program, env, ir_stmt_b_atom(program, pc), &b) || (integer_only ? (!type_is_int(a) || !type_is_int(b)) : (!type_is_num(a) || !type_is_num(b)))) {
                type_error(error, integer_only ? "integer operands required" : "arithmetic operands must be numeric");
                return Status::Parse;
            }
            U8 want = 0;
            if (!atom_is_literal(program, ir_stmt_a_atom(program, pc)) && type_is_num(a) && fit_atom(program, env, ir_stmt_b_atom(program, pc), a, 0)) want = a;
            else if (!atom_is_literal(program, ir_stmt_b_atom(program, pc)) && type_is_num(b) && fit_atom(program, env, ir_stmt_a_atom(program, pc), b, 0)) want = b;
            else if (a == b && type_is_num(a)) want = a;
            else if (fit_atom(program, env, ir_stmt_a_atom(program, pc), a, 0) && fit_atom(program, env, ir_stmt_b_atom(program, pc), a, 0)) want = a;
            else {
                type_error(error, "arithmetic operands must have the same numeric type");
                return Status::Parse;
            }
            if (!stmt_is_cmp(op)) ir_set_stmt_type(program, pc, want);
            else ir_set_stmt_type(program, pc, static_cast<U8>(Type::Bool));
        }
        if (op == static_cast<U8>(StmtOp::Eq) || op == static_cast<U8>(StmtOp::Ne)) {
            U8 a = 0;
            U8 b = 0;
            if (!atom_type(program, env, ir_stmt_a_atom(program, pc), &a) || !atom_type(program, env, ir_stmt_b_atom(program, pc), &b)) {
                type_error(error, "equality operands must have the same primitive type");
                return Status::Parse;
            }
            U8 want = a;
            if (atom_is_literal(program, ir_stmt_a_atom(program, pc))) want = b;
            if (!fit_atom(program, env, ir_stmt_a_atom(program, pc), want, 0) || !fit_atom(program, env, ir_stmt_b_atom(program, pc), want, 0)) {
                type_error(error, "equality operands must have the same primitive type");
                return Status::Parse;
            }
        }
        if (op == static_cast<U8>(StmtOp::Call)) {
            IrRoutineId routine = ir_stmt_c_routine(program, pc);
            if (!ir_routine_live(program, routine) || ir_stmt_arg_count(program, pc) != ir_routine_param_count(program, routine)) {
                type_error(error, "routine call does not match its arguments");
                return Status::Parse;
            }
            IrParamId want_param = ir_routine_param_first(program, routine);
            for (IrArgId arg = ir_stmt_arg_first(program, pc); !ir_arg_none(arg); arg = ir_stmt_arg_next(program, pc, arg)) {
                U8 want = ir_param_type(program, want_param);
                want_param = ir_routine_param_next(program, routine, want_param);
                if (!fit_atom(program, env, ir_arg_atom(program, arg), want, 0)) {
                    type_error(error, "argument type does not match");
                    return Status::Parse;
                }
            }
            if (ir_stmt_type(program, pc) != ir_routine_result(program, routine)) {
                type_error(error, "routine result does not match the local type");
                return Status::Parse;
            }
        }
        if (op == static_cast<U8>(StmtOp::Load)) {
            U8 addr = 0;
            U8 off = 0;
            if (!atom_type(program, env, ir_stmt_a_atom(program, pc), &addr) || !addr_type(addr)) {
                type_error(error, "load address must be addr, frame, or buffer");
                return Status::Parse;
            }
            if (!fit_atom(program, env, ir_stmt_b_atom(program, pc), static_cast<U8>(Type::Int), 0) || !atom_type(program, env, ir_stmt_b_atom(program, pc), &off) || !type_is_int(off)) {
                type_error(error, "load offset must be int");
                return Status::Parse;
            }
        }
        if (op == static_cast<U8>(StmtOp::Phi)) {
            if (ir_stmt_arg_count(program, pc) == 0) {
                type_error(error, "phi must name at least one predecessor");
                return Status::Parse;
            }
            for (IrArgId at = ir_stmt_arg_first(program, pc); !ir_arg_none(at); at = ir_stmt_arg_next(program, pc, at)) {
                if (!fit_atom(program, env, ir_arg_atom(program, at), ir_stmt_type(program, pc), 0)) {
                    type_error(error, "phi argument type does not match");
                    return Status::Parse;
                }
            }
        }
        *next_a = ir_stmt_next(program, pc);
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::Store)) {
        IrSlotId slot = ir_stmt_slot(program, pc);
        if (!ir_slot_live(program, slot) || !fit_atom(program, env, ir_stmt_a_atom(program, pc), ir_slot_type(program, slot), 0)) {
            type_error(error, "store type does not match the variable");
            return Status::Parse;
        }
        U8 frame_type = 0;
        IrClassId frame_class = IrClassId{};
        IrAtomId frame_atom = ir_stmt_b_atom(program, pc);
        if (!ir_atom_live(program, frame_atom) || ir_atom_op(program, frame_atom) != static_cast<U8>(AtomOp::Local)) {
            type_error(error, "sprite variable must name a frame instance");
            return Status::Parse;
        }
        SymId frame_name = ir_atom_name(program, frame_atom);
        if (!atom_type(program, env, frame_atom, &frame_type) || frame_type != static_cast<U8>(Type::Frame) || !type_env_get_class(env, frame_name, &frame_class) || frame_class != ir_slot_class(program, slot)) {
            type_error(error, "sprite variable must name a frame instance");
            return Status::Parse;
        }
        *next_a = ir_stmt_next(program, pc);
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::AddrStore)) {
        U8 addr = 0;
        U8 off = 0;
        U8 value = 0;
        if (!atom_type(program, env, ir_stmt_a_atom(program, pc), &addr) || !addr_type(addr)) {
            type_error(error, "store address must be addr, frame, or buffer");
            return Status::Parse;
        }
        if (!fit_atom(program, env, ir_stmt_b_atom(program, pc), static_cast<U8>(Type::Int), 0) || !atom_type(program, env, ir_stmt_b_atom(program, pc), &off) || !type_is_int(off)) {
            type_error(error, "store offset must be int");
            return Status::Parse;
        }
        if (!atom_type(program, env, ir_stmt_c_atom(program, pc), &value)) {
            type_error(error, "unknown value");
            return Status::Parse;
        }
        if (value == static_cast<U8>(Type::Buffer)) {
            type_error(error, "buffer handle cannot be stored");
            return Status::Parse;
        }
        if (!fit_atom(program, env, ir_stmt_c_atom(program, pc), value, 0)) {
            type_error(error, "unknown value");
            return Status::Parse;
        }
        ir_set_stmt_type(program, pc, value);
        *next_a = ir_stmt_next(program, pc);
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame)) {
        if (op == static_cast<U8>(StmtOp::Tail)) {
            IrSpriteId sprite = ir_stmt_c_sprite(program, pc);
            if (!ir_sprite_live(program, sprite) || ir_stmt_arg_count(program, pc) != ir_sprite_param_count(program, sprite)) {
                type_error(error, "sprite call does not match its arguments");
                return Status::Parse;
            }
            IrParamId want_param = ir_sprite_param_first(program, sprite);
            for (IrArgId arg = ir_stmt_arg_first(program, pc); !ir_arg_none(arg); arg = ir_stmt_arg_next(program, pc, arg)) {
                U8 want = ir_param_type(program, want_param);
                want_param = ir_sprite_param_next(program, sprite, want_param);
                if (!fit_atom(program, env, ir_arg_atom(program, arg), want, 0)) {
                    type_error(error, "argument type does not match");
                    return Status::Parse;
                }
            }
        } else {
            U8 target = 0;
            if (!atom_type(program, env, ir_stmt_a_atom(program, pc), &target) || target != static_cast<U8>(Type::Frame)) {
                type_error(error, "tail target must be a frame instance");
                return Status::Parse;
            }
            if (ir_stmt_arg_count(program, pc) == 0) {
                type_error(error, "sprite call must pass a frame instance");
                return Status::Parse;
            }
            U8 first = 0;
            if (!atom_type(program, env, ir_arg_atom(program, ir_stmt_arg_begin(program, pc)), &first) || first != static_cast<U8>(Type::Frame)) {
                type_error(error, "argument type does not match");
                return Status::Parse;
            }
        }
        *stop = true;
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufRealloc)) {
        U8 size = 0;
        if (!ir_buf_live(program, ir_stmt_c_buf(program, pc))) {
            type_error(error, "unknown buffer");
            return Status::Parse;
        }
        if (!fit_atom(program, env, ir_stmt_a_atom(program, pc), static_cast<U8>(Type::Int), 0) || !atom_type(program, env, ir_stmt_a_atom(program, pc), &size) || !type_is_int(size)) {
            type_error(error, "buffer size must be int");
            return Status::Parse;
        }
        *next_a = ir_stmt_next(program, pc);
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::BufFree)) {
        if (!ir_buf_live(program, ir_stmt_c_buf(program, pc))) {
            type_error(error, "unknown buffer");
            return Status::Parse;
        }
        *next_a = ir_stmt_next(program, pc);
        return Status::Ok;
    }
    if (op == static_cast<U8>(StmtOp::Return) || op == static_cast<U8>(StmtOp::Halt)) {
        U8 got = 0;
        if (!atom_type(program, env, ir_stmt_a_atom(program, pc), &got)) {
            type_error(error, "unknown value");
            return Status::Parse;
        }
        if (got == static_cast<U8>(Type::Buffer)) {
            type_error(error, "buffer handle cannot be captured");
            return Status::Parse;
        }
        if (op == static_cast<U8>(StmtOp::Return) && !fit_atom(program, env, ir_stmt_a_atom(program, pc), result, 0)) {
            type_error(error, "return type does not match the routine");
            return Status::Parse;
        }
        *stop = true;
        return Status::Ok;
    }
    type_error(error, "unknown statement");
    return Status::Parse;
}

static Status bind_unit_defs(Program* program, IrStmtId entry, TypeEnv* env) noexcept {
    IdBitSet* seen = id_bitset_alloc(program_arena(program));
    IrStmtList* stack = ir_stmt_list_alloc(program_arena(program));
    if (ir_stmt_list_init(stack, program) != Status::Ok || ir_stmt_bits_init(seen, program) != Status::Ok) return Status::Full;
    if (!ir_stmt_none(entry) && ir_stmt_list_push(stack, entry) != Status::Ok) return Status::Full;
    while (!ir_stmt_list_empty(stack)) {
        IrStmtId pc = ir_stmt_list_pop(stack);
        if (!ir_stmt_live(program, pc) || ir_stmt_bits_marked(seen, pc)) continue;
        ir_stmt_bits_mark(seen, pc);
        U8 op = ir_stmt_op(program, pc);
        if (!sym_none(ir_stmt_dst(program, pc)) && op != static_cast<U8>(StmtOp::Label) && op != static_cast<U8>(StmtOp::Store) && op != static_cast<U8>(StmtOp::Br)) {
            U8 have = 0;
            if (!type_env_get(env, ir_stmt_dst(program, pc), &have)) {
                if (type_env_bind(program, env, ir_stmt_dst(program, pc), ir_stmt_type(program, pc)) != Status::Ok) return Status::Full;
                if (ir_stmt_type(program, pc) == static_cast<U8>(Type::Frame) && env->count != 0) env->cls[env->count - 1u] = ir_stmt_c_class(program, pc);
            }
        }
        if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
            if (ir_stmt_list_push(stack, ir_stmt_b_stmt(program, pc)) != Status::Ok) return Status::Full;
            if (ir_stmt_list_push(stack, ir_stmt_c_stmt(program, pc)) != Status::Ok) return Status::Full;
        } else if (op == static_cast<U8>(StmtOp::Jmp)) {
            if (ir_stmt_list_push(stack, ir_stmt_b_stmt(program, pc)) != Status::Ok) return Status::Full;
        } else if (!ir_stmt_none(ir_stmt_next(program, pc))) {
            if (ir_stmt_list_push(stack, ir_stmt_next(program, pc)) != Status::Ok) return Status::Full;
        }
    }
    return Status::Ok;
}

static Status typecheck_chain(Program* program, IrStmtId pc, const TypeEnv* env, U8 result, ParseError* error) noexcept {
    IrStmtList* stack_pc = ir_stmt_list_alloc(program_arena(program));
    IdBitSet* seen = id_bitset_alloc(program_arena(program));
    if (ir_stmt_list_init(stack_pc, program) != Status::Ok || ir_stmt_bits_init(seen, program) != Status::Ok) return Status::Full;
    if (!ir_stmt_none(pc) && ir_stmt_list_push(stack_pc, pc) != Status::Ok) return Status::Full;
    while (!ir_stmt_list_empty(stack_pc)) {
        IrStmtId at = ir_stmt_list_pop(stack_pc);
        while (!ir_stmt_none(at)) {
            if (!ir_stmt_live(program, at)) {
                type_error(error, "unknown statement");
                return Status::Parse;
            }
            if (ir_stmt_bits_marked(seen, at)) break;
            ir_stmt_bits_mark(seen, at);
            IrStmtId next_a = IrStmtId{};
            IrStmtId next_b = IrStmtId{};
            Bool stop = false;
            Status st = typecheck_one(program, at, env, result, error, &next_a, &next_b, &stop);
            if (st != Status::Ok) return st;
            if (!ir_stmt_none(next_b) && ir_stmt_list_push(stack_pc, next_b) != Status::Ok) return Status::Full;
            at = next_a;
            (void)stop;
        }
    }
    return Status::Ok;
}

static IrParamId ir_param_matching(const Ast* ast, const Program* program, AstParamId want) noexcept {
    IrParamId ir = ir_param_first(program);
    for (AstParamId p = ast_param_first(ast); !ast_param_none(p); p = ast_next_param(ast, p)) {
        if (p == want) return ir;
        ir = ir_next_param(program, ir);
    }
    return ir_param_none(ir) ? IrParamId{} : ir;
}

static IrSlotId ir_slot_matching(const Ast* ast, const Program* program, AstSlotId want) noexcept {
    IrSlotId ir = ir_slot_first(program);
    for (AstSlotId p = ast_slot_first(ast); !ast_slot_none(p); p = ast_next_slot(ast, p)) {
        if (p == want) return ir;
        ir = ir_next_slot(program, ir);
    }
    return ir_slot_none(ir) ? IrSlotId{} : ir;
}

static Status copy_decls(ArcState* st) noexcept {
    if (st == nullptr) return Status::BadArg;
    Ast* ast = arc_ast(st);
    Program* program = arc_program(st);
    if (ast == nullptr || program == nullptr) return Status::BadArg;
    for (AstClassId c = ast_class_first(ast); !ast_class_none(c); c = ast_next_class(ast, c)) {
        IrClassId id = program_add_class(program, ast_class_name(ast, c));
        if (ir_class_none(id)) return Status::Full;
        ir_set_class_slot_count(program, id, ast_class_slot_count(ast, c));
    }
    for (AstBufId b = ast_buf_first(ast); !ast_buf_none(b); b = ast_next_buf(ast, b)) {
        IrBufId id = program_add_buf(program, ast_buf_name(ast, b));
        if (ir_buf_none(id)) return Status::Full;
        ir_set_buf_bt(program, id, ir_bind(ast_buf_bt(ast, b)));
        ir_set_buf_kind(program, id, ir_buf_kind(ast_buf_kind(ast, b)));
        ir_set_buf_size(program, id, ast_buf_size(ast, b));
    }
    for (AstParamId p = ast_param_first(ast); !ast_param_none(p); p = ast_next_param(ast, p)) {
        IrParamId id = program_add_param(program, ast_param_name(ast, p));
        if (ir_param_none(id)) return Status::Full;
        ir_set_param_type(program, id, ir_type(ast_param_type(ast, p)));
        ir_set_param_class(program, id, program_find_class(program, ast_param_class_name(ast, p)));
        ir_set_param_bt(program, id, ir_bind(ast_param_bt(ast, p)));
    }
    for (AstRoutineId r = ast_routine_first(ast); !ast_routine_none(r); r = ast_next_routine(ast, r)) {
        IrRoutineId id = program_add_routine(program, ast_routine_name(ast, r));
        if (ir_routine_none(id)) return Status::Full;
        ir_set_routine_param_begin(program, id, ir_param_matching(ast, program, ast_routine_param_begin(ast, r)));
        ir_set_routine_param_count(program, id, ast_routine_param_count(ast, r));
        ir_set_routine_result(program, id, ir_type(ast_routine_result(ast, r)));
    }
    for (AstSpriteId s = ast_sprite_first(ast); !ast_sprite_none(s); s = ast_next_sprite(ast, s)) {
        IrSpriteId id = program_add_sprite(program, ast_sprite_name(ast, s));
        if (ir_sprite_none(id)) return Status::Full;
        ir_set_sprite_param_begin(program, id, ir_param_matching(ast, program, ast_sprite_param_begin(ast, s)));
        ir_set_sprite_param_count(program, id, ast_sprite_param_count(ast, s));
        ir_set_sprite_slot_count(program, id, ast_sprite_slot_count(ast, s));
        ir_set_sprite_class(program, id, program_find_class(program, ast_sprite_class_name(ast, s)));
        ir_set_sprite_origin(program, id, id);
    }
    for (AstSlotId i = ast_slot_first(ast); !ast_slot_none(i); i = ast_next_slot(ast, i)) {
        IrSpriteId sprite = program_find_sprite(program, ast_slot_owner_name(ast, i));
        IrSlotId slot = program_add_slot(program, sprite, ast_slot_name(ast, i));
        if (ir_slot_none(slot)) return Status::Full;
        ir_set_slot_sprite(program, slot, sprite);
        ir_set_slot_owner_name(program, slot, ast_slot_owner_name(ast, i));
        ir_set_slot_class(program, slot, program_find_class(program, ast_class_name(ast, ast_slot_class(ast, i))));
        ir_set_slot_offset(program, slot, ast_slot_offset(ast, i));
        ir_set_slot_type(program, slot, ir_type(ast_slot_type(ast, i)));
        ir_set_slot_bt(program, slot, ir_bind(ast_slot_bt(ast, i)));
        ir_set_slot_init_data(program, slot, ast_slot_init_data(ast, i));
        ir_set_slot_init_kind(program, slot, ir_kind(ast_slot_init_kind(ast, i)));
    }
    AstSpriteId ast_sprite = ast_sprite_first(ast);
    for (IrSpriteId id = ir_sprite_first(program); !ir_sprite_none(id); id = ir_next_sprite(program, id)) {
        ir_set_sprite_slot_begin(program, id, ir_slot_matching(ast, program, ast_sprite_slot_begin(ast, ast_sprite)));
        ast_sprite = ast_next_sprite(ast, ast_sprite);
    }
    if (ast_slots_indexed(ast)) program_mark_slots_indexed(program);
    ir_set_main_sprite(program, program_find_sprite(program, ast_sprite_name(ast, ast_main_sprite(ast))));
    if (ir_sprite_none(ir_main_sprite(program))) {
        AstSpriteId main = ast_find_sprite(ast, ast_syms(ast) == nullptr ? SymId{} : sym_find(ast_syms(ast), "main", 4));
        ir_set_main_sprite(program, program_find_sprite(program, ast_sprite_name(ast, main)));
    }
    return Status::Ok;
}

static Status bind_routine_params(Program* program, IrRoutineId routine, TypeEnv* env) noexcept {
    for (IrParamId at = ir_routine_param_first(program, routine); !ir_param_none(at); at = ir_routine_param_next(program, routine, at)) {
        if (type_env_bind(program, env, ir_param_name(program, at), ir_param_type(program, at)) != Status::Ok) return Status::Full;
        env->cls[env->count - 1u] = ir_param_type(program, at) == static_cast<U8>(Type::Frame) ? ir_param_class(program, at) : IrClassId{};
    }
    return Status::Ok;
}

static Status bind_sprite_params(Program* program, IrSpriteId sprite, TypeEnv* env) noexcept {
    for (IrParamId at = ir_sprite_param_first(program, sprite); !ir_param_none(at); at = ir_sprite_param_next(program, sprite, at)) {
        if (type_env_bind(program, env, ir_param_name(program, at), ir_param_type(program, at)) != Status::Ok) return Status::Full;
        env->cls[env->count - 1u] = ir_param_type(program, at) == static_cast<U8>(Type::Frame) ? ir_param_class(program, at) : IrClassId{};
    }
    return Status::Ok;
}

Status ir_gen(ArcState* st, ParseError* error) noexcept {
    if (st == nullptr) return Status::BadArg;
    Status copied = copy_decls(st);
    if (copied != Status::Ok) return copied;
    Status lowered = ir_lower(st, error);
    if (lowered != Status::Ok) return lowered;
    Status calls = resolve_calls(st, error);
    if (calls != Status::Ok) return calls;
    return program_resolve_labels(st, error);
}

static Status typecheck_tables(Program* program, ParseError* error) noexcept {
    if (program == nullptr) return Status::BadArg;
    for (IrRoutineId r = ir_routine_first(program); !ir_routine_none(r); r = ir_next_routine(program, r)) {
        TypeEnv env{};
        if (bind_routine_params(program, r, &env) != Status::Ok) return Status::Full;
        if (bind_unit_defs(program, ir_routine_entry(program, r), &env) != Status::Ok) return Status::Full;
        Status status = typecheck_chain(program, ir_routine_entry(program, r), &env, ir_routine_result(program, r), error);
        if (status != Status::Ok) return status;
    }
    for (IrSpriteId s = ir_sprite_first(program); !ir_sprite_none(s); s = ir_next_sprite(program, s)) {
        TypeEnv env{};
        if (bind_sprite_params(program, s, &env) != Status::Ok) return Status::Full;
        if (bind_unit_defs(program, ir_sprite_entry(program, s), &env) != Status::Ok) return Status::Full;
        Status status = typecheck_chain(program, ir_sprite_entry(program, s), &env, static_cast<U8>(Type::Int), error);
        if (status != Status::Ok) return status;
    }
    for (IrAtomId lit = ir_atom_first(program); !ir_atom_none(lit); lit = ir_next_atom(program, lit)) {
        if (ir_atom_op(program, lit) != static_cast<U8>(AtomOp::Int)) continue;
        U8 type = ir_atom_kind(program, lit);
        if ((type != static_cast<U8>(Type::Int) && type != static_cast<U8>(Type::I64)) || ir_atom_payload(program, lit) >= 0) continue;
        Bool used = false;
        Bool allowed = false;
        for (IrStmtId pc = ir_stmt_first(program); !ir_stmt_none(pc); pc = ir_next_stmt(program, pc)) {
            if (ir_stmt_a_atom(program, pc) == lit || ir_stmt_b_atom(program, pc) == lit || ir_stmt_c_atom(program, pc) == lit) used = true;
            for (IrArgId at = ir_stmt_arg_first(program, pc); !ir_arg_none(at); at = ir_stmt_arg_next(program, pc, at)) {
                if (ir_arg_atom(program, at) == lit) used = true;
            }
            if (ir_stmt_a_atom(program, pc) != lit) continue;
            U8 op = ir_stmt_op(program, pc);
            U8 stype = ir_stmt_type(program, pc);
            if (op == static_cast<U8>(StmtOp::Neg) && (stype == static_cast<U8>(Type::Int) || stype == static_cast<U8>(Type::I64)) && static_cast<U64>(ir_atom_payload(program, lit)) == 0x8000000000000000ull) allowed = true;
            if (op == static_cast<U8>(StmtOp::Cast) && type_is_uint(stype) && literal_fits(ir_atom_payload(program, lit), static_cast<U8>(Type::Int), stype)) allowed = true;
        }
        if (used && !allowed) {
            type_error(error, "integer literal is out of range");
            return Status::Parse;
        }
    }
    return Status::Ok;
}

Status ir_typecheck(ArcState* st, ParseError* error) noexcept {
    if (st == nullptr) return Status::BadArg;
    return typecheck_tables(arc_program(st), error);
}

Status residual_typecheck(ArcState* st, ParseError* error) noexcept {
    if (st == nullptr) return Status::BadArg;
    return typecheck_tables(arc_residual(st), error);
}

} // namespace pe
