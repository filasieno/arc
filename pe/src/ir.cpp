#include "pe/api.hpp"
#include "pe/ir.hpp"
#include "ir_store.hpp"
#include "pe/sym.hpp"

namespace pe {


static Status grow_bytes(Arena* arena, Void** ptr, U32 elem, U32 old_cap, U32 new_cap) noexcept {
    Void* next = arena_alloc(arena, static_cast<Size>(elem) * new_cap, 16);
    if (next == nullptr) return Status::Full;
    mem_set(next, 0, static_cast<Size>(elem) * new_cap);
    if (*ptr != nullptr && old_cap != 0) mem_copy(next, *ptr, static_cast<Size>(elem) * old_cap);
    *ptr = next;
    return Status::Ok;
}

static U32 next_cap(U32 cap) noexcept { return cap == 0 ? 8u : cap * 2u; }

Program* program_alloc(Arena* arena) noexcept {
    if (arena == nullptr) return nullptr;
    return static_cast<Program*>(arena_alloc(arena, sizeof(Program), alignof(Program)));
}

Status program_init(Program* program, Arena* arena, SymTab* syms) noexcept {
    if (program == nullptr || arena == nullptr || syms == nullptr) return Status::BadArg;
    mem_set(program, 0, sizeof(Program));
    program->arena = arena;
    program->syms = syms;
    program->main_sprite = id_none();
    return Status::Ok;
}

Void program_assign(Program* dst, const Program* src) noexcept {
    if (dst == nullptr || src == nullptr) return;
    mem_copy(dst, src, sizeof(Program));
}

IrRoutineId program_find_routine(const Program* program, SymId name) noexcept {
    for (IrRoutineId i = ir_routine_first(program); !ir_routine_none(i); i = ir_next_routine(program, i)) {
        if (ir_routine_name(program, i) == name) return i;
    }
    return IrRoutineId{};
}

IrSpriteId program_find_sprite(const Program* program, SymId name) noexcept {
    for (IrSpriteId i = ir_sprite_first(program); !ir_sprite_none(i); i = ir_next_sprite(program, i)) {
        if (ir_sprite_name(program, i) == name) return i;
    }
    return IrSpriteId{};
}

U32 program_sprite_value_argc(const Program* program, IrSpriteId sprite) noexcept {
    if (program == nullptr || !ir_sprite_live(program, sprite)) return 0;
    U32 n = 0;
    U32 begin = program->sprite_param_begin[ir_sprite_idx(sprite)];
    U32 count = program->sprite_param_count[ir_sprite_idx(sprite)];
    for (U32 i = 0; i < count; ++i) {
        if (program->param_type[begin + i] != static_cast<U8>(Type::Frame)) ++n;
    }
    return n;
}

IrParamId program_sprite_value_param(const Program* program, IrSpriteId sprite, U32 value_index) noexcept {
    if (program == nullptr || !ir_sprite_live(program, sprite)) return IrParamId{};
    U32 seen = 0;
    U32 begin = program->sprite_param_begin[ir_sprite_idx(sprite)];
    U32 count = program->sprite_param_count[ir_sprite_idx(sprite)];
    for (U32 i = 0; i < count; ++i) {
        if (program->param_type[begin + i] == static_cast<U8>(Type::Frame)) continue;
        if (seen == value_index) return ir_param_from_idx(begin + i);
        ++seen;
    }
    return IrParamId{};
}

IrClassId program_find_class(const Program* program, SymId name) noexcept {
    for (IrClassId i = ir_class_first(program); !ir_class_none(i); i = ir_next_class(program, i)) {
        if (ir_class_name(program, i) == name) return i;
    }
    return IrClassId{};
}

IrBufId program_find_buf(const Program* program, SymId name) noexcept {
    for (IrBufId i = ir_buf_first(program); !ir_buf_none(i); i = ir_next_buf(program, i)) {
        if (ir_buf_name(program, i) == name) return i;
    }
    return IrBufId{};
}

IrSlotId program_find_slot(const Program* program, SymId sprite_name, SymId var_name) noexcept {
    for (IrSlotId i = ir_slot_first(program); !ir_slot_none(i); i = ir_next_slot(program, i)) {
        if (ir_slot_name(program, i) != var_name) continue;
        if (program_slots_indexed(program)) {
            IrSpriteId owner = ir_slot_sprite(program, i);
            if (ir_sprite_live(program, owner) && ir_sprite_name(program, owner) == sprite_name) return i;
        } else if (sym_eq(ir_slot_owner_name(program, i), sprite_name)) {
            return i;
        }
    }
    return IrSlotId{};
}

static Status ensure_atoms(Program* program) noexcept {
    if (program->atom_count < program->atom_cap) return Status::Ok;
    U32 cap = next_cap(program->atom_cap);
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->atom_op), sizeof(U8), program->atom_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->atom_kind), sizeof(U8), program->atom_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->atom_payload), sizeof(I64), program->atom_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->atom_name), sizeof(SymId), program->atom_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->atom_frame), sizeof(SymId), program->atom_cap, cap) != Status::Ok) return Status::Full;
    program->atom_cap = cap;
    return Status::Ok;
}

IrAtomId program_add_atom(Program* program, AtomOp op, I64 payload) noexcept {
    if (ensure_atoms(program) != Status::Ok) return IrAtomId{};
    U32 id = program->atom_count++;
    program->atom_op[id] = static_cast<U8>(op);
    program->atom_payload[id] = payload;
    program->atom_frame[id] = SymId{};
    program->atom_name[id] = SymId{};
    if (op == AtomOp::Bool) program->atom_kind[id] = static_cast<U8>(ValKind::Bool);
    else if (op == AtomOp::Float) program->atom_kind[id] = static_cast<U8>(ValKind::F64);
    else program->atom_kind[id] = static_cast<U8>(ValKind::Int);
    return ir_atom_from_idx(id);
}


IrAtomId program_add_local(Program* program, SymId name) noexcept {
    IrAtomId id = program_add_atom(program, AtomOp::Local, 0);
    if (!ir_atom_none(id)) program->atom_name[ir_atom_idx(id)] = name;
    return id;
}

Void program_set_atom_kind(Program* program, IrAtomId atom, U8 kind) noexcept {
    if (ir_atom_live(program, atom)) program->atom_kind[ir_atom_idx(atom)] = kind;
}

Void program_set_atom_frame(Program* program, IrAtomId atom, SymId frame) noexcept {
    if (ir_atom_live(program, atom)) program->atom_frame[ir_atom_idx(atom)] = frame;
}

static Status ensure_stmts(Program* program) noexcept {
    if (program->stmt_count < program->stmt_cap) return Status::Ok;
    U32 cap = next_cap(program->stmt_cap);
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_op), sizeof(U8), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_dst), sizeof(SymId), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_slot), sizeof(U32), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_a), sizeof(U32), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_b), sizeof(U32), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_c), sizeof(U32), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_sym), sizeof(SymId), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_next), sizeof(U32), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_arg_begin), sizeof(U32), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_arg_count), sizeof(U32), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_type), sizeof(U8), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_bt), sizeof(U8), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_flags), sizeof(U32), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    program->stmt_cap = cap;
    return Status::Ok;
}

IrStmtId program_add_stmt(Program* program, StmtOp op) noexcept {
    if (ensure_stmts(program) != Status::Ok) return IrStmtId{};
    U32 id = program->stmt_count++;
    program->stmt_op[id] = static_cast<U8>(op);
    program->stmt_dst[id] = SymId{};
    program->stmt_slot[id] = id_none();
    program->stmt_sym[id] = SymId{};
    program->stmt_a[id] = id_none();
    program->stmt_b[id] = id_none();
    program->stmt_c[id] = id_none();
    program->stmt_next[id] = id_none();
    program->stmt_arg_begin[id] = program->arg_count;
    program->stmt_arg_count[id] = 0;
    program->stmt_type[id] = static_cast<U8>(Type::Int);
    program->stmt_bt[id] = static_cast<U8>(BindTime::Infer);
    program->stmt_flags[id] = 0;
    return ir_stmt_from_idx(id);
}

IrArgId program_add_arg(Program* program, IrAtomId atom) noexcept {
    if (program == nullptr) return IrArgId{};
    if (program->arg_count == program->arg_cap) {
        U32 cap = next_cap(program->arg_cap);
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->arg_atom), sizeof(U32), program->arg_cap, cap) != Status::Ok) return IrArgId{};
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->arg_pred), sizeof(U32), program->arg_cap, cap) != Status::Ok) return IrArgId{};
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->arg_pred_name), sizeof(SymId), program->arg_cap, cap) != Status::Ok) return IrArgId{};
        program->arg_cap = cap;
    }
    U32 id = program->arg_count;
    program->arg_atom[id] = ir_atom_idx(atom);
    program->arg_pred[id] = id_none();
    program->arg_pred_name[id] = SymId{};
    program->arg_count += 1;
    return ir_arg_from_idx(id);
}

Status program_add_phi_arg(Program* program, IrAtomId atom, IrStmtId pred) noexcept {
    IrArgId arg = program_add_arg(program, atom);
    if (ir_arg_none(arg)) return Status::Full;
    program->arg_pred[ir_arg_idx(arg)] = ir_stmt_idx(pred);
    return Status::Ok;
}

Status program_add_phi_pred(Program* program, IrAtomId atom, SymId pred) noexcept {
    IrArgId arg = program_add_arg(program, atom);
    if (ir_arg_none(arg)) return Status::Full;
    program->arg_pred_name[ir_arg_idx(arg)] = pred;
    program->arg_pred[ir_arg_idx(arg)] = id_none();
    return Status::Ok;
}

Status program_set_br(Program* program, IrStmtId br, SymId then_name, SymId else_name) noexcept {
    if (program == nullptr || !ir_stmt_live(program, br)) return Status::BadArg;
    program->stmt_sym[ir_stmt_idx(br)] = then_name;
    program->stmt_dst[ir_stmt_idx(br)] = else_name;
    program->stmt_arg_begin[ir_stmt_idx(br)] = program->arg_count;
    if (program_add_phi_pred(program, IrAtomId{}, then_name) != Status::Ok) return Status::Full;
    if (program_add_phi_pred(program, IrAtomId{}, else_name) != Status::Ok) return Status::Full;
    program->stmt_arg_count[ir_stmt_idx(br)] = 2;
    return Status::Ok;
}

static Status ensure_routines(Program* program) noexcept {
    if (program->routine_count < program->routine_cap) return Status::Ok;
    U32 cap = next_cap(program->routine_cap);
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->routine_name), sizeof(SymId), program->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->routine_param_begin), sizeof(U32), program->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->routine_param_count), sizeof(U32), program->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->routine_entry), sizeof(U32), program->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->routine_result), sizeof(U8), program->routine_cap, cap) != Status::Ok) return Status::Full;
    program->routine_cap = cap;
    return Status::Ok;
}

IrRoutineId program_add_routine(Program* program, SymId name) noexcept {
    if (ensure_routines(program) != Status::Ok) return IrRoutineId{};
    U32 id = program->routine_count++;
    program->routine_name[id] = name;
    program->routine_param_begin[id] = program->param_count;
    program->routine_param_count[id] = 0;
    program->routine_entry[id] = id_none();
    program->routine_result[id] = static_cast<U8>(Type::Int);
    return ir_routine_from_idx(id);
}

static Status ensure_sprites(Program* program) noexcept {
    if (program->sprite_count < program->sprite_cap) return Status::Ok;
    U32 cap = next_cap(program->sprite_cap);
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->sprite_name), sizeof(SymId), program->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->sprite_param_begin), sizeof(U32), program->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->sprite_param_count), sizeof(U32), program->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->sprite_slot_begin), sizeof(U32), program->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->sprite_slot_count), sizeof(U32), program->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->sprite_entry), sizeof(U32), program->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->sprite_origin), sizeof(U32), program->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->sprite_class), sizeof(U32), program->sprite_cap, cap) != Status::Ok) return Status::Full;
    program->sprite_cap = cap;
    return Status::Ok;
}

IrSpriteId program_add_sprite(Program* program, SymId name) noexcept {
    if (ensure_sprites(program) != Status::Ok) return IrSpriteId{};
    U32 id = program->sprite_count++;
    program->sprite_name[id] = name;
    program->sprite_param_begin[id] = program->param_count;
    program->sprite_param_count[id] = 0;
    program->sprite_slot_begin[id] = program->slot_count;
    program->sprite_slot_count[id] = 0;
    program->sprite_entry[id] = id_none();
    program->sprite_origin[id] = id;
    program->sprite_class[id] = id_none();
    return ir_sprite_from_idx(id);
}

static Status ensure_classes(Program* program) noexcept {
    if (program->class_count < program->class_cap) return Status::Ok;
    U32 cap = next_cap(program->class_cap);
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->class_name), sizeof(SymId), program->class_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->class_slot_count), sizeof(U32), program->class_cap, cap) != Status::Ok) return Status::Full;
    program->class_cap = cap;
    return Status::Ok;
}

IrClassId program_add_class(Program* program, SymId name) noexcept {
    if (ensure_classes(program) != Status::Ok) return IrClassId{};
    U32 id = program->class_count++;
    program->class_name[id] = name;
    program->class_slot_count[id] = 0;
    return ir_class_from_idx(id);
}

static Status ensure_bufs(Program* program) noexcept {
    if (program->buf_count < program->buf_cap) return Status::Ok;
    U32 cap = next_cap(program->buf_cap);
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->buf_name), sizeof(SymId), program->buf_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->buf_bt), sizeof(U8), program->buf_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->buf_kind), sizeof(U8), program->buf_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->buf_size), sizeof(U32), program->buf_cap, cap) != Status::Ok) return Status::Full;
    program->buf_cap = cap;
    return Status::Ok;
}

IrBufId program_add_buf(Program* program, SymId name) noexcept {
    if (ensure_bufs(program) != Status::Ok) return IrBufId{};
    U32 id = program->buf_count++;
    program->buf_name[id] = name;
    program->buf_bt[id] = static_cast<U8>(BindTime::Infer);
    program->buf_kind[id] = static_cast<U8>(BufKind::Explicit);
    program->buf_size[id] = 0;
    return ir_buf_from_idx(id);
}

IrParamId program_add_param(Program* program, SymId name) noexcept {
    if (program == nullptr) return IrParamId{};
    if (program->param_count == program->param_cap) {
        U32 cap = next_cap(program->param_cap);
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->param_name), sizeof(SymId), program->param_cap, cap) != Status::Ok) return IrParamId{};
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->param_type), sizeof(U8), program->param_cap, cap) != Status::Ok) return IrParamId{};
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->param_class), sizeof(U32), program->param_cap, cap) != Status::Ok) return IrParamId{};
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->param_bt), sizeof(U8), program->param_cap, cap) != Status::Ok) return IrParamId{};
        program->param_cap = cap;
    }
    U32 id = program->param_count;
    program->param_name[id] = name;
    program->param_type[id] = static_cast<U8>(Type::Int);
    program->param_class[id] = id_none();
    program->param_bt[id] = static_cast<U8>(BindTime::Infer);
    program->param_count += 1;
    return ir_param_from_idx(id);
}

IrSlotId program_add_slot(Program* program, IrSpriteId sprite, SymId var_name) noexcept {
    if (program == nullptr) return IrSlotId{};
    if (program->slot_count == program->slot_cap) {
        U32 cap = next_cap(program->slot_cap);
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->slot_sprite), sizeof(U32), program->slot_cap, cap) != Status::Ok) return IrSlotId{};
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->slot_owner_name), sizeof(SymId), program->slot_cap, cap) != Status::Ok) return IrSlotId{};
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->slot_name), sizeof(SymId), program->slot_cap, cap) != Status::Ok) return IrSlotId{};
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->slot_class), sizeof(U32), program->slot_cap, cap) != Status::Ok) return IrSlotId{};
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->slot_offset), sizeof(U32), program->slot_cap, cap) != Status::Ok) return IrSlotId{};
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->slot_type), sizeof(U8), program->slot_cap, cap) != Status::Ok) return IrSlotId{};
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->slot_bt), sizeof(U8), program->slot_cap, cap) != Status::Ok) return IrSlotId{};
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->slot_init_data), sizeof(I64), program->slot_cap, cap) != Status::Ok) return IrSlotId{};
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->slot_init_kind), sizeof(U8), program->slot_cap, cap) != Status::Ok) return IrSlotId{};
        program->slot_cap = cap;
    }
    program->slot_sprite[program->slot_count] = ir_sprite_idx(sprite);
    program->slot_owner_name[program->slot_count] = ir_sprite_live(program, sprite) ? program->sprite_name[ir_sprite_idx(sprite)] : SymId{};
    program->slot_name[program->slot_count] = var_name;
    program->slot_class[program->slot_count] = id_none();
    program->slot_offset[program->slot_count] = 0;
    program->slot_type[program->slot_count] = static_cast<U8>(Type::Int);
    program->slot_bt[program->slot_count] = static_cast<U8>(BindTime::Infer);
    program->slot_init_data[program->slot_count] = 0;
    program->slot_init_kind[program->slot_count] = static_cast<U8>(ValKind::Int);
    U32 id = program->slot_count;
    program->slot_count += 1;
    return ir_slot_from_idx(id);
}

static Status layout_classes_tables(Program* program) noexcept {
    if (program == nullptr) return Status::BadArg;
    for (IrClassId c = ir_class_first(program); !ir_class_none(c); c = ir_next_class(program, c)) ir_set_class_slot_count(program, c, 0);
    for (IrSlotId i = ir_slot_first(program); !ir_slot_none(i); i = ir_next_slot(program, i)) {
        IrSpriteId sprite = ir_slot_sprite(program, i);
        if (!ir_sprite_live(program, sprite)) return Status::BadArg;
        IrClassId cls = ir_sprite_class(program, sprite);
        if (!ir_class_live(program, cls)) return Status::BadArg;
        ir_set_slot_class(program, i, cls);
        ir_set_slot_offset(program, i, 1u + ir_class_slot_count(program, cls));
        ir_set_class_slot_count(program, cls, ir_class_slot_count(program, cls) + 1u);
    }
    return Status::Ok;
}

Status program_layout_classes(ArcState* st) noexcept {
    if (st == nullptr) return Status::BadArg;
    return layout_classes_tables(arc_program(st));
}

Status residual_layout_classes(ArcState* st) noexcept {
    if (st == nullptr) return Status::BadArg;
    return layout_classes_tables(arc_residual(st));
}

static Bool stmt_is_term(U8 op) noexcept { return op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame) || op == static_cast<U8>(StmtOp::Return) || op == static_cast<U8>(StmtOp::Halt) || op == static_cast<U8>(StmtOp::Jmp) || op == static_cast<U8>(StmtOp::Br); }

static Status validate_tables(const Program* program) noexcept {
    if (program == nullptr) return Status::BadArg;
    SymId main_name = program_syms(program) == nullptr ? SymId{} : sym_find(program_syms(program), "main", 4);
    if (sym_none(main_name)) return Status::BadArg;
    IrSpriteId main = program_find_sprite(program, main_name);
    if (ir_sprite_none(main)) return Status::BadArg;
    if (ir_main_sprite(program) != main) return Status::BadArg;

    for (IrRoutineId r = ir_routine_first(program); !ir_routine_none(r); r = ir_next_routine(program, r)) {
        if (!ir_stmt_live(program, ir_routine_entry(program, r))) return Status::BadArg;
        for (IrRoutineId o = ir_routine_first(program); o != r; o = ir_next_routine(program, o)) {
            if (ir_routine_name(program, o) == ir_routine_name(program, r)) return Status::BadArg;
        }
    }
    for (IrSpriteId s = ir_sprite_first(program); !ir_sprite_none(s); s = ir_next_sprite(program, s)) {
        if (!ir_stmt_live(program, ir_sprite_entry(program, s))) return Status::BadArg;
        if (ir_param_none(ir_sprite_param_first(program, s))) return Status::BadArg;
        if (!ir_class_live(program, ir_sprite_class(program, s))) return Status::BadArg;
        for (IrSpriteId o = ir_sprite_first(program); o != s; o = ir_next_sprite(program, o)) {
            if (ir_sprite_name(program, o) == ir_sprite_name(program, s)) return Status::BadArg;
        }
        if (!ir_routine_none(program_find_routine(program, ir_sprite_name(program, s)))) return Status::BadArg;
    }
    for (IrBufId b = ir_buf_first(program); !ir_buf_none(b); b = ir_next_buf(program, b)) {
        if (program_syms(program) == nullptr || sym_none(ir_buf_name(program, b)) || sym_none(sym_find(program_syms(program), sym_text(program_syms(program), ir_buf_name(program, b)), sym_len(program_syms(program), ir_buf_name(program, b))))) return Status::BadArg;
        for (IrBufId o = ir_buf_first(program); o != b; o = ir_next_buf(program, o)) {
            if (ir_buf_name(program, o) == ir_buf_name(program, b)) return Status::BadArg;
        }
        if (!ir_class_none(program_find_class(program, ir_buf_name(program, b)))) return Status::BadArg;
        if (!ir_routine_none(program_find_routine(program, ir_buf_name(program, b)))) return Status::BadArg;
        if (!ir_sprite_none(program_find_sprite(program, ir_buf_name(program, b)))) return Status::BadArg;
    }

    IrStmtList routine_jobs{};
    IrStmtList sprite_jobs{};
    if (ir_stmt_list_init(&routine_jobs, program) != Status::Ok || ir_stmt_list_init(&sprite_jobs, program) != Status::Ok) return Status::Full;

    IdBitSet seen{};
    IrStmtList stack{};
    if (ir_stmt_bits_init(&seen, program) != Status::Ok || ir_stmt_list_init(&stack, program) != Status::Ok) return Status::Full;

    for (IrRoutineId r = ir_routine_first(program); !ir_routine_none(r); r = ir_next_routine(program, r)) {
        id_bitset_clear(&seen);
        ir_stmt_list_clear(&stack);
        if (ir_stmt_list_push(&stack, ir_routine_entry(program, r)) != Status::Ok) return Status::Full;
        Bool saw_return = false;
        while (!ir_stmt_list_empty(&stack)) {
            IrStmtId pc = ir_stmt_list_pop(&stack);
            if (!ir_stmt_live(program, pc)) return Status::BadArg;
            if (ir_stmt_bits_marked(&seen, pc)) continue;
            ir_stmt_bits_mark(&seen, pc);
            if (ir_stmt_list_push(&routine_jobs, pc) != Status::Ok) return Status::Full;
            U8 op = ir_stmt_op(program, pc);
            if (op == static_cast<U8>(StmtOp::Return)) saw_return = true;
            if (op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame) || op == static_cast<U8>(StmtOp::Halt) || op == static_cast<U8>(StmtOp::Frame) || op == static_cast<U8>(StmtOp::Alloc)) return Status::BadArg;
            if (op == static_cast<U8>(StmtOp::Call)) {
                IrRoutineId callee = ir_stmt_c_routine(program, pc);
                if (!ir_routine_live(program, callee)) return Status::BadArg;
                if (ir_stmt_arg_count(program, pc) != ir_routine_param_count(program, callee)) return Status::BadArg;
            }
            if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
                if (ir_stmt_none(ir_stmt_b_stmt(program, pc)) || ir_stmt_none(ir_stmt_c_stmt(program, pc))) return Status::BadArg;
                if (ir_stmt_list_push(&stack, ir_stmt_b_stmt(program, pc)) != Status::Ok) return Status::Full;
                if (ir_stmt_list_push(&stack, ir_stmt_c_stmt(program, pc)) != Status::Ok) return Status::Full;
            } else if (op == static_cast<U8>(StmtOp::Jmp)) {
                if (!ir_stmt_live(program, ir_stmt_b_stmt(program, pc))) return Status::BadArg;
                if (ir_stmt_list_push(&stack, ir_stmt_b_stmt(program, pc)) != Status::Ok) return Status::Full;
            } else if (!ir_stmt_none(ir_stmt_next(program, pc))) {
                if (ir_stmt_list_push(&stack, ir_stmt_next(program, pc)) != Status::Ok) return Status::Full;
            } else if (!stmt_is_term(op) && op != static_cast<U8>(StmtOp::Return)) {
                return Status::BadArg;
            }
        }
        if (!saw_return) return Status::BadArg;
    }

    for (IrSpriteId s = ir_sprite_first(program); !ir_sprite_none(s); s = ir_next_sprite(program, s)) {
        id_bitset_clear(&seen);
        ir_stmt_list_clear(&stack);
        if (ir_stmt_list_push(&stack, ir_sprite_entry(program, s)) != Status::Ok) return Status::Full;
        Bool saw_exit = false;
        while (!ir_stmt_list_empty(&stack)) {
            IrStmtId pc = ir_stmt_list_pop(&stack);
            if (!ir_stmt_live(program, pc)) return Status::BadArg;
            if (ir_stmt_bits_marked(&seen, pc)) continue;
            ir_stmt_bits_mark(&seen, pc);
            if (ir_stmt_list_push(&sprite_jobs, pc) != Status::Ok) return Status::Full;
            U8 op = ir_stmt_op(program, pc);
            if (op == static_cast<U8>(StmtOp::Return)) return Status::BadArg;
            if (op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame) || op == static_cast<U8>(StmtOp::Halt)) saw_exit = true;
            if (op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::Frame)) {
                IrSpriteId callee = ir_stmt_c_sprite(program, pc);
                if (!ir_sprite_live(program, callee)) return Status::BadArg;
                if (op == static_cast<U8>(StmtOp::Frame) && ir_stmt_arg_count(program, pc) != 0) return Status::BadArg;
                if (op == static_cast<U8>(StmtOp::Tail) && ir_stmt_arg_count(program, pc) != ir_sprite_param_count(program, callee)) return Status::BadArg;
            }
            if (op == static_cast<U8>(StmtOp::TailFrame) && !ir_atom_live(program, ir_stmt_a_atom(program, pc))) return Status::BadArg;
            if (op == static_cast<U8>(StmtOp::Alloc) && (sym_none(ir_stmt_dst(program, pc)) || !ir_class_live(program, ir_stmt_c_class(program, pc)))) return Status::BadArg;
            if ((op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufFree) || op == static_cast<U8>(StmtOp::BufRealloc)) && !ir_buf_live(program, ir_stmt_c_buf(program, pc))) return Status::BadArg;
            if (op == static_cast<U8>(StmtOp::Call)) {
                IrRoutineId callee = ir_stmt_c_routine(program, pc);
                if (!ir_routine_live(program, callee)) return Status::BadArg;
                if (ir_stmt_arg_count(program, pc) != ir_routine_param_count(program, callee)) return Status::BadArg;
            }
            if (op == static_cast<U8>(StmtOp::Store)) {
                if (!ir_slot_live(program, ir_stmt_slot(program, pc))) return Status::BadArg;
            }
            if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
                if (ir_stmt_none(ir_stmt_b_stmt(program, pc)) || ir_stmt_none(ir_stmt_c_stmt(program, pc))) return Status::BadArg;
                if (ir_stmt_list_push(&stack, ir_stmt_b_stmt(program, pc)) != Status::Ok) return Status::Full;
                if (ir_stmt_list_push(&stack, ir_stmt_c_stmt(program, pc)) != Status::Ok) return Status::Full;
            } else if (op == static_cast<U8>(StmtOp::Jmp)) {
                if (!ir_stmt_live(program, ir_stmt_b_stmt(program, pc))) return Status::BadArg;
                if (ir_stmt_list_push(&stack, ir_stmt_b_stmt(program, pc)) != Status::Ok) return Status::Full;
            } else if (!ir_stmt_none(ir_stmt_next(program, pc))) {
                if (ir_stmt_list_push(&stack, ir_stmt_next(program, pc)) != Status::Ok) return Status::Full;
            } else if (op != static_cast<U8>(StmtOp::Tail) && op != static_cast<U8>(StmtOp::TailFrame) && op != static_cast<U8>(StmtOp::Halt) && op != static_cast<U8>(StmtOp::If) && op != static_cast<U8>(StmtOp::Jmp) && op != static_cast<U8>(StmtOp::Br)) {
                return Status::BadArg;
            }
        }
        if (!saw_exit) return Status::BadArg;
    }

    (void)routine_jobs;
    (void)sprite_jobs;
    return Status::Ok;
}

Status program_validate(ArcState* st) noexcept {
    if (st == nullptr) return Status::BadArg;
    return validate_tables(arc_program(st));
}

Status residual_validate(ArcState* st) noexcept {
    if (st == nullptr) return Status::BadArg;
    return validate_tables(arc_residual(st));
}

} // namespace pe
