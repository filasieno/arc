#include "pe/api.hpp"
#include "pe/ir.hpp"
#include "ir_store.hpp"
#include "pe/sym.hpp"

namespace pe {

static_assert(sizeof(Program) == sizeof(ProgramLayout));
static_assert(alignof(Program) == alignof(ProgramLayout));

static Status grow_bytes(Arena* arena, Void** ptr, U32 elem, U32 old_cap, U32 new_cap) noexcept {
    Void* next = arena_alloc(arena, static_cast<Size>(elem) * new_cap, 16);
    if (next == nullptr) return Status::Full;
    mem_set(next, 0, static_cast<Size>(elem) * new_cap);
    if (*ptr != nullptr && old_cap != 0) mem_copy(next, *ptr, static_cast<Size>(elem) * old_cap);
    *ptr = next;
    return Status::Ok;
}

static U32 next_cap(U32 cap) noexcept { return cap == 0 ? 8u : cap * 2u; }

Status program_init(Program* program, Arena* arena, SymTab* syms) noexcept {
    if (program == nullptr || arena == nullptr || syms == nullptr) return Status::BadArg;
    mem_set(program, 0, sizeof(Program));
    irstore(program)->arena = arena;
    irstore(program)->syms = syms;
    irstore(program)->main_sprite = id_none();
    return Status::Ok;
}

IrRoutineId program_find_routine(const Program* program, SymId name) noexcept {
    for (U32 i = 0; i < irstore(program)->routine_count; ++i) {
        if (irstore(program)->routine_name[i] == name) return ir_routine_from_idx(i);
    }
    return IrRoutineId{};
}

IrSpriteId program_find_sprite(const Program* program, SymId name) noexcept {
    for (U32 i = 0; i < irstore(program)->sprite_count; ++i) {
        if (irstore(program)->sprite_name[i] == name) return ir_sprite_from_idx(i);
    }
    return IrSpriteId{};
}

U32 program_sprite_value_argc(const Program* program, IrSpriteId sprite) noexcept {
    if (program == nullptr || !ir_sprite_live(program, sprite)) return 0;
    U32 n = 0;
    U32 begin = irstore(program)->sprite_param_begin[ir_sprite_idx(sprite)];
    U32 count = irstore(program)->sprite_param_count[ir_sprite_idx(sprite)];
    for (U32 i = 0; i < count; ++i) {
        if (irstore(program)->param_type[begin + i] != static_cast<U8>(Type::Frame)) ++n;
    }
    return n;
}

IrParamId program_sprite_value_param(const Program* program, IrSpriteId sprite, U32 value_index) noexcept {
    if (program == nullptr || !ir_sprite_live(program, sprite)) return IrParamId{};
    U32 seen = 0;
    U32 begin = irstore(program)->sprite_param_begin[ir_sprite_idx(sprite)];
    U32 count = irstore(program)->sprite_param_count[ir_sprite_idx(sprite)];
    for (U32 i = 0; i < count; ++i) {
        if (irstore(program)->param_type[begin + i] == static_cast<U8>(Type::Frame)) continue;
        if (seen == value_index) return ir_param_from_idx(begin + i);
        ++seen;
    }
    return IrParamId{};
}

IrClassId program_find_class(const Program* program, SymId name) noexcept {
    for (U32 i = 0; i < irstore(program)->class_count; ++i) {
        if (irstore(program)->class_name[i] == name) return ir_class_from_idx(i);
    }
    return IrClassId{};
}

IrBufId program_find_buf(const Program* program, SymId name) noexcept {
    for (U32 i = 0; i < irstore(program)->buf_count; ++i) {
        if (irstore(program)->buf_name[i] == name) return ir_buf_from_idx(i);
    }
    return IrBufId{};
}

IrSlotId program_find_slot(const Program* program, SymId sprite_name, SymId var_name) noexcept {
    for (U32 i = 0; i < irstore(program)->slot_count; ++i) {
        if (irstore(program)->slot_name[i] != var_name) continue;
        U32 owner = irstore(program)->slot_sprite[i];
        if (irstore(program)->slots_indexed) {
            if (owner < irstore(program)->sprite_count && irstore(program)->sprite_name[owner] == sprite_name) return ir_slot_from_idx(i);
        } else if (sym_eq(irstore(program)->slot_owner_name[i], sprite_name)) {
            return ir_slot_from_idx(i);
        }
    }
    return IrSlotId{};
}

static Status ensure_atoms(Program* program) noexcept {
    if (irstore(program)->atom_count < irstore(program)->atom_cap) return Status::Ok;
    U32 cap = next_cap(irstore(program)->atom_cap);
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->atom_op), sizeof(U8), irstore(program)->atom_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->atom_kind), sizeof(U8), irstore(program)->atom_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->atom_payload), sizeof(I64), irstore(program)->atom_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->atom_name), sizeof(SymId), irstore(program)->atom_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->atom_frame), sizeof(SymId), irstore(program)->atom_cap, cap) != Status::Ok) return Status::Full;
    irstore(program)->atom_cap = cap;
    return Status::Ok;
}

IrAtomId program_add_atom(Program* program, AtomOp op, I64 payload) noexcept {
    if (ensure_atoms(program) != Status::Ok) return IrAtomId{};
    U32 id = irstore(program)->atom_count++;
    irstore(program)->atom_op[id] = static_cast<U8>(op);
    irstore(program)->atom_payload[id] = payload;
    irstore(program)->atom_frame[id] = SymId{};
    irstore(program)->atom_name[id] = SymId{};
    if (op == AtomOp::Bool) irstore(program)->atom_kind[id] = static_cast<U8>(ValKind::Bool);
    else if (op == AtomOp::Float) irstore(program)->atom_kind[id] = static_cast<U8>(ValKind::F64);
    else irstore(program)->atom_kind[id] = static_cast<U8>(ValKind::Int);
    return ir_atom_from_idx(id);
}


IrAtomId program_add_local(Program* program, SymId name) noexcept {
    IrAtomId id = program_add_atom(program, AtomOp::Local, 0);
    if (!ir_atom_none(id)) irstore(program)->atom_name[ir_atom_idx(id)] = name;
    return id;
}

Void program_set_atom_kind(Program* program, IrAtomId atom, U8 kind) noexcept {
    if (ir_atom_live(program, atom)) irstore(program)->atom_kind[ir_atom_idx(atom)] = kind;
}

Void program_set_atom_frame(Program* program, IrAtomId atom, SymId frame) noexcept {
    if (ir_atom_live(program, atom)) irstore(program)->atom_frame[ir_atom_idx(atom)] = frame;
}

static Status ensure_stmts(Program* program) noexcept {
    if (irstore(program)->stmt_count < irstore(program)->stmt_cap) return Status::Ok;
    U32 cap = next_cap(irstore(program)->stmt_cap);
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->stmt_op), sizeof(U8), irstore(program)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->stmt_dst), sizeof(SymId), irstore(program)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->stmt_slot), sizeof(U32), irstore(program)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->stmt_a), sizeof(U32), irstore(program)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->stmt_b), sizeof(U32), irstore(program)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->stmt_c), sizeof(U32), irstore(program)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->stmt_sym), sizeof(SymId), irstore(program)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->stmt_next), sizeof(U32), irstore(program)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->stmt_arg_begin), sizeof(U32), irstore(program)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->stmt_arg_count), sizeof(U32), irstore(program)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->stmt_type), sizeof(U8), irstore(program)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->stmt_bt), sizeof(U8), irstore(program)->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->stmt_flags), sizeof(U32), irstore(program)->stmt_cap, cap) != Status::Ok) return Status::Full;
    irstore(program)->stmt_cap = cap;
    return Status::Ok;
}

IrStmtId program_add_stmt(Program* program, StmtOp op) noexcept {
    if (ensure_stmts(program) != Status::Ok) return IrStmtId{};
    U32 id = irstore(program)->stmt_count++;
    irstore(program)->stmt_op[id] = static_cast<U8>(op);
    irstore(program)->stmt_dst[id] = SymId{};
    irstore(program)->stmt_slot[id] = id_none();
    irstore(program)->stmt_sym[id] = SymId{};
    irstore(program)->stmt_a[id] = id_none();
    irstore(program)->stmt_b[id] = id_none();
    irstore(program)->stmt_c[id] = id_none();
    irstore(program)->stmt_next[id] = id_none();
    irstore(program)->stmt_arg_begin[id] = irstore(program)->arg_count;
    irstore(program)->stmt_arg_count[id] = 0;
    irstore(program)->stmt_type[id] = static_cast<U8>(Type::Int);
    irstore(program)->stmt_bt[id] = static_cast<U8>(BindTime::Infer);
    irstore(program)->stmt_flags[id] = 0;
    return ir_stmt_from_idx(id);
}

IrArgId program_add_arg(Program* program, IrAtomId atom) noexcept {
    if (program == nullptr) return IrArgId{};
    if (irstore(program)->arg_count == irstore(program)->arg_cap) {
        U32 cap = next_cap(irstore(program)->arg_cap);
        if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->arg_atom), sizeof(U32), irstore(program)->arg_cap, cap) != Status::Ok) return IrArgId{};
        if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->arg_pred), sizeof(U32), irstore(program)->arg_cap, cap) != Status::Ok) return IrArgId{};
        if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->arg_pred_name), sizeof(SymId), irstore(program)->arg_cap, cap) != Status::Ok) return IrArgId{};
        irstore(program)->arg_cap = cap;
    }
    U32 id = irstore(program)->arg_count;
    irstore(program)->arg_atom[id] = ir_atom_idx(atom);
    irstore(program)->arg_pred[id] = id_none();
    irstore(program)->arg_pred_name[id] = SymId{};
    irstore(program)->arg_count += 1;
    return ir_arg_from_idx(id);
}

Status program_add_phi_arg(Program* program, IrAtomId atom, IrStmtId pred) noexcept {
    IrArgId arg = program_add_arg(program, atom);
    if (ir_arg_none(arg)) return Status::Full;
    irstore(program)->arg_pred[ir_arg_idx(arg)] = ir_stmt_idx(pred);
    return Status::Ok;
}

Status program_add_phi_pred(Program* program, IrAtomId atom, SymId pred) noexcept {
    IrArgId arg = program_add_arg(program, atom);
    if (ir_arg_none(arg)) return Status::Full;
    irstore(program)->arg_pred_name[ir_arg_idx(arg)] = pred;
    irstore(program)->arg_pred[ir_arg_idx(arg)] = id_none();
    return Status::Ok;
}

Status program_set_br(Program* program, IrStmtId br, SymId then_name, SymId else_name) noexcept {
    if (program == nullptr || !ir_stmt_live(program, br)) return Status::BadArg;
    irstore(program)->stmt_sym[ir_stmt_idx(br)] = then_name;
    irstore(program)->stmt_dst[ir_stmt_idx(br)] = else_name;
    irstore(program)->stmt_arg_begin[ir_stmt_idx(br)] = irstore(program)->arg_count;
    if (program_add_phi_pred(program, IrAtomId{}, then_name) != Status::Ok) return Status::Full;
    if (program_add_phi_pred(program, IrAtomId{}, else_name) != Status::Ok) return Status::Full;
    irstore(program)->stmt_arg_count[ir_stmt_idx(br)] = 2;
    return Status::Ok;
}

static Status ensure_routines(Program* program) noexcept {
    if (irstore(program)->routine_count < irstore(program)->routine_cap) return Status::Ok;
    U32 cap = next_cap(irstore(program)->routine_cap);
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->routine_name), sizeof(SymId), irstore(program)->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->routine_param_begin), sizeof(U32), irstore(program)->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->routine_param_count), sizeof(U32), irstore(program)->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->routine_entry), sizeof(U32), irstore(program)->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->routine_result), sizeof(U8), irstore(program)->routine_cap, cap) != Status::Ok) return Status::Full;
    irstore(program)->routine_cap = cap;
    return Status::Ok;
}

IrRoutineId program_add_routine(Program* program, SymId name) noexcept {
    if (ensure_routines(program) != Status::Ok) return IrRoutineId{};
    U32 id = irstore(program)->routine_count++;
    irstore(program)->routine_name[id] = name;
    irstore(program)->routine_param_begin[id] = irstore(program)->param_count;
    irstore(program)->routine_param_count[id] = 0;
    irstore(program)->routine_entry[id] = id_none();
    irstore(program)->routine_result[id] = static_cast<U8>(Type::Int);
    return ir_routine_from_idx(id);
}

static Status ensure_sprites(Program* program) noexcept {
    if (irstore(program)->sprite_count < irstore(program)->sprite_cap) return Status::Ok;
    U32 cap = next_cap(irstore(program)->sprite_cap);
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->sprite_name), sizeof(SymId), irstore(program)->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->sprite_param_begin), sizeof(U32), irstore(program)->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->sprite_param_count), sizeof(U32), irstore(program)->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->sprite_slot_begin), sizeof(U32), irstore(program)->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->sprite_slot_count), sizeof(U32), irstore(program)->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->sprite_entry), sizeof(U32), irstore(program)->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->sprite_origin), sizeof(U32), irstore(program)->sprite_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->sprite_class), sizeof(U32), irstore(program)->sprite_cap, cap) != Status::Ok) return Status::Full;
    irstore(program)->sprite_cap = cap;
    return Status::Ok;
}

IrSpriteId program_add_sprite(Program* program, SymId name) noexcept {
    if (ensure_sprites(program) != Status::Ok) return IrSpriteId{};
    U32 id = irstore(program)->sprite_count++;
    irstore(program)->sprite_name[id] = name;
    irstore(program)->sprite_param_begin[id] = irstore(program)->param_count;
    irstore(program)->sprite_param_count[id] = 0;
    irstore(program)->sprite_slot_begin[id] = irstore(program)->slot_count;
    irstore(program)->sprite_slot_count[id] = 0;
    irstore(program)->sprite_entry[id] = id_none();
    irstore(program)->sprite_origin[id] = id;
    irstore(program)->sprite_class[id] = id_none();
    return ir_sprite_from_idx(id);
}

static Status ensure_classes(Program* program) noexcept {
    if (irstore(program)->class_count < irstore(program)->class_cap) return Status::Ok;
    U32 cap = next_cap(irstore(program)->class_cap);
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->class_name), sizeof(SymId), irstore(program)->class_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->class_slot_count), sizeof(U32), irstore(program)->class_cap, cap) != Status::Ok) return Status::Full;
    irstore(program)->class_cap = cap;
    return Status::Ok;
}

IrClassId program_add_class(Program* program, SymId name) noexcept {
    if (ensure_classes(program) != Status::Ok) return IrClassId{};
    U32 id = irstore(program)->class_count++;
    irstore(program)->class_name[id] = name;
    irstore(program)->class_slot_count[id] = 0;
    return ir_class_from_idx(id);
}

static Status ensure_bufs(Program* program) noexcept {
    if (irstore(program)->buf_count < irstore(program)->buf_cap) return Status::Ok;
    U32 cap = next_cap(irstore(program)->buf_cap);
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->buf_name), sizeof(SymId), irstore(program)->buf_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->buf_bt), sizeof(U8), irstore(program)->buf_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->buf_kind), sizeof(U8), irstore(program)->buf_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->buf_size), sizeof(U32), irstore(program)->buf_cap, cap) != Status::Ok) return Status::Full;
    irstore(program)->buf_cap = cap;
    return Status::Ok;
}

IrBufId program_add_buf(Program* program, SymId name) noexcept {
    if (ensure_bufs(program) != Status::Ok) return IrBufId{};
    U32 id = irstore(program)->buf_count++;
    irstore(program)->buf_name[id] = name;
    irstore(program)->buf_bt[id] = static_cast<U8>(BindTime::Infer);
    irstore(program)->buf_kind[id] = static_cast<U8>(BufKind::Explicit);
    irstore(program)->buf_size[id] = 0;
    return ir_buf_from_idx(id);
}

IrParamId program_add_param(Program* program, SymId name) noexcept {
    if (program == nullptr) return IrParamId{};
    if (irstore(program)->param_count == irstore(program)->param_cap) {
        U32 cap = next_cap(irstore(program)->param_cap);
        if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->param_name), sizeof(SymId), irstore(program)->param_cap, cap) != Status::Ok) return IrParamId{};
        if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->param_type), sizeof(U8), irstore(program)->param_cap, cap) != Status::Ok) return IrParamId{};
        if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->param_class), sizeof(U32), irstore(program)->param_cap, cap) != Status::Ok) return IrParamId{};
        if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->param_bt), sizeof(U8), irstore(program)->param_cap, cap) != Status::Ok) return IrParamId{};
        irstore(program)->param_cap = cap;
    }
    U32 id = irstore(program)->param_count;
    irstore(program)->param_name[id] = name;
    irstore(program)->param_type[id] = static_cast<U8>(Type::Int);
    irstore(program)->param_class[id] = id_none();
    irstore(program)->param_bt[id] = static_cast<U8>(BindTime::Infer);
    irstore(program)->param_count += 1;
    return ir_param_from_idx(id);
}

IrSlotId program_add_slot(Program* program, IrSpriteId sprite, SymId var_name) noexcept {
    if (program == nullptr) return IrSlotId{};
    if (irstore(program)->slot_count == irstore(program)->slot_cap) {
        U32 cap = next_cap(irstore(program)->slot_cap);
        if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->slot_sprite), sizeof(U32), irstore(program)->slot_cap, cap) != Status::Ok) return IrSlotId{};
        if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->slot_owner_name), sizeof(SymId), irstore(program)->slot_cap, cap) != Status::Ok) return IrSlotId{};
        if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->slot_name), sizeof(SymId), irstore(program)->slot_cap, cap) != Status::Ok) return IrSlotId{};
        if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->slot_class), sizeof(U32), irstore(program)->slot_cap, cap) != Status::Ok) return IrSlotId{};
        if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->slot_offset), sizeof(U32), irstore(program)->slot_cap, cap) != Status::Ok) return IrSlotId{};
        if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->slot_type), sizeof(U8), irstore(program)->slot_cap, cap) != Status::Ok) return IrSlotId{};
        if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->slot_bt), sizeof(U8), irstore(program)->slot_cap, cap) != Status::Ok) return IrSlotId{};
        if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->slot_init_data), sizeof(I64), irstore(program)->slot_cap, cap) != Status::Ok) return IrSlotId{};
        if (grow_bytes(irstore(program)->arena, reinterpret_cast<Void**>(&irstore(program)->slot_init_kind), sizeof(U8), irstore(program)->slot_cap, cap) != Status::Ok) return IrSlotId{};
        irstore(program)->slot_cap = cap;
    }
    irstore(program)->slot_sprite[irstore(program)->slot_count] = ir_sprite_idx(sprite);
    irstore(program)->slot_owner_name[irstore(program)->slot_count] = ir_sprite_live(program, sprite) ? irstore(program)->sprite_name[ir_sprite_idx(sprite)] : SymId{};
    irstore(program)->slot_name[irstore(program)->slot_count] = var_name;
    irstore(program)->slot_class[irstore(program)->slot_count] = id_none();
    irstore(program)->slot_offset[irstore(program)->slot_count] = 0;
    irstore(program)->slot_type[irstore(program)->slot_count] = static_cast<U8>(Type::Int);
    irstore(program)->slot_bt[irstore(program)->slot_count] = static_cast<U8>(BindTime::Infer);
    irstore(program)->slot_init_data[irstore(program)->slot_count] = 0;
    irstore(program)->slot_init_kind[irstore(program)->slot_count] = static_cast<U8>(ValKind::Int);
    U32 id = irstore(program)->slot_count;
    irstore(program)->slot_count += 1;
    return ir_slot_from_idx(id);
}

Status program_layout_classes(ArcState* st, Program* program) noexcept {
    if (st == nullptr || program == nullptr) return Status::BadArg;
    for (U32 c = 0; c < irstore(program)->class_count; ++c) irstore(program)->class_slot_count[c] = 0;
    for (U32 i = 0; i < irstore(program)->slot_count; ++i) {
        U32 sprite = irstore(program)->slot_sprite[i];
        if (sprite >= irstore(program)->sprite_count) return Status::BadArg;
        U32 cls = irstore(program)->sprite_class[sprite];
        if (cls >= irstore(program)->class_count) return Status::BadArg;
        irstore(program)->slot_class[i] = cls;
        irstore(program)->slot_offset[i] = 1u + irstore(program)->class_slot_count[cls];
        irstore(program)->class_slot_count[cls] += 1;
    }
    return Status::Ok;
}

static Bool stmt_is_term(U8 op) noexcept { return op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame) || op == static_cast<U8>(StmtOp::Return) || op == static_cast<U8>(StmtOp::Halt) || op == static_cast<U8>(StmtOp::Jmp) || op == static_cast<U8>(StmtOp::Br); }

Status program_validate(ArcState* st, const Program* program) noexcept {
    if (st == nullptr || program == nullptr) return Status::BadArg;
    SymId main_name = irstore(program)->syms == nullptr ? SymId{} : sym_find(irstore(program)->syms, "main", 4);
    if (sym_none(main_name)) return Status::BadArg;
    IrSpriteId main = program_find_sprite(program, main_name);
    if (ir_sprite_none(main)) return Status::BadArg;
    if (irstore(program)->main_sprite != ir_sprite_idx(main)) return Status::BadArg;

    for (U32 r = 0; r < irstore(program)->routine_count; ++r) {
        if (irstore(program)->routine_entry[r] == id_none() || irstore(program)->routine_entry[r] >= irstore(program)->stmt_count) return Status::BadArg;
        for (U32 o = 0; o < r; ++o) {
            if (irstore(program)->routine_name[o] == irstore(program)->routine_name[r]) return Status::BadArg;
        }
    }
    for (U32 s = 0; s < irstore(program)->sprite_count; ++s) {
        if (irstore(program)->sprite_entry[s] == id_none() || irstore(program)->sprite_entry[s] >= irstore(program)->stmt_count) return Status::BadArg;
        if (irstore(program)->sprite_param_count[s] == 0) return Status::BadArg;
        if (irstore(program)->sprite_class[s] >= irstore(program)->class_count) return Status::BadArg;
        for (U32 o = 0; o < s; ++o) {
            if (irstore(program)->sprite_name[o] == irstore(program)->sprite_name[s]) return Status::BadArg;
        }
        if (!ir_routine_none(program_find_routine(program, irstore(program)->sprite_name[s]))) return Status::BadArg;
    }
    for (U32 b = 0; b < irstore(program)->buf_count; ++b) {
        if (irstore(program)->syms == nullptr || sym_none(irstore(program)->buf_name[b]) || sym_none(sym_find(irstore(program)->syms, sym_text(irstore(program)->syms, irstore(program)->buf_name[b]), sym_len(irstore(program)->syms, irstore(program)->buf_name[b])))) return Status::BadArg;
        for (U32 o = 0; o < b; ++o) {
            if (irstore(program)->buf_name[o] == irstore(program)->buf_name[b]) return Status::BadArg;
        }
        if (!ir_class_none(program_find_class(program, irstore(program)->buf_name[b]))) return Status::BadArg;
        if (!ir_routine_none(program_find_routine(program, irstore(program)->buf_name[b]))) return Status::BadArg;
        if (!ir_sprite_none(program_find_sprite(program, irstore(program)->buf_name[b]))) return Status::BadArg;
    }

    U32* routine_jobs = static_cast<U32*>(arena_alloc(irstore(program)->arena, sizeof(U32) * (irstore(program)->stmt_count + 1u), 4));
    U32* sprite_jobs = static_cast<U32*>(arena_alloc(irstore(program)->arena, sizeof(U32) * (irstore(program)->stmt_count + 1u), 4));
    if (routine_jobs == nullptr || sprite_jobs == nullptr) return Status::Full;
    U32 routine_n = 0;
    U32 sprite_n = 0;

    U8* seen = static_cast<U8*>(arena_alloc(irstore(program)->arena, irstore(program)->stmt_count + 1u, 1));
    U32* stack = static_cast<U32*>(arena_alloc(irstore(program)->arena, sizeof(U32) * (irstore(program)->stmt_count + 1u), 4));
    if (seen == nullptr || stack == nullptr) return Status::Full;

    for (U32 r = 0; r < irstore(program)->routine_count; ++r) {
        mem_set(seen, 0, irstore(program)->stmt_count);
        U32 sp = 0;
        stack[sp++] = irstore(program)->routine_entry[r];
        Bool saw_return = false;
        while (sp != 0) {
            U32 pc = stack[--sp];
            if (pc == id_none() || pc >= irstore(program)->stmt_count) return Status::BadArg;
            if (seen[pc]) continue;
            seen[pc] = 1;
            routine_jobs[routine_n++] = pc;
            U8 op = irstore(program)->stmt_op[pc];
            if (op == static_cast<U8>(StmtOp::Return)) saw_return = true;
            if (op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame) || op == static_cast<U8>(StmtOp::Halt) || op == static_cast<U8>(StmtOp::Frame) || op == static_cast<U8>(StmtOp::Alloc)) return Status::BadArg;
            if (op == static_cast<U8>(StmtOp::Call)) {
                if (irstore(program)->stmt_c[pc] >= irstore(program)->routine_count) return Status::BadArg;
                U32 callee = irstore(program)->stmt_c[pc];
                if (irstore(program)->stmt_arg_count[pc] != irstore(program)->routine_param_count[callee]) return Status::BadArg;
            }
            if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
                if (irstore(program)->stmt_b[pc] == id_none() || irstore(program)->stmt_c[pc] == id_none()) return Status::BadArg;
                stack[sp++] = irstore(program)->stmt_b[pc];
                stack[sp++] = irstore(program)->stmt_c[pc];
            } else if (op == static_cast<U8>(StmtOp::Jmp)) {
                if (irstore(program)->stmt_b[pc] == id_none() || irstore(program)->stmt_b[pc] >= irstore(program)->stmt_count) return Status::BadArg;
                stack[sp++] = irstore(program)->stmt_b[pc];
            } else if (irstore(program)->stmt_next[pc] != id_none()) {
                stack[sp++] = irstore(program)->stmt_next[pc];
            } else if (!stmt_is_term(op) && op != static_cast<U8>(StmtOp::Return)) {
                return Status::BadArg;
            }
        }
        if (!saw_return) return Status::BadArg;
    }

    for (U32 s = 0; s < irstore(program)->sprite_count; ++s) {
        mem_set(seen, 0, irstore(program)->stmt_count);
        U32 sp = 0;
        stack[sp++] = irstore(program)->sprite_entry[s];
        Bool saw_exit = false;
        while (sp != 0) {
            U32 pc = stack[--sp];
            if (pc == id_none() || pc >= irstore(program)->stmt_count) return Status::BadArg;
            if (seen[pc]) continue;
            seen[pc] = 1;
            sprite_jobs[sprite_n++] = pc;
            U8 op = irstore(program)->stmt_op[pc];
            if (op == static_cast<U8>(StmtOp::Return)) return Status::BadArg;
            if (op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame) || op == static_cast<U8>(StmtOp::Halt)) saw_exit = true;
            if (op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::Frame)) {
                if (irstore(program)->stmt_c[pc] >= irstore(program)->sprite_count) return Status::BadArg;
                U32 callee = irstore(program)->stmt_c[pc];
                if (op == static_cast<U8>(StmtOp::Frame) && irstore(program)->stmt_arg_count[pc] != 0) return Status::BadArg;
                if (op == static_cast<U8>(StmtOp::Tail) && irstore(program)->stmt_arg_count[pc] != irstore(program)->sprite_param_count[callee]) return Status::BadArg;
            }
            if (op == static_cast<U8>(StmtOp::TailFrame) && irstore(program)->stmt_a[pc] >= irstore(program)->atom_count) return Status::BadArg;
            if (op == static_cast<U8>(StmtOp::Alloc) && (sym_none(irstore(program)->stmt_dst[pc]) || irstore(program)->stmt_c[pc] >= irstore(program)->class_count)) return Status::BadArg;
            if ((op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufFree) || op == static_cast<U8>(StmtOp::BufRealloc)) && irstore(program)->stmt_c[pc] >= irstore(program)->buf_count) return Status::BadArg;
            if (op == static_cast<U8>(StmtOp::Call)) {
                if (irstore(program)->stmt_c[pc] >= irstore(program)->routine_count) return Status::BadArg;
                U32 callee = irstore(program)->stmt_c[pc];
                if (irstore(program)->stmt_arg_count[pc] != irstore(program)->routine_param_count[callee]) return Status::BadArg;
            }
            if (op == static_cast<U8>(StmtOp::Store)) {
                if (irstore(program)->stmt_slot[pc] >= irstore(program)->slot_count) return Status::BadArg;
            }
            if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
                if (irstore(program)->stmt_b[pc] == id_none() || irstore(program)->stmt_c[pc] == id_none()) return Status::BadArg;
                stack[sp++] = irstore(program)->stmt_b[pc];
                stack[sp++] = irstore(program)->stmt_c[pc];
            } else if (op == static_cast<U8>(StmtOp::Jmp)) {
                if (irstore(program)->stmt_b[pc] == id_none() || irstore(program)->stmt_b[pc] >= irstore(program)->stmt_count) return Status::BadArg;
                stack[sp++] = irstore(program)->stmt_b[pc];
            } else if (irstore(program)->stmt_next[pc] != id_none()) {
                stack[sp++] = irstore(program)->stmt_next[pc];
            } else if (op != static_cast<U8>(StmtOp::Tail) && op != static_cast<U8>(StmtOp::TailFrame) && op != static_cast<U8>(StmtOp::Halt) && op != static_cast<U8>(StmtOp::If) && op != static_cast<U8>(StmtOp::Jmp) && op != static_cast<U8>(StmtOp::Br)) {
                return Status::BadArg;
            }
        }
        if (!saw_exit) return Status::BadArg;
    }

    (void)routine_jobs;
    (void)sprite_jobs;
    (void)routine_n;
    (void)sprite_n;
    return Status::Ok;
}

} // namespace pe
