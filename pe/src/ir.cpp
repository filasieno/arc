#include "pe/ir.hpp"
#include "pe/scope.hpp"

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

Status program_init(Program* program, Arena* arena) noexcept {
    if (program == nullptr || arena == nullptr) return Status::BadArg;
    mem_set(program, 0, sizeof(Program));
    program->arena = arena;
    program->main_sprite = kNone;
    program->str_cap = 256;
    program->str = static_cast<Char*>(arena_alloc(arena, program->str_cap, 1));
    if (program->str == nullptr) return Status::Full;
    program->names = static_cast<ScopeGraph*>(arena_alloc(arena, sizeof(ScopeGraph), alignof(ScopeGraph)));
    if (program->names == nullptr) return Status::Full;
    return scope_init(program->names, arena);
}

static Status ensure_str(Program* program, U32 need) noexcept {
    if (program->str_len + need <= program->str_cap) return Status::Ok;
    U32 cap = program->str_cap;
    while (program->str_len + need > cap) cap *= 2u;
    Char* next = static_cast<Char*>(arena_alloc(program->arena, cap, 1));
    if (next == nullptr) return Status::Full;
    mem_copy(next, program->str, program->str_len);
    program->str = next;
    program->str_cap = cap;
    return Status::Ok;
}

U32 program_intern(Program* program, const Char* text, U32 len) noexcept {
    U32 found = program_find_name(program, text, len);
    if (found != kNone) return found;
    if (program->name_count == program->name_cap) {
        U32 cap = next_cap(program->name_cap);
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->name_off), sizeof(U32), program->name_cap, cap) != Status::Ok) return kNone;
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->name_len), sizeof(U32), program->name_cap, cap) != Status::Ok) return kNone;
        program->name_cap = cap;
    }
    if (ensure_str(program, len + 1u) != Status::Ok) return kNone;
    U32 id = program->name_count++;
    program->name_off[id] = program->str_len;
    program->name_len[id] = len;
    mem_copy(program->str + program->str_len, text, len);
    program->str[program->str_len + len] = 0;
    program->str_len += len + 1u;
    return id;
}

const Char* program_name(const Program* program, U32 name) noexcept {
    if (name >= program->name_count) return "";
    return program->str + program->name_off[name];
}

U32 program_find_name(const Program* program, const Char* text, U32 len) noexcept {
    for (U32 i = 0; i < program->name_count; ++i) {
        if (mem_eq(program->str + program->name_off[i], program->name_len[i], text, len)) return i;
    }
    return kNone;
}

U32 program_find_routine(const Program* program, U32 name) noexcept {
    for (U32 i = 0; i < program->routine_count; ++i) {
        if (program->routine_name[i] == name) return i;
    }
    return kNone;
}

U32 program_find_sprite(const Program* program, U32 name) noexcept {
    for (U32 i = 0; i < program->sprite_count; ++i) {
        if (program->sprite_name[i] == name) return i;
    }
    return kNone;
}

U32 program_sprite_value_argc(const Program* program, U32 sprite) noexcept {
    if (program == nullptr || sprite >= program->sprite_count) return 0;
    U32 n = 0;
    U32 begin = program->sprite_param_begin[sprite];
    U32 count = program->sprite_param_count[sprite];
    for (U32 i = 0; i < count; ++i) {
        if (program->param_type[begin + i] != static_cast<U8>(Type::Frame)) ++n;
    }
    return n;
}

U32 program_sprite_value_param(const Program* program, U32 sprite, U32 value_index) noexcept {
    if (program == nullptr || sprite >= program->sprite_count) return kNone;
    U32 seen = 0;
    U32 begin = program->sprite_param_begin[sprite];
    U32 count = program->sprite_param_count[sprite];
    for (U32 i = 0; i < count; ++i) {
        if (program->param_type[begin + i] == static_cast<U8>(Type::Frame)) continue;
        if (seen == value_index) return begin + i;
        ++seen;
    }
    return kNone;
}

U32 program_find_class(const Program* program, U32 name) noexcept {
    for (U32 i = 0; i < program->class_count; ++i) {
        if (program->class_name[i] == name) return i;
    }
    return kNone;
}

U32 program_find_buf(const Program* program, U32 name) noexcept {
    for (U32 i = 0; i < program->buf_count; ++i) {
        if (program->buf_name[i] == name) return i;
    }
    return kNone;
}

U32 program_find_slot(const Program* program, U32 sprite_name, U32 var_name) noexcept {
    for (U32 i = 0; i < program->slot_count; ++i) {
        if (program->slot_name[i] != var_name) continue;
        U32 owner = program->slot_sprite[i];
        if (program->slots_indexed) {
            if (owner < program->sprite_count && program->sprite_name[owner] == sprite_name) return i;
        } else if (owner == sprite_name) {
            return i;
        }
    }
    return kNone;
}

static Status ensure_atoms(Program* program) noexcept {
    if (program->atom_count < program->atom_cap) return Status::Ok;
    U32 cap = next_cap(program->atom_cap);
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->atom_op), sizeof(U8), program->atom_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->atom_kind), sizeof(U8), program->atom_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->atom_payload), sizeof(I64), program->atom_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->atom_frame), sizeof(U32), program->atom_cap, cap) != Status::Ok) return Status::Full;
    program->atom_cap = cap;
    return Status::Ok;
}

U32 program_add_atom(Program* program, AtomOp op, I64 payload) noexcept {
    if (ensure_atoms(program) != Status::Ok) return kNone;
    U32 id = program->atom_count++;
    program->atom_op[id] = static_cast<U8>(op);
    program->atom_payload[id] = payload;
    program->atom_frame[id] = kNone;
    if (op == AtomOp::Bool) program->atom_kind[id] = static_cast<U8>(ValKind::Bool);
    else if (op == AtomOp::Float) program->atom_kind[id] = static_cast<U8>(ValKind::F64);
    else program->atom_kind[id] = static_cast<U8>(ValKind::Int);
    return id;
}

Void program_set_atom_kind(Program* program, U32 atom, U8 kind) noexcept {
    if (atom < program->atom_count) program->atom_kind[atom] = kind;
}

Void program_set_atom_frame(Program* program, U32 atom, U32 frame) noexcept {
    if (atom < program->atom_count) program->atom_frame[atom] = frame;
}

static Status ensure_stmts(Program* program) noexcept {
    if (program->stmt_count < program->stmt_cap) return Status::Ok;
    U32 cap = next_cap(program->stmt_cap);
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_op), sizeof(U8), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_dst), sizeof(U32), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_a), sizeof(U32), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_b), sizeof(U32), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_c), sizeof(U32), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_next), sizeof(U32), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_arg_begin), sizeof(U32), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_arg_count), sizeof(U32), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_type), sizeof(U8), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_bt), sizeof(U8), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->stmt_flags), sizeof(U32), program->stmt_cap, cap) != Status::Ok) return Status::Full;
    program->stmt_cap = cap;
    return Status::Ok;
}

U32 program_add_stmt(Program* program, StmtOp op) noexcept {
    if (ensure_stmts(program) != Status::Ok) return kNone;
    U32 id = program->stmt_count++;
    program->stmt_op[id] = static_cast<U8>(op);
    program->stmt_dst[id] = kNone;
    program->stmt_a[id] = kNone;
    program->stmt_b[id] = kNone;
    program->stmt_c[id] = kNone;
    program->stmt_next[id] = kNone;
    program->stmt_arg_begin[id] = program->arg_count;
    program->stmt_arg_count[id] = 0;
    program->stmt_type[id] = static_cast<U8>(Type::Int);
    program->stmt_bt[id] = static_cast<U8>(BindTime::Infer);
    program->stmt_flags[id] = 0;
    return id;
}

Status program_add_arg(Program* program, U32 atom) noexcept {
    if (program->arg_count == program->arg_cap) {
        U32 cap = next_cap(program->arg_cap);
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->arg_atom), sizeof(U32), program->arg_cap, cap) != Status::Ok) return Status::Full;
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->arg_pred), sizeof(U32), program->arg_cap, cap) != Status::Ok) return Status::Full;
        program->arg_cap = cap;
    }
    program->arg_atom[program->arg_count] = atom;
    program->arg_pred[program->arg_count] = kNone;
    program->arg_count += 1;
    return Status::Ok;
}

Status program_add_phi_arg(Program* program, U32 atom, U32 pred) noexcept {
    Status st = program_add_arg(program, atom);
    if (st != Status::Ok) return st;
    program->arg_pred[program->arg_count - 1u] = pred;
    return Status::Ok;
}

Status program_set_br(Program* program, U32 br, U32 then_name, U32 else_name) noexcept {
    if (program == nullptr || br >= program->stmt_count) return Status::BadArg;
    program->stmt_b[br] = then_name;
    program->stmt_c[br] = else_name;
    program->stmt_arg_begin[br] = program->arg_count;
    if (program_add_phi_arg(program, kNone, then_name) != Status::Ok) return Status::Full;
    if (program_add_phi_arg(program, kNone, else_name) != Status::Ok) return Status::Full;
    program->stmt_arg_count[br] = 2;
    return Status::Ok;
}

static Status ensure_routines(Program* program) noexcept {
    if (program->routine_count < program->routine_cap) return Status::Ok;
    U32 cap = next_cap(program->routine_cap);
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->routine_name), sizeof(U32), program->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->routine_param_begin), sizeof(U32), program->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->routine_param_count), sizeof(U32), program->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->routine_entry), sizeof(U32), program->routine_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->routine_result), sizeof(U8), program->routine_cap, cap) != Status::Ok) return Status::Full;
    program->routine_cap = cap;
    return Status::Ok;
}

U32 program_add_routine(Program* program, U32 name) noexcept {
    if (ensure_routines(program) != Status::Ok) return kNone;
    U32 id = program->routine_count++;
    program->routine_name[id] = name;
    program->routine_param_begin[id] = program->param_count;
    program->routine_param_count[id] = 0;
    program->routine_entry[id] = kNone;
    program->routine_result[id] = static_cast<U8>(Type::Int);
    return id;
}

static Status ensure_sprites(Program* program) noexcept {
    if (program->sprite_count < program->sprite_cap) return Status::Ok;
    U32 cap = next_cap(program->sprite_cap);
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->sprite_name), sizeof(U32), program->sprite_cap, cap) != Status::Ok) return Status::Full;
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

U32 program_add_sprite(Program* program, U32 name) noexcept {
    if (ensure_sprites(program) != Status::Ok) return kNone;
    U32 id = program->sprite_count++;
    program->sprite_name[id] = name;
    program->sprite_param_begin[id] = program->param_count;
    program->sprite_param_count[id] = 0;
    program->sprite_slot_begin[id] = program->slot_count;
    program->sprite_slot_count[id] = 0;
    program->sprite_entry[id] = kNone;
    program->sprite_origin[id] = id;
    program->sprite_class[id] = kNone;
    return id;
}

static Status ensure_classes(Program* program) noexcept {
    if (program->class_count < program->class_cap) return Status::Ok;
    U32 cap = next_cap(program->class_cap);
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->class_name), sizeof(U32), program->class_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->class_slot_count), sizeof(U32), program->class_cap, cap) != Status::Ok) return Status::Full;
    program->class_cap = cap;
    return Status::Ok;
}

U32 program_add_class(Program* program, U32 name) noexcept {
    if (ensure_classes(program) != Status::Ok) return kNone;
    U32 id = program->class_count++;
    program->class_name[id] = name;
    program->class_slot_count[id] = 0;
    return id;
}

static Status ensure_bufs(Program* program) noexcept {
    if (program->buf_count < program->buf_cap) return Status::Ok;
    U32 cap = next_cap(program->buf_cap);
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->buf_name), sizeof(U32), program->buf_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->buf_bt), sizeof(U8), program->buf_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->buf_kind), sizeof(U8), program->buf_cap, cap) != Status::Ok) return Status::Full;
    if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->buf_size), sizeof(U32), program->buf_cap, cap) != Status::Ok) return Status::Full;
    program->buf_cap = cap;
    return Status::Ok;
}

U32 program_add_buf(Program* program, U32 name) noexcept {
    if (ensure_bufs(program) != Status::Ok) return kNone;
    U32 id = program->buf_count++;
    program->buf_name[id] = name;
    program->buf_bt[id] = static_cast<U8>(BindTime::Infer);
    program->buf_kind[id] = static_cast<U8>(BufKind::Explicit);
    program->buf_size[id] = 0;
    return id;
}

Status program_add_param(Program* program, U32 name) noexcept {
    if (program->param_count == program->param_cap) {
        U32 cap = next_cap(program->param_cap);
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->param_name), sizeof(U32), program->param_cap, cap) != Status::Ok) return Status::Full;
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->param_type), sizeof(U8), program->param_cap, cap) != Status::Ok) return Status::Full;
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->param_class), sizeof(U32), program->param_cap, cap) != Status::Ok) return Status::Full;
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->param_bt), sizeof(U8), program->param_cap, cap) != Status::Ok) return Status::Full;
        program->param_cap = cap;
    }
    program->param_name[program->param_count] = name;
    program->param_type[program->param_count] = static_cast<U8>(Type::Int);
    program->param_class[program->param_count] = kNone;
    program->param_bt[program->param_count] = static_cast<U8>(BindTime::Infer);
    program->param_count += 1;
    return Status::Ok;
}

Status program_add_slot(Program* program, U32 sprite, U32 var_name) noexcept {
    if (program->slot_count == program->slot_cap) {
        U32 cap = next_cap(program->slot_cap);
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->slot_sprite), sizeof(U32), program->slot_cap, cap) != Status::Ok) return Status::Full;
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->slot_owner_name), sizeof(U32), program->slot_cap, cap) != Status::Ok) return Status::Full;
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->slot_name), sizeof(U32), program->slot_cap, cap) != Status::Ok) return Status::Full;
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->slot_class), sizeof(U32), program->slot_cap, cap) != Status::Ok) return Status::Full;
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->slot_offset), sizeof(U32), program->slot_cap, cap) != Status::Ok) return Status::Full;
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->slot_type), sizeof(U8), program->slot_cap, cap) != Status::Ok) return Status::Full;
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->slot_bt), sizeof(U8), program->slot_cap, cap) != Status::Ok) return Status::Full;
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->slot_init_data), sizeof(I64), program->slot_cap, cap) != Status::Ok) return Status::Full;
        if (grow_bytes(program->arena, reinterpret_cast<Void**>(&program->slot_init_kind), sizeof(U8), program->slot_cap, cap) != Status::Ok) return Status::Full;
        program->slot_cap = cap;
    }
    program->slot_sprite[program->slot_count] = sprite;
    program->slot_owner_name[program->slot_count] = sprite;
    program->slot_name[program->slot_count] = var_name;
    program->slot_class[program->slot_count] = kNone;
    program->slot_offset[program->slot_count] = 0;
    program->slot_type[program->slot_count] = static_cast<U8>(Type::Int);
    program->slot_bt[program->slot_count] = static_cast<U8>(BindTime::Infer);
    program->slot_init_data[program->slot_count] = 0;
    program->slot_init_kind[program->slot_count] = static_cast<U8>(ValKind::Int);
    program->slot_count += 1;
    return Status::Ok;
}

Status program_layout_classes(Program* program) noexcept {
    if (program == nullptr) return Status::BadArg;
    for (U32 c = 0; c < program->class_count; ++c) program->class_slot_count[c] = 0;
    for (U32 i = 0; i < program->slot_count; ++i) {
        U32 sprite = program->slot_sprite[i];
        if (sprite >= program->sprite_count) return Status::BadArg;
        U32 cls = program->sprite_class[sprite];
        if (cls >= program->class_count) return Status::BadArg;
        program->slot_class[i] = cls;
        program->slot_offset[i] = 1u + program->class_slot_count[cls];
        program->class_slot_count[cls] += 1;
    }
    return Status::Ok;
}

static Bool stmt_is_term(U8 op) noexcept { return op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame) || op == static_cast<U8>(StmtOp::Return) || op == static_cast<U8>(StmtOp::Halt) || op == static_cast<U8>(StmtOp::Jmp) || op == static_cast<U8>(StmtOp::Br); }

Status program_validate(const Program* program) noexcept {
    if (program == nullptr) return Status::BadArg;
    U32 main_name = program_find_name(program, "main", 4);
    if (main_name == kNone) return Status::BadArg;
    U32 main = program_find_sprite(program, main_name);
    if (main == kNone) return Status::BadArg;
    if (program->main_sprite != main) return Status::BadArg;

    for (U32 r = 0; r < program->routine_count; ++r) {
        if (program->routine_entry[r] == kNone || program->routine_entry[r] >= program->stmt_count) return Status::BadArg;
        for (U32 o = 0; o < r; ++o) {
            if (program->routine_name[o] == program->routine_name[r]) return Status::BadArg;
        }
    }
    for (U32 s = 0; s < program->sprite_count; ++s) {
        if (program->sprite_entry[s] == kNone || program->sprite_entry[s] >= program->stmt_count) return Status::BadArg;
        if (program->sprite_param_count[s] == 0) return Status::BadArg;
        if (program->sprite_class[s] >= program->class_count) return Status::BadArg;
        for (U32 o = 0; o < s; ++o) {
            if (program->sprite_name[o] == program->sprite_name[s]) return Status::BadArg;
        }
        if (program_find_routine(program, program->sprite_name[s]) != kNone) return Status::BadArg;
    }
    for (U32 b = 0; b < program->buf_count; ++b) {
        if (program->buf_name[b] >= program->name_count) return Status::BadArg;
        for (U32 o = 0; o < b; ++o) {
            if (program->buf_name[o] == program->buf_name[b]) return Status::BadArg;
        }
        if (program_find_class(program, program->buf_name[b]) != kNone) return Status::BadArg;
        if (program_find_routine(program, program->buf_name[b]) != kNone) return Status::BadArg;
        if (program_find_sprite(program, program->buf_name[b]) != kNone) return Status::BadArg;
    }

    U32* routine_jobs = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    U32* sprite_jobs = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    if (routine_jobs == nullptr || sprite_jobs == nullptr) return Status::Full;
    U32 routine_n = 0;
    U32 sprite_n = 0;

    U8* seen = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    U32* stack = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    if (seen == nullptr || stack == nullptr) return Status::Full;

    for (U32 r = 0; r < program->routine_count; ++r) {
        mem_set(seen, 0, program->stmt_count);
        U32 sp = 0;
        stack[sp++] = program->routine_entry[r];
        Bool saw_return = false;
        while (sp != 0) {
            U32 pc = stack[--sp];
            if (pc == kNone || pc >= program->stmt_count) return Status::BadArg;
            if (seen[pc]) continue;
            seen[pc] = 1;
            routine_jobs[routine_n++] = pc;
            U8 op = program->stmt_op[pc];
            if (op == static_cast<U8>(StmtOp::Return)) saw_return = true;
            if (op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame) || op == static_cast<U8>(StmtOp::Halt) || op == static_cast<U8>(StmtOp::Frame) || op == static_cast<U8>(StmtOp::Alloc)) return Status::BadArg;
            if (op == static_cast<U8>(StmtOp::Call)) {
                if (program->stmt_c[pc] >= program->routine_count) return Status::BadArg;
                U32 callee = program->stmt_c[pc];
                if (program->stmt_arg_count[pc] != program->routine_param_count[callee]) return Status::BadArg;
            }
            if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
                if (program->stmt_b[pc] == kNone || program->stmt_c[pc] == kNone) return Status::BadArg;
                stack[sp++] = program->stmt_b[pc];
                stack[sp++] = program->stmt_c[pc];
            } else if (op == static_cast<U8>(StmtOp::Jmp)) {
                if (program->stmt_b[pc] == kNone || program->stmt_b[pc] >= program->stmt_count) return Status::BadArg;
                stack[sp++] = program->stmt_b[pc];
            } else if (program->stmt_next[pc] != kNone) {
                stack[sp++] = program->stmt_next[pc];
            } else if (!stmt_is_term(op) && op != static_cast<U8>(StmtOp::Return)) {
                return Status::BadArg;
            }
        }
        if (!saw_return) return Status::BadArg;
    }

    for (U32 s = 0; s < program->sprite_count; ++s) {
        mem_set(seen, 0, program->stmt_count);
        U32 sp = 0;
        stack[sp++] = program->sprite_entry[s];
        Bool saw_exit = false;
        while (sp != 0) {
            U32 pc = stack[--sp];
            if (pc == kNone || pc >= program->stmt_count) return Status::BadArg;
            if (seen[pc]) continue;
            seen[pc] = 1;
            sprite_jobs[sprite_n++] = pc;
            U8 op = program->stmt_op[pc];
            if (op == static_cast<U8>(StmtOp::Return)) return Status::BadArg;
            if (op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame) || op == static_cast<U8>(StmtOp::Halt)) saw_exit = true;
            if (op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::Frame)) {
                if (program->stmt_c[pc] >= program->sprite_count) return Status::BadArg;
                U32 callee = program->stmt_c[pc];
                if (op == static_cast<U8>(StmtOp::Frame) && program->stmt_arg_count[pc] != 0) return Status::BadArg;
                if (op == static_cast<U8>(StmtOp::Tail) && program->stmt_arg_count[pc] != program->sprite_param_count[callee]) return Status::BadArg;
            }
            if (op == static_cast<U8>(StmtOp::TailFrame) && program->stmt_a[pc] >= program->atom_count) return Status::BadArg;
            if (op == static_cast<U8>(StmtOp::Alloc) && (program->stmt_dst[pc] == kNone || program->stmt_c[pc] >= program->class_count)) return Status::BadArg;
            if ((op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufFree) || op == static_cast<U8>(StmtOp::BufRealloc)) && program->stmt_c[pc] >= program->buf_count) return Status::BadArg;
            if (op == static_cast<U8>(StmtOp::Call)) {
                if (program->stmt_c[pc] >= program->routine_count) return Status::BadArg;
                U32 callee = program->stmt_c[pc];
                if (program->stmt_arg_count[pc] != program->routine_param_count[callee]) return Status::BadArg;
            }
            if (op == static_cast<U8>(StmtOp::Store)) {
                if (program->stmt_dst[pc] >= program->slot_count) return Status::BadArg;
            }
            if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
                if (program->stmt_b[pc] == kNone || program->stmt_c[pc] == kNone) return Status::BadArg;
                stack[sp++] = program->stmt_b[pc];
                stack[sp++] = program->stmt_c[pc];
            } else if (op == static_cast<U8>(StmtOp::Jmp)) {
                if (program->stmt_b[pc] == kNone || program->stmt_b[pc] >= program->stmt_count) return Status::BadArg;
                stack[sp++] = program->stmt_b[pc];
            } else if (program->stmt_next[pc] != kNone) {
                stack[sp++] = program->stmt_next[pc];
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
