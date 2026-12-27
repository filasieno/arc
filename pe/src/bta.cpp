#include "pe/api.hpp"
#include "pe/bta.hpp"
#include "pe/mem.hpp"
#include "pe/sym.hpp"

namespace pe {

// Binding-time analysis (Jones):
// 1. Resolve labels, then walk each unit CFG and classify reachable pcs onto
//    one job list per statement opcode.
// 2. Load the opcode column first. Payload atoms load only inside that kernel.
// 3. Each kernel assumes every pc is already that opcode. Binding time is a
//    column: Static, Dynamic. Membership of a name in the static table is the
//    boolean; kernels join those columns, they do not re-decode annotations.
// 4. A static annotation is a demand that the name stay in the static table.
//    Constants enter as Static. Unannotated parameters enter as Dynamic.

enum class Bt : U8 { Static = 0, Dynamic = 1 };

struct BtaJobs {
    IrStmtList* ids[static_cast<U32>(StmtOp::Count)];
};

static Void bta_error(ParseError* error, const Char* msg) noexcept {
    if (error == nullptr || error->message[0] != 0) return;
    U32 n = 0;
    while (msg[n] != 0 && n + 1u < sizeof(error->message)) {
        error->message[n] = msg[n];
        ++n;
    }
    error->message[n] = 0;
}

static Bt join_bt(Bt a, Bt b) noexcept { return a == Bt::Dynamic || b == Bt::Dynamic ? Bt::Dynamic : Bt::Static; }

static const SymTab* bta_syms(const Program* program) noexcept { return program_syms(program); }

static U32 bta_name_count(const Program* program) noexcept {
    const SymTab* tab = bta_syms(program);
    U32 n = 0;
    if (tab == nullptr) return 0;
    for (SymId name = sym_first(tab); !sym_none(name); name = sym_next(tab, name)) ++n;
    return n;
}

static U32 bta_stmt_walk(const Program* program) noexcept {
    U32 n = 0;
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) ++n;
    return n;
}

static U32 bta_sprite_walk(const Program* program) noexcept {
    U32 n = 0;
    for (IrSpriteId sprite = ir_sprite_first(program); !ir_sprite_none(sprite); sprite = ir_next_sprite(program, sprite)) ++n;
    return n;
}

static U32 bta_routine_walk(const Program* program) noexcept {
    U32 n = 0;
    for (IrRoutineId routine = ir_routine_first(program); !ir_routine_none(routine); routine = ir_next_routine(program, routine)) ++n;
    return n;
}

static SymCol* bta_name_col(Program* program) noexcept {
    if (program == nullptr) return nullptr;
    return sym_col_alloc(program_arena(program), bta_syms(program));
}

static U8 name_get(const Program* program, const SymCol* col, SymId name) noexcept { (void)program; return sym_col_get(col, name); }

static Void name_set(const Program* program, SymCol* col, SymId name, U8 value) noexcept { (void)program; sym_col_set(col, name, value); }

static Void name_fill(const Program* program, SymCol* col, U8 value) noexcept {
    const SymTab* tab = bta_syms(program);
    if (tab == nullptr || col == nullptr) return;
    for (SymId name = sym_first(tab); !sym_none(name); name = sym_next(tab, name)) sym_col_set(col, name, value);
}

static Void name_copy(const Program* program, SymCol* dst, const SymCol* src) noexcept {
    const SymTab* tab = bta_syms(program);
    if (tab == nullptr || dst == nullptr || src == nullptr) return;
    for (SymId name = sym_first(tab); !sym_none(name); name = sym_next(tab, name)) sym_col_set(dst, name, sym_col_get(src, name));
}

static Bool name_known(const Program* program, SymId name) noexcept {
    const SymTab* tab = bta_syms(program);
    if (tab == nullptr || sym_none(name)) return false;
    for (SymId cur = sym_first(tab); !sym_none(cur); cur = sym_next(tab, cur)) {
        if (cur == name) return true;
    }
    return false;
}

static Status bta_jobs_init(Program* program, BtaJobs* jobs) noexcept {
    if (program == nullptr || jobs == nullptr) return Status::BadArg;
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
        jobs->ids[k] = ir_stmt_list_alloc(program_arena(program));
        if (jobs->ids[k] == nullptr || ir_stmt_list_init(jobs->ids[k], program) != Status::Ok) return Status::Full;
    }
    return Status::Ok;
}

static U8 stmt_map_get(const IdMap* map, IrStmtId id) noexcept {
    U8 value = 0;
    ir_stmt_map_get(map, id, &value);
    return value;
}
static Void stmt_map_set(IdMap* map, IrStmtId id, U8 value) noexcept { ir_stmt_map_set(map, id, &value); }
static U8 slot_map_get(const IdMap* map, IrSlotId id) noexcept {
    U8 value = 0;
    ir_slot_map_get(map, id, &value);
    return value;
}
static Void slot_map_set(IdMap* map, IrSlotId id, U8 value) noexcept { ir_slot_map_set(map, id, &value); }
static U8 param_map_get(const IdMap* map, IrParamId id) noexcept {
    U8 value = 0;
    ir_param_map_get(map, id, &value);
    return value;
}
static Void param_map_set(IdMap* map, IrParamId id, U8 value) noexcept { ir_param_map_set(map, id, &value); }
static U8 buf_map_get(const IdMap* map, IrBufId id) noexcept {
    U8 value = 0;
    ir_buf_map_get(map, id, &value);
    return value;
}
static Void buf_map_set(IdMap* map, IrBufId id, U8 value) noexcept { ir_buf_map_set(map, id, &value); }
static U8 sprite_map_get(const IdMap* map, IrSpriteId id) noexcept {
    U8 value = 0;
    ir_sprite_map_get(map, id, &value);
    return value;
}
static Void sprite_map_set(IdMap* map, IrSpriteId id, U8 value) noexcept { ir_sprite_map_set(map, id, &value); }
static U8 routine_map_get(const IdMap* map, IrRoutineId id) noexcept {
    U8 value = 0;
    ir_routine_map_get(map, id, &value);
    return value;
}
static Void routine_map_set(IdMap* map, IrRoutineId id, U8 value) noexcept { ir_routine_map_set(map, id, &value); }

static U8 stmt_div_get(const Program* program, const IdMap* stmt_div, IrStmtId id) noexcept {
    return stmt_div == nullptr ? ir_stmt_bt(program, id) : stmt_map_get(stmt_div, id);
}
static Void stmt_div_set(Program* program, IdMap* stmt_div, IrStmtId id, U8 value) noexcept {
    if (stmt_div == nullptr) ir_set_stmt_bt(program, id, value);
    else stmt_map_set(stmt_div, id, value);
}

static Void bits_clear(IdBitSet* set) noexcept { id_bitset_clear(set); }

static Status stmt_bits_col(const Program* program, IdBitSet* set) noexcept { return ir_stmt_bits_init(set, program); }
static Status stmt_map_col(const Program* program, IdMap* map) noexcept { return ir_stmt_map_init(map, program, 1); }
static Status slot_map_col(const Program* program, IdMap* map) noexcept { return ir_slot_map_init(map, program, 1); }
static Status param_map_col(const Program* program, IdMap* map) noexcept { return ir_param_map_init(map, program, 1); }
static Status buf_map_col(const Program* program, IdMap* map) noexcept { return ir_buf_map_init(map, program, 1); }
static Status sprite_map_col(const Program* program, IdMap* map) noexcept { return ir_sprite_map_init(map, program, 1); }
static Status routine_map_col(const Program* program, IdMap* map) noexcept { return ir_routine_map_init(map, program, 1); }
static Status sprite_bits_col(const Program* program, IdBitSet* set) noexcept { return ir_sprite_bits_init(set, program); }
static Status routine_bits_col(const Program* program, IdBitSet* set) noexcept { return ir_routine_bits_init(set, program); }


static Bt atom_bt(const Program* program, const SymCol* name_bt, const IdMap* slot_bt, IrAtomId atom) noexcept {
    if (!ir_atom_live(program, atom)) return Bt::Dynamic;
    U8 op = ir_atom_op(program, atom);
    if (op == static_cast<U8>(AtomOp::Int) || op == static_cast<U8>(AtomOp::Bool) || op == static_cast<U8>(AtomOp::Float)) return Bt::Static;
    if (op == static_cast<U8>(AtomOp::Local)) {
        SymId name = ir_atom_name(program, atom);
        if (!name_known(program, name)) return Bt::Dynamic;
        return static_cast<Bt>(name_get(program, name_bt, name));
    }
    if (op == static_cast<U8>(AtomOp::Slot)) {
        IrSlotId slot = ir_atom_slot(program, atom);
        if (!ir_slot_live(program, slot)) return Bt::Dynamic;
        Bt got = static_cast<Bt>(slot_map_get(slot_bt, slot));
        SymId frame = ir_atom_frame(program, atom);
        if (!name_known(program, frame)) return Bt::Dynamic;
        return join_bt(got, static_cast<Bt>(name_get(program, name_bt, frame)));
    }
    if (op == static_cast<U8>(AtomOp::Buf)) {
        IrBufId buf = ir_atom_buf(program, atom);
        if (!ir_buf_live(program, buf)) return Bt::Dynamic;
        if (ir_buf_bt(program, buf) == static_cast<U8>(BindTime::Dynamic)) return Bt::Dynamic;
        return Bt::Static;
    }
    return Bt::Dynamic;
}

static Status collect_unit(Program* program, IrStmtId entry, BtaJobs* jobs) noexcept {
    IdBitSet* seen = id_bitset_alloc(program_arena(program));
    IrStmtList* stack = ir_stmt_list_alloc(program_arena(program));
    if (stmt_bits_col(program, seen) != Status::Ok || ir_stmt_list_init(stack, program) != Status::Ok) return Status::Full;
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) ir_stmt_list_clear(jobs->ids[k]);
    if (!ir_stmt_none(entry) && ir_stmt_list_push(stack, entry) != Status::Ok) return Status::Full;
    while (!ir_stmt_list_empty(stack)) {
        IrStmtId pc = ir_stmt_list_pop(stack);
        if (ir_stmt_none(pc) || !ir_stmt_live(program, pc) || ir_stmt_bits_marked(seen, pc)) continue;
        ir_stmt_bits_mark(seen, pc);
        U8 op = ir_stmt_op(program, pc);
        if (op >= static_cast<U8>(StmtOp::Count)) return Status::BadArg;
        if (ir_stmt_list_push(jobs->ids[op], pc) != Status::Ok) return Status::Full;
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

static Bool kernel_const_let(Program* program, const IrStmtList* jobs, SymCol* name_bt, IdMap* slot_bt) noexcept {
    Bool changed = false;
    for (IrStmtId pc = ir_stmt_list_first(jobs); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs, pc)) {
        Bt got = atom_bt(program, name_bt, slot_bt, ir_stmt_a_atom(program, pc));
        if (ir_stmt_has_flag(program, pc, DemandDynamic)) got = Bt::Dynamic;
        SymId name = ir_stmt_dst(program, pc);
        if (name_known(program, name) && static_cast<Bt>(name_get(program, name_bt, name)) == Bt::Static && got == Bt::Dynamic) {
            name_set(program, name_bt, name, static_cast<U8>(Bt::Dynamic));
            changed = true;
        }
        ir_set_stmt_bt(program, pc, got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic));
        (void)slot_bt;
    }
    return changed;
}

static Bool kernel_bin(Program* program, const IrStmtList* jobs, SymCol* name_bt, const IdMap* slot_bt) noexcept {
    Bool changed = false;
    for (IrStmtId pc = ir_stmt_list_first(jobs); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs, pc)) {
        Bt got = join_bt(atom_bt(program, name_bt, slot_bt, ir_stmt_a_atom(program, pc)), atom_bt(program, name_bt, slot_bt, ir_stmt_b_atom(program, pc)));
        if (ir_stmt_has_flag(program, pc, DemandDynamic)) got = Bt::Dynamic;
        SymId name = ir_stmt_dst(program, pc);
        if (name_known(program, name) && static_cast<Bt>(name_get(program, name_bt, name)) != got) {
            if (static_cast<Bt>(name_get(program, name_bt, name)) == Bt::Static || got == Bt::Dynamic) {
                name_set(program, name_bt, name, static_cast<U8>(got));
                changed = true;
            }
        }
        U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
        if (ir_stmt_bt(program, pc) != static_cast<U8>(BindTime::Dynamic) && ir_stmt_bt(program, pc) != want) {
            ir_set_stmt_bt(program, pc, want);
            changed = true;
        }
    }
    return changed;
}

static Bool kernel_phi(Program* program, const IrStmtList* jobs, SymCol* name_bt, const IdMap* slot_bt) noexcept {
    Bool changed = false;
    for (IrStmtId pc = ir_stmt_list_first(jobs); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs, pc)) {
        Bt got = Bt::Static;
        for (IrArgId arg = ir_stmt_arg_first(program, pc); !ir_arg_none(arg); arg = ir_stmt_arg_next(program, pc, arg)) {
            got = join_bt(got, atom_bt(program, name_bt, slot_bt, ir_arg_atom(program, arg)));
        }
        if (ir_stmt_has_flag(program, pc, DemandDynamic) || ir_stmt_has_flag(program, pc, FlagGeneralize)) got = Bt::Dynamic;
        SymId name = ir_stmt_dst(program, pc);
        if (name_known(program, name) && static_cast<Bt>(name_get(program, name_bt, name)) != Bt::Dynamic && got == Bt::Dynamic) {
            name_set(program, name_bt, name, static_cast<U8>(Bt::Dynamic));
            changed = true;
        } else if (name_known(program, name) && name_get(program, name_bt, name) != static_cast<U8>(got) && static_cast<Bt>(name_get(program, name_bt, name)) != Bt::Dynamic) {
            name_set(program, name_bt, name, static_cast<U8>(got));
            changed = true;
        }
        U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
        if (ir_stmt_bt(program, pc) != want) {
            ir_set_stmt_bt(program, pc, want);
            changed = true;
        }
    }
    return changed;
}

static IrBufId buf_of_atom(const Program* program, IrAtomId atom) noexcept {
    if (!ir_atom_live(program, atom) || ir_atom_op(program, atom) != static_cast<U8>(AtomOp::Buf)) return IrBufId{};
    IrBufId buf = ir_atom_buf(program, atom);
    return ir_buf_live(program, buf) ? buf : IrBufId{};
}

static Bt buf_bt_of(const Program* program, IrBufId buf, const IdMap* live_bt) noexcept {
    if (!ir_buf_live(program, buf)) return Bt::Dynamic;
    if (ir_buf_bt(program, buf) == static_cast<U8>(BindTime::Dynamic)) return Bt::Dynamic;
    if (live_bt != nullptr && buf_map_get(live_bt, buf) == static_cast<U8>(Bt::Dynamic)) return Bt::Dynamic;
    return Bt::Static;
}

static Bool kernel_load(Program* program, const IrStmtList* jobs, SymCol* name_bt, const IdMap* slot_bt, IdMap* live_buf) noexcept {
    Bool changed = false;
    for (IrStmtId pc = ir_stmt_list_first(jobs); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs, pc)) {
        Bt got = join_bt(atom_bt(program, name_bt, slot_bt, ir_stmt_a_atom(program, pc)), atom_bt(program, name_bt, slot_bt, ir_stmt_b_atom(program, pc)));
        IrBufId buf = buf_of_atom(program, ir_stmt_a_atom(program, pc));
        if (!ir_buf_none(buf)) got = join_bt(got, buf_bt_of(program, buf, live_buf));
        // Memory is dynamic unless both address and offset are static and the
        // loaded cell was written by a static store. Conservative: load is dynamic
        // when address or offset is dynamic; otherwise keep the join.
        if (ir_stmt_has_flag(program, pc, DemandDynamic)) got = Bt::Dynamic;
        if (got == Bt::Dynamic && !ir_buf_none(buf) && ir_buf_bt(program, buf) != static_cast<U8>(BindTime::Static) && buf_map_get(live_buf, buf) != static_cast<U8>(Bt::Dynamic)) {
            buf_map_set(live_buf, buf, static_cast<U8>(Bt::Dynamic));
            changed = true;
        }
        SymId name = ir_stmt_dst(program, pc);
        if (name_known(program, name) && static_cast<Bt>(name_get(program, name_bt, name)) != Bt::Dynamic && got == Bt::Dynamic) {
            name_set(program, name_bt, name, static_cast<U8>(Bt::Dynamic));
            changed = true;
        } else if (name_known(program, name) && static_cast<Bt>(name_get(program, name_bt, name)) == Bt::Static && got == Bt::Static) {
        }
        ir_set_stmt_bt(program, pc, got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic));
    }
    return changed;
}

static Bool kernel_store(Program* program, const IrStmtList* jobs, SymCol* name_bt, IdMap* slot_bt) noexcept {
    Bool changed = false;
    for (IrStmtId pc = ir_stmt_list_first(jobs); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs, pc)) {
        IrSlotId slot = ir_stmt_slot(program, pc);
        if (!ir_slot_live(program, slot)) continue;
        Bt got = atom_bt(program, name_bt, slot_bt, ir_stmt_a_atom(program, pc));
        if (ir_atom_live(program, ir_stmt_b_atom(program, pc))) got = join_bt(got, atom_bt(program, name_bt, slot_bt, ir_stmt_b_atom(program, pc)));
        if (ir_slot_bt(program, slot) == static_cast<U8>(BindTime::Dynamic)) got = Bt::Dynamic;
        if (slot_map_get(slot_bt, slot) != static_cast<U8>(got) && static_cast<Bt>(slot_map_get(slot_bt, slot)) != Bt::Dynamic) {
            slot_map_set(slot_bt, slot, static_cast<U8>(got));
            changed = true;
        } else if (static_cast<Bt>(slot_map_get(slot_bt, slot)) != Bt::Dynamic && got == Bt::Dynamic) {
            slot_map_set(slot_bt, slot, static_cast<U8>(Bt::Dynamic));
            changed = true;
        }
        U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
        if (ir_stmt_bt(program, pc) != want) {
            ir_set_stmt_bt(program, pc, want);
            changed = true;
        }
    }
    return changed;
}

static Bool kernel_addr_store(Program* program, const IrStmtList* jobs, SymCol* name_bt, const IdMap* slot_bt, IdMap* live_buf) noexcept {
    Bool changed = false;
    for (IrStmtId pc = ir_stmt_list_first(jobs); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs, pc)) {
        IrBufId buf = buf_of_atom(program, ir_stmt_a_atom(program, pc));
        if (ir_buf_none(buf)) {
            ir_set_stmt_bt(program, pc, static_cast<U8>(BindTime::Dynamic));
            continue;
        }
        Bt got = join_bt(buf_bt_of(program, buf, live_buf), join_bt(atom_bt(program, name_bt, slot_bt, ir_stmt_b_atom(program, pc)), atom_bt(program, name_bt, slot_bt, ir_stmt_c_atom(program, pc))));
        if (ir_stmt_has_flag(program, pc, DemandDynamic)) got = Bt::Dynamic;
        if (got == Bt::Dynamic && ir_buf_bt(program, buf) != static_cast<U8>(BindTime::Static) && buf_map_get(live_buf, buf) != static_cast<U8>(Bt::Dynamic)) {
            buf_map_set(live_buf, buf, static_cast<U8>(Bt::Dynamic));
            changed = true;
        }
        U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
        if (ir_stmt_bt(program, pc) != want) {
            ir_set_stmt_bt(program, pc, want);
            changed = true;
        }
    }
    return changed;
}

static Bool kernel_buf_op(Program* program, const IrStmtList* jobs, SymCol* name_bt, const IdMap* slot_bt, IdMap* live_buf, Bool sized) noexcept {
    Bool changed = false;
    for (IrStmtId pc = ir_stmt_list_first(jobs); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs, pc)) {
        IrBufId buf = ir_stmt_c_buf(program, pc);
        Bt got = buf_bt_of(program, buf, live_buf);
        if (sized) got = join_bt(got, atom_bt(program, name_bt, slot_bt, ir_stmt_a_atom(program, pc)));
        if (ir_stmt_has_flag(program, pc, DemandDynamic)) got = Bt::Dynamic;
        if (got == Bt::Dynamic && ir_buf_live(program, buf) && ir_buf_bt(program, buf) != static_cast<U8>(BindTime::Static) && buf_map_get(live_buf, buf) != static_cast<U8>(Bt::Dynamic)) {
            buf_map_set(live_buf, buf, static_cast<U8>(Bt::Dynamic));
            changed = true;
        }
        U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
        if (ir_stmt_bt(program, pc) != want) {
            ir_set_stmt_bt(program, pc, want);
            changed = true;
        }
    }
    return changed;
}

static Bool kernel_call(Program* program, const IrStmtList* jobs, SymCol* name_bt, const IdMap* slot_bt, const IdMap* routine_bt) noexcept {
    Bool changed = false;
    for (IrStmtId pc = ir_stmt_list_first(jobs); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs, pc)) {
        Bt got = Bt::Static;
        IrRoutineId routine = ir_stmt_c_routine(program, pc);
        if (ir_routine_live(program, routine)) got = static_cast<Bt>(routine_map_get(routine_bt, routine));
        for (IrArgId arg = ir_stmt_arg_first(program, pc); !ir_arg_none(arg); arg = ir_stmt_arg_next(program, pc, arg)) {
            got = join_bt(got, atom_bt(program, name_bt, slot_bt, ir_arg_atom(program, arg)));
        }
        if (ir_stmt_has_flag(program, pc, DemandDynamic)) got = Bt::Dynamic;
        SymId name = ir_stmt_dst(program, pc);
        if (name_known(program, name) && static_cast<Bt>(name_get(program, name_bt, name)) != Bt::Dynamic && got == Bt::Dynamic) {
            name_set(program, name_bt, name, static_cast<U8>(Bt::Dynamic));
            changed = true;
        } else if (name_known(program, name) && static_cast<Bt>(name_get(program, name_bt, name)) != Bt::Dynamic && name_get(program, name_bt, name) != static_cast<U8>(got)) {
            name_set(program, name_bt, name, static_cast<U8>(got));
            changed = true;
        }
        U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
        if (ir_stmt_bt(program, pc) != want) {
            ir_set_stmt_bt(program, pc, want);
            changed = true;
        }
    }
    return changed;
}

static Bool kernel_ctrl(Program* program, const IrStmtList* jobs, SymCol* name_bt, const IdMap* slot_bt, IdBitSet* dyn_ctrl) noexcept {
    Bool changed = false;
    for (IrStmtId pc = ir_stmt_list_first(jobs); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs, pc)) {
        if (atom_bt(program, name_bt, slot_bt, ir_stmt_a_atom(program, pc)) == Bt::Dynamic && !ir_stmt_bits_marked(dyn_ctrl, pc)) {
            ir_stmt_bits_mark(dyn_ctrl, pc);
            changed = true;
        }
        ir_set_stmt_bt(program, pc, ir_stmt_bits_marked(dyn_ctrl, pc) ? static_cast<U8>(BindTime::Dynamic) : static_cast<U8>(BindTime::Static));
    }
    return changed;
}

static Status check_static_demands(Program* program, const SymCol* name_bt, const IdMap* slot_bt, const IdBitSet* reachable, ParseError* error) noexcept {
    for (IrParamId param = ir_param_first(program); !ir_param_none(param); param = ir_next_param(program, param)) {
        if (ir_param_bt(program, param) != static_cast<U8>(BindTime::Static)) continue;
        SymId name = ir_param_name(program, param);
        if (name_known(program, name) && name_get(program, name_bt, name) != static_cast<U8>(Bt::Static)) {
            bta_error(error, "static annotation expects a constant");
            return Status::Parse;
        }
    }
    for (IrSlotId slot = ir_slot_first(program); !ir_slot_none(slot); slot = ir_next_slot(program, slot)) {
        if (ir_slot_bt(program, slot) != static_cast<U8>(BindTime::Static)) continue;
        if (slot_map_get(slot_bt, slot) != static_cast<U8>(Bt::Static)) {
            bta_error(error, "static annotation expects a constant");
            return Status::Parse;
        }
    }
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) {
        if (!ir_stmt_has_flag(program, stmt, DemandStatic)) continue;
        if (ir_stmt_bt(program, stmt) != static_cast<U8>(BindTime::Static)) {
            bta_error(error, "static annotation expects a constant");
            return Status::Parse;
        }
    }
    for (IrBufId buf = ir_buf_first(program); !ir_buf_none(buf); buf = ir_next_buf(program, buf)) {
        if (ir_buf_bt(program, buf) != static_cast<U8>(BindTime::Static)) continue;
        for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) {
            U8 op = ir_stmt_op(program, stmt);
            Bool uses = false;
            if ((op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufFree) || op == static_cast<U8>(StmtOp::BufRealloc)) && ir_stmt_c_buf(program, stmt) == buf) uses = true;
            if ((op == static_cast<U8>(StmtOp::Load) || op == static_cast<U8>(StmtOp::AddrStore)) && buf_of_atom(program, ir_stmt_a_atom(program, stmt)) == buf) uses = true;
            if (reachable != nullptr && !ir_stmt_bits_marked(reachable, stmt)) continue;
            if (uses && ir_stmt_bt(program, stmt) == static_cast<U8>(BindTime::Dynamic)) {
                bta_error(error, "static annotation expects a constant");
                return Status::Parse;
            }
        }
    }
    (void)name_bt;
    return Status::Ok;
}

static Status lift_dynamic_joins(Program* program, IrStmtId entry, SymCol* name_bt, IdMap* stmt_div) noexcept {
    IdBitSet* dyn = id_bitset_alloc(program_arena(program));
    IrStmtList* stack = ir_stmt_list_alloc(program_arena(program));
    IrStmtList* phi_jobs = ir_stmt_list_alloc(program_arena(program));
    if (stmt_bits_col(program, dyn) != Status::Ok || ir_stmt_list_init(stack, program) != Status::Ok || ir_stmt_list_init(phi_jobs, program) != Status::Ok) return Status::Full;
    if (!ir_stmt_none(entry) && ir_stmt_list_push(stack, entry) != Status::Ok) return Status::Full;
    IdBitSet* seen = id_bitset_alloc(program_arena(program));
    if (stmt_bits_col(program, seen) != Status::Ok) return Status::Full;
    while (!ir_stmt_list_empty(stack)) {
        IrStmtId pc = ir_stmt_list_pop(stack);
        if (ir_stmt_none(pc) || !ir_stmt_live(program, pc) || ir_stmt_bits_marked(seen, pc)) continue;
        ir_stmt_bits_mark(seen, pc);
        U8 op = ir_stmt_op(program, pc);
        if (op == static_cast<U8>(StmtOp::Phi) && ir_stmt_list_push(phi_jobs, pc) != Status::Ok) return Status::Full;
        Bool here = ir_stmt_bits_marked(dyn, pc) || ((op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) && stmt_div_get(program, stmt_div, pc) == static_cast<U8>(BindTime::Dynamic));
        if (here) ir_stmt_bits_mark(dyn, pc);
        if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
            if (here) {
                if (ir_stmt_live(program, ir_stmt_b_stmt(program, pc))) ir_stmt_bits_mark(dyn, ir_stmt_b_stmt(program, pc));
                if (ir_stmt_live(program, ir_stmt_c_stmt(program, pc))) ir_stmt_bits_mark(dyn, ir_stmt_c_stmt(program, pc));
            }
            if (ir_stmt_list_push(stack, ir_stmt_b_stmt(program, pc)) != Status::Ok) return Status::Full;
            if (ir_stmt_list_push(stack, ir_stmt_c_stmt(program, pc)) != Status::Ok) return Status::Full;
        } else if (op == static_cast<U8>(StmtOp::Jmp)) {
            if (here && ir_stmt_live(program, ir_stmt_b_stmt(program, pc))) ir_stmt_bits_mark(dyn, ir_stmt_b_stmt(program, pc));
            if (ir_stmt_list_push(stack, ir_stmt_b_stmt(program, pc)) != Status::Ok) return Status::Full;
        } else if (!ir_stmt_none(ir_stmt_next(program, pc))) {
            if (here) ir_stmt_bits_mark(dyn, ir_stmt_next(program, pc));
            if (ir_stmt_list_push(stack, ir_stmt_next(program, pc)) != Status::Ok) return Status::Full;
        }
    }
    for (U32 pass = 0; pass < bta_stmt_walk(program) + 2u; ++pass) {
        Bool changed = false;
        bits_clear(seen);
        ir_stmt_list_clear(stack);
        if (!ir_stmt_none(entry) && ir_stmt_list_push(stack, entry) != Status::Ok) return Status::Full;
        while (!ir_stmt_list_empty(stack)) {
            IrStmtId pc = ir_stmt_list_pop(stack);
            if (ir_stmt_none(pc) || !ir_stmt_live(program, pc) || ir_stmt_bits_marked(seen, pc)) continue;
            ir_stmt_bits_mark(seen, pc);
            U8 op = ir_stmt_op(program, pc);
            Bool here = ir_stmt_bits_marked(dyn, pc);
            if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
                if (here || stmt_div_get(program, stmt_div, pc) == static_cast<U8>(BindTime::Dynamic)) {
                    if (ir_stmt_live(program, ir_stmt_b_stmt(program, pc)) && !ir_stmt_bits_marked(dyn, ir_stmt_b_stmt(program, pc))) {
                        ir_stmt_bits_mark(dyn, ir_stmt_b_stmt(program, pc));
                        changed = true;
                    }
                    if (ir_stmt_live(program, ir_stmt_c_stmt(program, pc)) && !ir_stmt_bits_marked(dyn, ir_stmt_c_stmt(program, pc))) {
                        ir_stmt_bits_mark(dyn, ir_stmt_c_stmt(program, pc));
                        changed = true;
                    }
                }
                if (ir_stmt_list_push(stack, ir_stmt_b_stmt(program, pc)) != Status::Ok) return Status::Full;
                if (ir_stmt_list_push(stack, ir_stmt_c_stmt(program, pc)) != Status::Ok) return Status::Full;
            } else if (op == static_cast<U8>(StmtOp::Jmp)) {
                if (here && ir_stmt_live(program, ir_stmt_b_stmt(program, pc)) && !ir_stmt_bits_marked(dyn, ir_stmt_b_stmt(program, pc))) {
                    ir_stmt_bits_mark(dyn, ir_stmt_b_stmt(program, pc));
                    changed = true;
                }
                if (ir_stmt_list_push(stack, ir_stmt_b_stmt(program, pc)) != Status::Ok) return Status::Full;
            } else if (!ir_stmt_none(ir_stmt_next(program, pc))) {
                if (here && !ir_stmt_bits_marked(dyn, ir_stmt_next(program, pc))) {
                    ir_stmt_bits_mark(dyn, ir_stmt_next(program, pc));
                    changed = true;
                }
                if (ir_stmt_list_push(stack, ir_stmt_next(program, pc)) != Status::Ok) return Status::Full;
            }
        }
        if (!changed) break;
    }
    for (IrStmtId pc = ir_stmt_list_first(phi_jobs); !ir_stmt_none(pc); pc = ir_stmt_list_next(phi_jobs, pc)) {
        if (!ir_stmt_bits_marked(dyn, pc)) continue;
        stmt_div_set(program, stmt_div, pc, static_cast<U8>(BindTime::Dynamic));
        SymId name = ir_stmt_dst(program, pc);
        if (name_known(program, name)) name_set(program, name_bt, name, static_cast<U8>(Bt::Dynamic));
    }
    return Status::Ok;
}

static Status analyze_unit(Program* program, IrStmtId entry, IrRoutineId routine, IrSpriteId sprite, const IdMap* param_eff, SymCol* name_bt, IdMap* slot_bt, IdMap* routine_bt, IdMap* live_buf, ParseError* error) noexcept {
    name_fill(program, name_bt, static_cast<U8>(Bt::Static));
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) {
        if (ir_stmt_op(program, stmt) != static_cast<U8>(StmtOp::Phi) || !ir_stmt_has_flag(program, stmt, FlagGeneralize)) continue;
        SymId name = ir_stmt_dst(program, stmt);
        if (name_known(program, name)) name_set(program, name_bt, name, static_cast<U8>(Bt::Dynamic));
    }
    if (ir_routine_live(program, routine)) {
        for (IrParamId at = ir_routine_param_first(program, routine); !ir_param_none(at); at = ir_routine_param_next(program, routine, at)) {
            SymId name = ir_param_name(program, at);
            if (!name_known(program, name)) continue;
            if (param_map_get(param_eff, at) == static_cast<U8>(BindTime::Static)) name_set(program, name_bt, name, static_cast<U8>(Bt::Static));
            else name_set(program, name_bt, name, static_cast<U8>(Bt::Dynamic));
        }
    } else if (ir_sprite_live(program, sprite)) {
        for (IrParamId at = ir_sprite_param_first(program, sprite); !ir_param_none(at); at = ir_sprite_param_next(program, sprite, at)) {
            SymId name = ir_param_name(program, at);
            if (!name_known(program, name)) continue;
            if (param_map_get(param_eff, at) == static_cast<U8>(BindTime::Static)) name_set(program, name_bt, name, static_cast<U8>(Bt::Static));
            else name_set(program, name_bt, name, static_cast<U8>(Bt::Dynamic));
        }
    }
    BtaJobs jobs{};
    Status ready = bta_jobs_init(program, &jobs);
    if (ready != Status::Ok) return ready;
    Status collected = collect_unit(program, entry, &jobs);
    if (collected != Status::Ok) return collected;
    IdBitSet* unit_reach = id_bitset_alloc(program_arena(program));
    if (stmt_bits_col(program, unit_reach) != Status::Ok) return Status::Full;
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
        for (IrStmtId pc = ir_stmt_list_first(jobs.ids[k]); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs.ids[k], pc)) ir_stmt_bits_mark(unit_reach, pc);
    }
    IdBitSet* dyn_ctrl = id_bitset_alloc(program_arena(program));
    if (stmt_bits_col(program, dyn_ctrl) != Status::Ok) return Status::Full;
    IdMap* demand = id_map_alloc(program_arena(program));
    if (stmt_map_col(program, demand) != Status::Ok) return Status::Full;
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) {
        stmt_map_set(demand, stmt, ir_stmt_has_flag(program, stmt, DemandDynamic) ? static_cast<U8>(BindTime::Dynamic) : (ir_stmt_has_flag(program, stmt, DemandStatic) ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Infer)));
    }

    for (U32 iter = 0; iter < bta_stmt_walk(program) + bta_name_count(program) + 4u; ++iter) {
        Bool changed = false;
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::Let)])) changed = kernel_const_let(program, jobs.ids[static_cast<U32>(StmtOp::Let)], name_bt, slot_bt) || changed;
        for (U32 op = 0; op < static_cast<U32>(StmtOp::Count); ++op) {
            if (!stmt_is_bin(static_cast<U8>(op)) && !stmt_is_unary(static_cast<U8>(op)) && !stmt_is_cast(static_cast<U8>(op)) && !stmt_is_sizeof(static_cast<U8>(op)) && !stmt_is_comma(static_cast<U8>(op)) && op != static_cast<U32>(StmtOp::Select)) continue;
            if (ir_stmt_list_empty(jobs.ids[op])) continue;
            for (IrStmtId pc = ir_stmt_list_first(jobs.ids[op]); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs.ids[op], pc)) {
                Bt got = ir_atom_none(ir_stmt_a_atom(program, pc)) ? Bt::Static : atom_bt(program, name_bt, slot_bt, ir_stmt_a_atom(program, pc));
                if (stmt_is_bin(static_cast<U8>(op)) || stmt_is_comma(static_cast<U8>(op)) || op == static_cast<U32>(StmtOp::Select)) got = join_bt(got, atom_bt(program, name_bt, slot_bt, ir_stmt_b_atom(program, pc)));
                if (op == static_cast<U32>(StmtOp::Select)) got = join_bt(got, atom_bt(program, name_bt, slot_bt, ir_stmt_c_atom(program, pc)));
                if (stmt_is_sizeof(static_cast<U8>(op))) got = Bt::Static;
                if (ir_stmt_has_flag(program, pc, DemandDynamic)) got = Bt::Dynamic;
                SymId name = ir_stmt_dst(program, pc);
                if (name_known(program, name) && name_get(program, name_bt, name) != static_cast<U8>(got)) {
                    name_set(program, name_bt, name, static_cast<U8>(got));
                    changed = true;
                }
                U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
                if (ir_stmt_bt(program, pc) != want) {
                    ir_set_stmt_bt(program, pc, want);
                    changed = true;
                }
            }
        }
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::Phi)])) changed = kernel_phi(program, jobs.ids[static_cast<U32>(StmtOp::Phi)], name_bt, slot_bt) || changed;
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::Load)])) changed = kernel_load(program, jobs.ids[static_cast<U32>(StmtOp::Load)], name_bt, slot_bt, live_buf) || changed;
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::Store)])) changed = kernel_store(program, jobs.ids[static_cast<U32>(StmtOp::Store)], name_bt, slot_bt) || changed;
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::AddrStore)])) changed = kernel_addr_store(program, jobs.ids[static_cast<U32>(StmtOp::AddrStore)], name_bt, slot_bt, live_buf) || changed;
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::BufAlloc)])) changed = kernel_buf_op(program, jobs.ids[static_cast<U32>(StmtOp::BufAlloc)], name_bt, slot_bt, live_buf, true) || changed;
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::BufRealloc)])) changed = kernel_buf_op(program, jobs.ids[static_cast<U32>(StmtOp::BufRealloc)], name_bt, slot_bt, live_buf, true) || changed;
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::BufFree)])) changed = kernel_buf_op(program, jobs.ids[static_cast<U32>(StmtOp::BufFree)], name_bt, slot_bt, live_buf, false) || changed;
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::Call)])) changed = kernel_call(program, jobs.ids[static_cast<U32>(StmtOp::Call)], name_bt, slot_bt, routine_bt) || changed;
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::If)])) changed = kernel_ctrl(program, jobs.ids[static_cast<U32>(StmtOp::If)], name_bt, slot_bt, dyn_ctrl) || changed;
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::Br)])) changed = kernel_ctrl(program, jobs.ids[static_cast<U32>(StmtOp::Br)], name_bt, slot_bt, dyn_ctrl) || changed;
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::Alloc)])) {
            for (IrStmtId pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Alloc)]); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Alloc)], pc)) {
                SymId name = ir_stmt_dst(program, pc);
                if (name_known(program, name) && name_get(program, name_bt, name) != static_cast<U8>(Bt::Static)) {
                    name_set(program, name_bt, name, static_cast<U8>(Bt::Static));
                    changed = true;
                }
                ir_set_stmt_bt(program, pc, static_cast<U8>(BindTime::Static));
            }
        }
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::Label)])) {
            for (IrStmtId pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Label)]); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Label)], pc)) ir_set_stmt_bt(program, pc, static_cast<U8>(BindTime::Static));
        }
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::Jmp)])) {
            for (IrStmtId pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Jmp)]); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Jmp)], pc)) ir_set_stmt_bt(program, pc, static_cast<U8>(BindTime::Static));
        }
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::Frame)])) {
            for (IrStmtId pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Frame)]); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Frame)], pc)) ir_set_stmt_bt(program, pc, static_cast<U8>(BindTime::Static));
        }
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::Halt)])) {
            for (IrStmtId pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Halt)]); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Halt)], pc)) {
                ir_set_stmt_bt(program, pc, atom_bt(program, name_bt, slot_bt, ir_stmt_a_atom(program, pc)) == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic));
            }
        }
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::Return)])) {
            for (IrStmtId pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Return)]); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Return)], pc)) {
                ir_set_stmt_bt(program, pc, atom_bt(program, name_bt, slot_bt, ir_stmt_a_atom(program, pc)) == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic));
            }
        }
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::Tail)])) {
            for (IrStmtId pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Tail)]); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Tail)], pc)) {
                Bt got = Bt::Static;
                for (IrArgId arg = ir_stmt_arg_first(program, pc); !ir_arg_none(arg); arg = ir_stmt_arg_next(program, pc, arg)) got = join_bt(got, atom_bt(program, name_bt, slot_bt, ir_arg_atom(program, arg)));
                ir_set_stmt_bt(program, pc, got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic));
            }
        }
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::TailFrame)])) {
            for (IrStmtId pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::TailFrame)]); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::TailFrame)], pc)) {
                Bt got = atom_bt(program, name_bt, slot_bt, ir_stmt_a_atom(program, pc));
                for (IrArgId arg = ir_stmt_arg_first(program, pc); !ir_arg_none(arg); arg = ir_stmt_arg_next(program, pc, arg)) got = join_bt(got, atom_bt(program, name_bt, slot_bt, ir_arg_atom(program, arg)));
                ir_set_stmt_bt(program, pc, got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic));
            }
        }
        if (!changed) break;
    }

    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) {
        if (stmt_map_get(demand, stmt) != static_cast<U8>(BindTime::Static)) continue;
        SymId name = ir_stmt_dst(program, stmt);
        if (name_known(program, name) && name_get(program, name_bt, name) != static_cast<U8>(Bt::Static)) {
            bta_error(error, "static annotation expects a constant");
            return Status::Parse;
        }
    }
    if (ir_routine_live(program, routine)) {
        Bt result = Bt::Static;
        for (IrStmtId pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Return)]); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Return)], pc)) {
            result = join_bt(result, atom_bt(program, name_bt, slot_bt, ir_stmt_a_atom(program, pc)));
        }
        if (routine_map_get(routine_bt, routine) != static_cast<U8>(result)) routine_map_set(routine_bt, routine, static_cast<U8>(result));
    }
    Status lifted = lift_dynamic_joins(program, entry, name_bt, nullptr);
    if (lifted != Status::Ok) return lifted;
    return check_static_demands(program, name_bt, slot_bt, unit_reach, error);
}

static Status join_call_jobs(Program* program, const IrStmtList* jobs, SymCol* name_bt, const IdMap* slot_bt, IdMap* param_eff, ParseError* error) noexcept {
    for (IrStmtId pc = ir_stmt_list_first(jobs); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs, pc)) {
        IrRoutineId callee = ir_stmt_c_routine(program, pc);
        if (!ir_routine_live(program, callee)) continue;
        IrArgId arg = ir_stmt_arg_first(program, pc);
        IrParamId at = ir_routine_param_first(program, callee);
        while (!ir_arg_none(arg) && !ir_param_none(at)) {
            Bt got = atom_bt(program, name_bt, slot_bt, ir_arg_atom(program, arg));
            if (ir_param_bt(program, at) != static_cast<U8>(BindTime::Dynamic)) {
                if (got == Bt::Dynamic && ir_param_bt(program, at) == static_cast<U8>(BindTime::Static)) {
                    bta_error(error, "static annotation expects a constant");
                    return Status::Parse;
                }
                if (got == Bt::Dynamic) param_map_set(param_eff, at, static_cast<U8>(BindTime::Dynamic));
            }
            arg = ir_stmt_arg_next(program, pc, arg);
            at = ir_routine_param_next(program, callee, at);
        }
    }
    return Status::Ok;
}

static Status join_tail_jobs(Program* program, const IrStmtList* jobs, SymCol* name_bt, const IdMap* slot_bt, IdMap* param_eff, ParseError* error) noexcept {
    for (IrStmtId pc = ir_stmt_list_first(jobs); !ir_stmt_none(pc); pc = ir_stmt_list_next(jobs, pc)) {
        IrSpriteId callee = ir_stmt_c_sprite(program, pc);
        if (!ir_sprite_live(program, callee)) continue;
        IrArgId arg = ir_stmt_arg_first(program, pc);
        IrParamId at = ir_sprite_param_first(program, callee);
        while (!ir_arg_none(arg) && !ir_param_none(at)) {
            Bt got = atom_bt(program, name_bt, slot_bt, ir_arg_atom(program, arg));
            if (ir_param_bt(program, at) != static_cast<U8>(BindTime::Dynamic)) {
                if (got == Bt::Dynamic && ir_param_bt(program, at) == static_cast<U8>(BindTime::Static)) {
                    bta_error(error, "static annotation expects a constant");
                    return Status::Parse;
                }
                if (got == Bt::Dynamic) param_map_set(param_eff, at, static_cast<U8>(BindTime::Dynamic));
            }
            arg = ir_stmt_arg_next(program, pc, arg);
            at = ir_sprite_param_next(program, callee, at);
        }
    }
    return Status::Ok;
}

static Status join_unit_calls(Program* program, IrStmtId entry, SymCol* name_bt, const IdMap* slot_bt, IdMap* param_eff, ParseError* error) noexcept {
    BtaJobs jobs{};
    Status ready = bta_jobs_init(program, &jobs);
    if (ready != Status::Ok) return ready;
    Status collected = collect_unit(program, entry, &jobs);
    if (collected != Status::Ok) return collected;
    Status calls = join_call_jobs(program, jobs.ids[static_cast<U32>(StmtOp::Call)], name_bt, slot_bt, param_eff, error);
    if (calls != Status::Ok) return calls;
    return join_tail_jobs(program, jobs.ids[static_cast<U32>(StmtOp::Tail)], name_bt, slot_bt, param_eff, error);
}

static Status enqueue_sprite(IdMap* seen, const Program* program, IrSpriteId id) noexcept {
    if (!ir_sprite_live(program, id) || sprite_map_get(seen, id)) return Status::Ok;
    sprite_map_set(seen, id, 1);
    return Status::Ok;
}

static IrRoutineId pending_routine(const Program* program, const IdMap* seen) noexcept {
    for (IrRoutineId routine = ir_routine_first(program); !ir_routine_none(routine); routine = ir_next_routine(program, routine)) {
        if (routine_map_get(seen, routine) == 1) return routine;
    }
    return IrRoutineId{};
}

static IrSpriteId pending_sprite(const Program* program, const IdMap* seen) noexcept {
    for (IrSpriteId sprite = ir_sprite_first(program); !ir_sprite_none(sprite); sprite = ir_next_sprite(program, sprite)) {
        if (sprite_map_get(seen, sprite) == 1) return sprite;
    }
    return IrSpriteId{};
}

static Bool atom_is_static_bound(const Program* program, const SymCol* name_bt, IrAtomId atom) noexcept {
    if (!ir_atom_live(program, atom)) return false;
    U8 op = ir_atom_op(program, atom);
    if (op == static_cast<U8>(AtomOp::Int) || op == static_cast<U8>(AtomOp::Bool)) return true;
    if (op != static_cast<U8>(AtomOp::Local) || name_bt == nullptr) return false;
    SymId name = ir_atom_name(program, atom);
    if (!name_known(program, name) || name_get(program, name_bt, name) != static_cast<U8>(Bt::Static)) return false;
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) {
        if (ir_stmt_dst(program, stmt) != name) continue;
        U8 sop = ir_stmt_op(program, stmt);
        if (sop == static_cast<U8>(StmtOp::Phi) || sop == static_cast<U8>(StmtOp::Add) || sop == static_cast<U8>(StmtOp::Sub) || sop == static_cast<U8>(StmtOp::Mul) || sop == static_cast<U8>(StmtOp::Shl)) return false;
    }
    return true;
}

static Bool atom_is_name(const Program* program, IrAtomId atom, SymId name) noexcept {
    return ir_atom_live(program, atom) && ir_atom_op(program, atom) == static_cast<U8>(AtomOp::Local) && ir_atom_name(program, atom) == name;
}

static Bool cfg_reaches(const Program* program, IrStmtId start, IrStmtId header, IrSpriteId sprite, Bool* loops, Bool* exits) noexcept {
    IdBitSet* seen = id_bitset_alloc(program_arena(program));
    IrStmtList* stack = ir_stmt_list_alloc(program_arena(program));
    if (stmt_bits_col(program, seen) != Status::Ok || ir_stmt_list_init(stack, program) != Status::Ok) return false;
    if (ir_stmt_live(program, start) && ir_stmt_list_push(stack, start) != Status::Ok) return false;
    *loops = false;
    *exits = false;
    while (!ir_stmt_list_empty(stack)) {
        IrStmtId pc = ir_stmt_list_pop(stack);
        if (!ir_stmt_live(program, pc) || ir_stmt_bits_marked(seen, pc)) continue;
        ir_stmt_bits_mark(seen, pc);
        if (pc == header) {
            *loops = true;
            continue;
        }
        U8 op = ir_stmt_op(program, pc);
        if (op == static_cast<U8>(StmtOp::Halt) || op == static_cast<U8>(StmtOp::Return)) {
            *exits = true;
            continue;
        }
        if (op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame)) {
            if (op == static_cast<U8>(StmtOp::Tail) && ir_stmt_c_sprite(program, pc) == sprite) *loops = true;
            else *exits = true;
            continue;
        }
        if (op == static_cast<U8>(StmtOp::Jmp) && ir_stmt_live(program, ir_stmt_b_stmt(program, pc))) {
            if (ir_stmt_list_push(stack, ir_stmt_b_stmt(program, pc)) != Status::Ok) return false;
        } else if (op == static_cast<U8>(StmtOp::Br) || op == static_cast<U8>(StmtOp::If)) {
            if (ir_stmt_live(program, ir_stmt_b_stmt(program, pc)) && ir_stmt_list_push(stack, ir_stmt_b_stmt(program, pc)) != Status::Ok) return false;
            if (ir_stmt_live(program, ir_stmt_c_stmt(program, pc)) && ir_stmt_list_push(stack, ir_stmt_c_stmt(program, pc)) != Status::Ok) return false;
        } else if (!ir_stmt_none(ir_stmt_next(program, pc))) {
            if (ir_stmt_list_push(stack, ir_stmt_next(program, pc)) != Status::Ok) return false;
        }
    }
    return true;
}

static Bool branch_controls_loop_exit(const Program* program, IrStmtId branch, IrStmtId header, IrSpriteId sprite) noexcept {
    Bool then_loops = false;
    Bool then_exits = false;
    Bool else_loops = false;
    Bool else_exits = false;
    if (!cfg_reaches(program, ir_stmt_b_stmt(program, branch), header, sprite, &then_loops, &then_exits)) return false;
    if (!cfg_reaches(program, ir_stmt_c_stmt(program, branch), header, sprite, &else_loops, &else_exits)) return false;
    Bool then_pure = then_exits && !then_loops;
    Bool else_pure = else_exits && !else_loops;
    return (then_pure && else_loops) || (else_pure && then_loops);
}

static IrStmtId phi_loop_header(const Program* program, IrStmtId phi_pc) noexcept {
    for (IrStmtId pc = ir_stmt_first(program); !ir_stmt_none(pc); pc = ir_next_stmt(program, pc)) {
        if (ir_stmt_op(program, pc) != static_cast<U8>(StmtOp::Label)) continue;
        IrStmtId at = ir_stmt_next(program, pc);
        while (ir_stmt_live(program, at) && ir_stmt_op(program, at) == static_cast<U8>(StmtOp::Phi)) {
            if (at == phi_pc) return pc;
            at = ir_stmt_next(program, at);
        }
    }
    return phi_pc;
}

static IrSpriteId sprite_of_header(const Program* program, IrStmtId header) noexcept {
    for (IrSpriteId sprite = ir_sprite_first(program); !ir_sprite_none(sprite); sprite = ir_next_sprite(program, sprite)) {
        Bool loops = false;
        Bool exits = false;
        if (cfg_reaches(program, ir_sprite_entry(program, sprite), header, sprite, &loops, &exits) && (loops || ir_sprite_entry(program, sprite) == header)) return sprite;
    }
    return IrSpriteId{};
}

static Bool name_controls_exit(const Program* program, SymId name, IrStmtId header, IrSpriteId sprite) noexcept {
    SymCol* seen = nullptr;
    seen = bta_name_col(const_cast<Program*>(program));
    if (seen == nullptr) return false;
    if (seen == nullptr || !name_known(program, name)) return false;
    name_fill(program, seen, 0);
    name_set(program, seen, name, 1);
    Bool progress = true;
    while (progress) {
        progress = false;
        for (SymId cur = sym_first(bta_syms(program)); !sym_none(cur); cur = sym_next(bta_syms(program), cur)) {
            if (name_get(program, seen, cur) != 1) continue;
            name_set(program, seen, cur, 2);
            for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) {
                U8 op = ir_stmt_op(program, stmt);
                if ((op == static_cast<U8>(StmtOp::Br) || op == static_cast<U8>(StmtOp::If)) && atom_is_name(program, ir_stmt_a_atom(program, stmt), cur) && branch_controls_loop_exit(program, stmt, header, sprite)) return true;
                if (op != static_cast<U8>(StmtOp::Let) || !atom_is_name(program, ir_stmt_a_atom(program, stmt), cur)) continue;
                SymId dst = ir_stmt_dst(program, stmt);
                if (name_known(program, dst) && name_get(program, seen, dst) == 0) {
                    name_set(program, seen, dst, 1);
                    progress = true;
                }
            }
        }
    }
    return false;
}

static Bool phi_controls_exit(const Program* program, IrStmtId phi_pc, const SymCol* name_bt) noexcept {
    SymId dst = ir_stmt_dst(program, phi_pc);
    IrStmtId header = phi_loop_header(program, phi_pc);
    IrSpriteId sprite = sprite_of_header(program, header);
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) {
        U8 cop = ir_stmt_op(program, stmt);
        if (cop != static_cast<U8>(StmtOp::Eq) && cop != static_cast<U8>(StmtOp::Ne) && cop != static_cast<U8>(StmtOp::Lt) && cop != static_cast<U8>(StmtOp::Gt) && cop != static_cast<U8>(StmtOp::Le) && cop != static_cast<U8>(StmtOp::Ge)) continue;
        Bool left_phi = atom_is_name(program, ir_stmt_a_atom(program, stmt), dst);
        Bool right_phi = atom_is_name(program, ir_stmt_b_atom(program, stmt), dst);
        if (!((left_phi && atom_is_static_bound(program, name_bt, ir_stmt_b_atom(program, stmt))) || (right_phi && atom_is_static_bound(program, name_bt, ir_stmt_a_atom(program, stmt))))) continue;
        if (name_controls_exit(program, ir_stmt_dst(program, stmt), header, sprite)) return true;
    }
    return false;
}

static Bool phi_same_preds(const Program* program, IrStmtId a, IrStmtId b) noexcept {
    if (ir_arg_none(ir_stmt_arg_first(program, a)) || ir_stmt_arg_count(program, a) != ir_stmt_arg_count(program, b)) return false;
    for (IrArgId left = ir_stmt_arg_first(program, a); !ir_arg_none(left); left = ir_stmt_arg_next(program, a, left)) {
        IrStmtId pred = ir_arg_pred(program, left);
        Bool found = false;
        for (IrArgId right = ir_stmt_arg_first(program, b); !ir_arg_none(right); right = ir_stmt_arg_next(program, b, right)) {
            if (ir_arg_pred(program, right) == pred) found = true;
        }
        if (!found) return false;
    }
    return true;
}

static Status mark_finite_and_dead(Program* program, const IdBitSet* reachable, SymCol* name_bt, IdMap* stmt_div) noexcept {
    SymCol* live_name = nullptr;
    live_name = bta_name_col(program);
    if (live_name == nullptr) return Status::Full;
    IrStmtList* phi_jobs = ir_stmt_list_alloc(program_arena(program));
    IrStmtList* grow_jobs = ir_stmt_list_alloc(program_arena(program));
    IrStmtList* cmp_jobs = ir_stmt_list_alloc(program_arena(program));
    IdBitSet* phi_grows = id_bitset_alloc(program_arena(program));
    IdBitSet* phi_bounded = id_bitset_alloc(program_arena(program));
    if (live_name == nullptr || ir_stmt_list_init(phi_jobs, program) != Status::Ok || ir_stmt_list_init(grow_jobs, program) != Status::Ok || ir_stmt_list_init(cmp_jobs, program) != Status::Ok || stmt_bits_col(program, phi_grows) != Status::Ok || stmt_bits_col(program, phi_bounded) != Status::Ok) return Status::Full;
    name_fill(program, live_name, 0);
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) {
        if (!ir_stmt_bits_marked(reachable, stmt)) continue;
        U8 op = ir_stmt_op(program, stmt);
        if (op == static_cast<U8>(StmtOp::Phi) && ir_stmt_list_push(phi_jobs, stmt) != Status::Ok) return Status::Full;
        if ((op == static_cast<U8>(StmtOp::Add) || op == static_cast<U8>(StmtOp::Sub)) && ir_stmt_list_push(grow_jobs, stmt) != Status::Ok) return Status::Full;
        if ((op == static_cast<U8>(StmtOp::Eq) || op == static_cast<U8>(StmtOp::Ne) || op == static_cast<U8>(StmtOp::Lt) || op == static_cast<U8>(StmtOp::Gt) || op == static_cast<U8>(StmtOp::Le) || op == static_cast<U8>(StmtOp::Ge)) && ir_stmt_list_push(cmp_jobs, stmt) != Status::Ok) return Status::Full;
        if (!sym_none(ir_stmt_dst(program, stmt)) && op != static_cast<U8>(StmtOp::Store) && op != static_cast<U8>(StmtOp::Label)) name_set(program, live_name, ir_stmt_dst(program, stmt), 1);
        if (ir_atom_live(program, ir_stmt_a_atom(program, stmt)) && ir_atom_op(program, ir_stmt_a_atom(program, stmt)) == static_cast<U8>(AtomOp::Local)) {
            SymId name = ir_atom_name(program, ir_stmt_a_atom(program, stmt));
            if (name_known(program, name)) name_set(program, live_name, name, 1);
        }
        if (ir_atom_live(program, ir_stmt_b_atom(program, stmt)) && ir_atom_op(program, ir_stmt_b_atom(program, stmt)) == static_cast<U8>(AtomOp::Local)) {
            SymId name = ir_atom_name(program, ir_stmt_b_atom(program, stmt));
            if (name_known(program, name)) name_set(program, live_name, name, 1);
        }
        for (IrArgId arg = ir_stmt_arg_first(program, stmt); !ir_arg_none(arg); arg = ir_stmt_arg_next(program, stmt, arg)) {
            IrAtomId atom = ir_arg_atom(program, arg);
            if (ir_atom_live(program, atom) && ir_atom_op(program, atom) == static_cast<U8>(AtomOp::Local)) {
                SymId name = ir_atom_name(program, atom);
                if (name_known(program, name)) name_set(program, live_name, name, 1);
            }
        }
    }
    for (IrParamId param = ir_param_first(program); !ir_param_none(param); param = ir_next_param(program, param)) {
        SymId name = ir_param_name(program, param);
        if (name_known(program, name)) name_set(program, live_name, name, 1);
    }
    for (SymId name = sym_first(bta_syms(program)); !sym_none(name); name = sym_next(bta_syms(program), name)) {
        if (name_get(program, live_name, name) == 0) name_set(program, name_bt, name, static_cast<U8>(Bt::Dynamic));
    }
    for (IrStmtId pc = ir_stmt_list_first(phi_jobs); !ir_stmt_none(pc); pc = ir_stmt_list_next(phi_jobs, pc)) {
        SymId dst = ir_stmt_dst(program, pc);
        Bool grows = false;
        Bool bounded = false;
        for (IrStmtId d = ir_stmt_list_first(grow_jobs); !ir_stmt_none(d); d = ir_stmt_list_next(grow_jobs, d)) {
            if (atom_is_name(program, ir_stmt_a_atom(program, d), dst) || atom_is_name(program, ir_stmt_b_atom(program, d), dst)) grows = true;
        }
        for (IrStmtId d = ir_stmt_list_first(cmp_jobs); !ir_stmt_none(d); d = ir_stmt_list_next(cmp_jobs, d)) {
            Bool left_phi = atom_is_name(program, ir_stmt_a_atom(program, d), dst);
            Bool right_phi = atom_is_name(program, ir_stmt_b_atom(program, d), dst);
            if (((left_phi && atom_is_static_bound(program, name_bt, ir_stmt_b_atom(program, d))) || (right_phi && atom_is_static_bound(program, name_bt, ir_stmt_a_atom(program, d)))) && phi_controls_exit(program, pc, name_bt)) bounded = true;
        }
        if (grows) ir_stmt_bits_mark(phi_grows, pc);
        if (bounded) ir_stmt_bits_mark(phi_bounded, pc);
    }
    for (IrStmtId pc = ir_stmt_list_first(phi_jobs); !ir_stmt_none(pc); pc = ir_stmt_list_next(phi_jobs, pc)) {
        if (!ir_stmt_bits_marked(phi_grows, pc) || ir_stmt_bits_marked(phi_bounded, pc)) continue;
        Bool finite_loop = false;
        for (IrStmtId other = ir_stmt_list_first(phi_jobs); !ir_stmt_none(other); other = ir_stmt_list_next(phi_jobs, other)) {
            if (pc == other || !ir_stmt_bits_marked(phi_bounded, other)) continue;
            if (phi_same_preds(program, pc, other) && phi_controls_exit(program, other, name_bt)) finite_loop = true;
        }
        if (finite_loop) continue;
        SymId dst = ir_stmt_dst(program, pc);
        stmt_div_set(program, stmt_div, pc, static_cast<U8>(BindTime::Dynamic));
        ir_or_stmt_flags(program, pc, FlagGeneralize | FlagDynamic);
        if (name_known(program, dst)) name_set(program, name_bt, dst, static_cast<U8>(Bt::Dynamic));
    }
    return Status::Ok;
}

static Bool name_in_atom(const Program* program, IrAtomId atom, const SymCol* dep) noexcept {
    if (!ir_atom_live(program, atom) || ir_atom_op(program, atom) != static_cast<U8>(AtomOp::Local)) return false;
    SymId name = ir_atom_name(program, atom);
    return name_known(program, name) && name_get(program, dep, name) != 0;
}

static Status mark_growing_params(Program* program, const IdBitSet* reach_sprite, IdMap* param_div, SymCol* name_bt, IdMap* stmt_div) noexcept {
    SymCol* dep = bta_name_col(program);
    if (dep == nullptr) return Status::Full;
    for (IrSpriteId sprite = ir_sprite_first(program); !ir_sprite_none(sprite); sprite = ir_next_sprite(program, sprite)) {
        if (reach_sprite != nullptr && !ir_sprite_bits_marked(reach_sprite, sprite)) continue;
        BtaJobs jobs{};
        if (bta_jobs_init(program, &jobs) != Status::Ok) return Status::Full;
        if (collect_unit(program, ir_sprite_entry(program, sprite), &jobs) != Status::Ok) return Status::Full;
        IrParamId first = ir_sprite_param_first(program, sprite);
        for (IrParamId at = ir_param_none(first) ? IrParamId{} : ir_sprite_param_next(program, sprite, first); !ir_param_none(at); at = ir_sprite_param_next(program, sprite, at)) {
            if (param_map_get(param_div, at) != static_cast<U8>(BindTime::Static)) continue;
            SymId pname = ir_param_name(program, at);
            if (!name_known(program, pname)) continue;
            name_fill(program, dep, 0);
            name_set(program, dep, pname, 1);
            for (U32 iter = 0; iter < bta_name_count(program) + 1u; ++iter) {
                Bool grew_dep = false;
                for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
                    for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[k]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[k], job_pc)) {
                        IrStmtId pc = job_pc;
                        U8 op = ir_stmt_op(program, pc);
                        if (op == static_cast<U8>(StmtOp::Store) || op == static_cast<U8>(StmtOp::Label)) continue;
                        SymId dst = ir_stmt_dst(program, pc);
                        if (!name_known(program, dst) || name_get(program, dep, dst)) continue;
                        Bool hit = name_in_atom(program, ir_stmt_a_atom(program, pc), dep) || name_in_atom(program, ir_stmt_b_atom(program, pc), dep);
                        if (op == static_cast<U8>(StmtOp::Phi) || op == static_cast<U8>(StmtOp::Call)) {
                            for (IrArgId arg = ir_stmt_arg_first(program, pc); !ir_arg_none(arg); arg = ir_stmt_arg_next(program, pc, arg)) {
                                if (name_in_atom(program, ir_arg_atom(program, arg), dep)) hit = true;
                            }
                        }
                        if (!hit) continue;
                        name_set(program, dep, dst, 1);
                        grew_dep = true;
                    }
                }
                if (!grew_dep) break;
            }
            Bool grows = false;
            Bool mul_grows = false;
            Bool bounded = false;
            Bool self_tail = false;
            for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Add)]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Add)], job_pc)) {
                IrStmtId pc = job_pc;
                if (name_in_atom(program, ir_stmt_a_atom(program, pc), dep) || name_in_atom(program, ir_stmt_b_atom(program, pc), dep)) grows = true;
            }
            for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Sub)]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Sub)], job_pc)) {
                IrStmtId pc = job_pc;
                if (name_in_atom(program, ir_stmt_a_atom(program, pc), dep) || name_in_atom(program, ir_stmt_b_atom(program, pc), dep)) grows = true;
            }
            for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Mul)]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Mul)], job_pc)) {
                IrStmtId pc = job_pc;
                if (name_in_atom(program, ir_stmt_a_atom(program, pc), dep) || name_in_atom(program, ir_stmt_b_atom(program, pc), dep)) {
                    grows = true;
                    mul_grows = true;
                }
            }
            for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Shl)]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Shl)], job_pc)) {
                IrStmtId pc = job_pc;
                if (name_in_atom(program, ir_stmt_a_atom(program, pc), dep) || name_in_atom(program, ir_stmt_b_atom(program, pc), dep)) {
                    grows = true;
                    mul_grows = true;
                }
            }
            for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
                U8 op = static_cast<U8>(k);
                if (op != static_cast<U8>(StmtOp::Eq) && op != static_cast<U8>(StmtOp::Ne) && op != static_cast<U8>(StmtOp::Lt) && op != static_cast<U8>(StmtOp::Gt) && op != static_cast<U8>(StmtOp::Le) && op != static_cast<U8>(StmtOp::Ge)) continue;
                for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[k]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[k], job_pc)) {
                    IrStmtId pc = job_pc;
                    Bool left = name_in_atom(program, ir_stmt_a_atom(program, pc), dep);
                    Bool right = name_in_atom(program, ir_stmt_b_atom(program, pc), dep);
                    if (((left && atom_is_static_bound(program, name_bt, ir_stmt_b_atom(program, pc))) || (right && atom_is_static_bound(program, name_bt, ir_stmt_a_atom(program, pc)))) && name_controls_exit(program, ir_stmt_dst(program, pc), ir_sprite_entry(program, sprite), sprite)) bounded = true;
                }
            }
            for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Tail)]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Tail)], job_pc)) {
                IrStmtId pc = job_pc;
                if (ir_stmt_c_sprite(program, pc) != sprite) continue;
                IrParamId pcur = ir_sprite_param_first(program, sprite);
                IrArgId acur = ir_stmt_arg_first(program, pc);
                if (!ir_param_none(pcur)) pcur = ir_sprite_param_next(program, sprite, pcur);
                if (!ir_arg_none(acur)) acur = ir_stmt_arg_next(program, pc, acur);
                while (!ir_param_none(pcur) && !ir_arg_none(acur)) {
                    if (pcur == at && name_in_atom(program, ir_arg_atom(program, acur), dep)) self_tail = true;
                    pcur = ir_sprite_param_next(program, sprite, pcur);
                    acur = ir_stmt_arg_next(program, pc, acur);
                }
            }
            if (mul_grows) bounded = false;
            if (grows && self_tail && !bounded) {
                param_map_set(param_div, at, static_cast<U8>(BindTime::Dynamic));
                if (name_bt != nullptr) name_set(program, name_bt, pname, static_cast<U8>(Bt::Dynamic));
                for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Tail)]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Tail)], job_pc)) {
                    IrStmtId pc = job_pc;
                    if (ir_stmt_c_sprite(program, pc) != sprite) continue;
                    ir_or_stmt_flags(program, pc, FlagGeneralize);
                    stmt_div_set(program, stmt_div, pc, static_cast<U8>(BindTime::Dynamic));
                }
            }
        }
    }
    return Status::Ok;
}

static Bool routine_is_recursive(Program* program, IrRoutineId routine) noexcept {
    if (!ir_routine_live(program, routine)) return false;
    IdBitSet* seen = id_bitset_alloc(program_arena(program));
    IdBitSet* pending = id_bitset_alloc(program_arena(program));
    if (routine_bits_col(program, seen) != Status::Ok || routine_bits_col(program, pending) != Status::Ok) return true;
    ir_routine_bits_mark(pending, routine);
    Bool progress = true;
    while (progress) {
        progress = false;
        for (IrRoutineId r = ir_routine_first(program); !ir_routine_none(r); r = ir_next_routine(program, r)) {
            if (!ir_routine_bits_marked(pending, r) || ir_routine_bits_marked(seen, r)) continue;
            ir_routine_bits_mark(seen, r);
            progress = true;
            BtaJobs jobs{};
            if (bta_jobs_init(program, &jobs) != Status::Ok) return true;
            if (collect_unit(program, ir_routine_entry(program, r), &jobs) != Status::Ok) return true;
            for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Call)]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Call)], job_pc)) {
                IrRoutineId callee = ir_stmt_c_routine(program, job_pc);
                if (callee == routine) return true;
                if (ir_routine_live(program, callee) && !ir_routine_bits_marked(seen, callee)) ir_routine_bits_mark(pending, callee);
            }
        }
    }
    return false;
}

static Void stamp_call_flags(Program* program, IdMap* stmt_div, SymCol* name_bt) noexcept {
    IdBitSet* recursive_routine = id_bitset_alloc(program_arena(program));
    Bool have_recursive = routine_bits_col(program, recursive_routine) == Status::Ok;
    if (have_recursive) {
        for (IrRoutineId routine = ir_routine_first(program); !ir_routine_none(routine); routine = ir_next_routine(program, routine)) {
            if (routine_is_recursive(program, routine)) ir_routine_bits_mark(recursive_routine, routine);
        }
    }
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) {
        U8 op = ir_stmt_op(program, stmt);
        if (op != static_cast<U8>(StmtOp::Call) && op != static_cast<U8>(StmtOp::Tail)) continue;
        ir_set_stmt_flags(program, stmt, ir_stmt_flags(program, stmt) & (~(FlagUnfold | FlagResidualCall)));
        Bool recursive = false;
        if (op == static_cast<U8>(StmtOp::Call) && ir_routine_live(program, ir_stmt_c_routine(program, stmt))) {
            recursive = have_recursive ? ir_routine_bits_marked(recursive_routine, ir_stmt_c_routine(program, stmt)) : routine_is_recursive(program, ir_stmt_c_routine(program, stmt));
        }
        if (ir_stmt_has_flag(program, stmt, FlagStatic) && !recursive) ir_or_stmt_flags(program, stmt, FlagUnfold);
        else {
            ir_or_stmt_flags(program, stmt, FlagResidualCall);
            if (recursive && op == static_cast<U8>(StmtOp::Call)) {
                ir_set_stmt_flags(program, stmt, (ir_stmt_flags(program, stmt) | FlagDynamic | FlagResidualCall) & ~FlagStatic);
                if (stmt_div != nullptr) stmt_map_set(stmt_div, stmt, static_cast<U8>(BindTime::Dynamic));
                ir_set_stmt_bt(program, stmt, static_cast<U8>(BindTime::Dynamic));
                SymId dst = ir_stmt_dst(program, stmt);
                if (name_bt != nullptr && name_known(program, dst)) name_set(program, name_bt, dst, static_cast<U8>(Bt::Dynamic));
            }
        }
    }
}

static Status congruent_division(Program* program, const IdBitSet* reachable, SymCol* name_bt, IdMap* slot_bt, IdMap* stmt_div, ParseError* error) noexcept {
    for (U32 iter = 0; iter < bta_stmt_walk(program) + bta_name_count(program) + 2u; ++iter) {
        Bool changed = false;
        for (IrStmtId pc = ir_stmt_first(program); !ir_stmt_none(pc); pc = ir_next_stmt(program, pc)) {
            if (!ir_stmt_bits_marked(reachable, pc)) {
                if (stmt_div_get(program, stmt_div, pc) != static_cast<U8>(BindTime::Dynamic)) {
                    stmt_div_set(program, stmt_div, pc, static_cast<U8>(BindTime::Dynamic));
                    changed = true;
                }
                continue;
            }
            if (stmt_div_get(program, stmt_div, pc) != static_cast<U8>(BindTime::Static) && stmt_div_get(program, stmt_div, pc) != static_cast<U8>(BindTime::Dynamic)) {
                stmt_div_set(program, stmt_div, pc, static_cast<U8>(BindTime::Dynamic));
                changed = true;
            }
            if (stmt_div_get(program, stmt_div, pc) != static_cast<U8>(BindTime::Static)) continue;
            U8 op = ir_stmt_op(program, pc);
            if (op == static_cast<U8>(StmtOp::Label) || op == static_cast<U8>(StmtOp::Jmp) || op == static_cast<U8>(StmtOp::Alloc) || op == static_cast<U8>(StmtOp::Frame) || op == static_cast<U8>(StmtOp::BufFree)) continue;
            Bt args = Bt::Static;
            if (!ir_atom_none(ir_stmt_a_atom(program, pc))) args = join_bt(args, atom_bt(program, name_bt, slot_bt, ir_stmt_a_atom(program, pc)));
            if (!ir_stmt_none(ir_stmt_b_stmt(program, pc)) && op != static_cast<U8>(StmtOp::Br) && op != static_cast<U8>(StmtOp::If)) {
                args = join_bt(args, atom_bt(program, name_bt, slot_bt, ir_stmt_b_atom(program, pc)));
            }
            if (op == static_cast<U8>(StmtOp::Phi) || op == static_cast<U8>(StmtOp::Call) || op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame)) {
                for (IrArgId arg = ir_stmt_arg_first(program, pc); !ir_arg_none(arg); arg = ir_stmt_arg_next(program, pc, arg)) args = join_bt(args, atom_bt(program, name_bt, slot_bt, ir_arg_atom(program, arg)));
            }
            if (args == Bt::Dynamic) {
                if (ir_stmt_has_flag(program, pc, DemandStatic)) {
                    bta_error(error, "static annotation expects a constant");
                    return Status::Parse;
                }
                stmt_div_set(program, stmt_div, pc, static_cast<U8>(BindTime::Dynamic));
                SymId name = ir_stmt_dst(program, pc);
                if (op != static_cast<U8>(StmtOp::Store) && op != static_cast<U8>(StmtOp::Label) && name_known(program, name)) name_set(program, name_bt, name, static_cast<U8>(Bt::Dynamic));
                if (op == static_cast<U8>(StmtOp::Store) && ir_slot_live(program, ir_stmt_slot(program, pc))) slot_map_set(slot_bt, ir_stmt_slot(program, pc), static_cast<U8>(Bt::Dynamic));
                changed = true;
            }
        }
        if (!changed) break;
    }
    return Status::Ok;
}

static Status mark_units_from_main(Program* program, IdBitSet* reach_sprite, IdBitSet* reach_routine, IdBitSet* reachable) noexcept {
    IdBitSet* walked_sprite = id_bitset_alloc(program_arena(program));
    IdBitSet* walked_routine = id_bitset_alloc(program_arena(program));
    if (sprite_bits_col(program, walked_sprite) != Status::Ok || routine_bits_col(program, walked_routine) != Status::Ok) return Status::Full;
    bits_clear(reach_sprite);
    bits_clear(reach_routine);
    if (reachable != nullptr) bits_clear(reachable);
    IrSpriteId main = ir_main_sprite(program);
    if (!ir_sprite_live(program, main)) {
        IrSpriteId found = program_find_sprite(program, program_syms(program) == nullptr ? SymId{} : sym_find(program_syms(program), "main", 4));
        if (!ir_sprite_none(found)) {
            ir_set_main_sprite(program, found);
            main = ir_main_sprite(program);
        }
    }
    if (ir_sprite_live(program, main)) ir_sprite_bits_mark(reach_sprite, main);
    Bool progress = true;
    while (progress) {
        progress = false;
        for (IrRoutineId routine = ir_routine_first(program); !ir_routine_none(routine); routine = ir_next_routine(program, routine)) {
            if (!ir_routine_bits_marked(reach_routine, routine) || ir_routine_bits_marked(walked_routine, routine)) continue;
            ir_routine_bits_mark(walked_routine, routine);
            progress = true;
            BtaJobs jobs{};
            if (bta_jobs_init(program, &jobs) != Status::Ok) return Status::Full;
            if (collect_unit(program, ir_routine_entry(program, routine), &jobs) != Status::Ok) return Status::Full;
            for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
                for (IrStmtId marked = ir_stmt_list_first(jobs.ids[k]); !ir_stmt_none(marked); marked = ir_stmt_list_next(jobs.ids[k], marked)) {
                    if (reachable != nullptr) ir_stmt_bits_mark(reachable, marked);
                }
            }
            for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Call)]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Call)], job_pc)) {
                IrRoutineId callee = ir_stmt_c_routine(program, job_pc);
                if (ir_routine_live(program, callee)) ir_routine_bits_mark(reach_routine, callee);
            }
        }
        for (IrSpriteId sprite = ir_sprite_first(program); !ir_sprite_none(sprite); sprite = ir_next_sprite(program, sprite)) {
            if (!ir_sprite_bits_marked(reach_sprite, sprite) || ir_sprite_bits_marked(walked_sprite, sprite)) continue;
            ir_sprite_bits_mark(walked_sprite, sprite);
            progress = true;
            BtaJobs jobs{};
            if (bta_jobs_init(program, &jobs) != Status::Ok) return Status::Full;
            if (collect_unit(program, ir_sprite_entry(program, sprite), &jobs) != Status::Ok) return Status::Full;
            for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
                for (IrStmtId marked = ir_stmt_list_first(jobs.ids[k]); !ir_stmt_none(marked); marked = ir_stmt_list_next(jobs.ids[k], marked)) {
                    if (reachable != nullptr) ir_stmt_bits_mark(reachable, marked);
                }
            }
            for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Call)]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Call)], job_pc)) {
                IrRoutineId callee = ir_stmt_c_routine(program, job_pc);
                if (ir_routine_live(program, callee)) ir_routine_bits_mark(reach_routine, callee);
            }
            for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Tail)]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Tail)], job_pc)) {
                IrSpriteId callee = ir_stmt_c_sprite(program, job_pc);
                if (ir_sprite_live(program, callee)) ir_sprite_bits_mark(reach_sprite, callee);
            }
            for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Frame)]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Frame)], job_pc)) {
                IrSpriteId callee = ir_stmt_c_sprite(program, job_pc);
                if (ir_sprite_live(program, callee)) ir_sprite_bits_mark(reach_sprite, callee);
            }
            if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::TailFrame)])) {
                for (IrSpriteId other = ir_sprite_first(program); !ir_sprite_none(other); other = ir_next_sprite(program, other)) ir_sprite_bits_mark(reach_sprite, other);
            }
        }
    }
    return Status::Ok;
}

static Status program_bta_tables(ArcState* st, ParseError* error) noexcept {
    Program* program = arc_program(st);
    if (program == nullptr) return Status::BadArg;
    SymCol* name_bt = nullptr;
    name_bt = bta_name_col(program);
    if (name_bt == nullptr) return Status::Full;
    IdMap* slot_bt = id_map_alloc(program_arena(program));
    IdMap* routine_bt = id_map_alloc(program_arena(program));
    IdMap* param_eff = id_map_alloc(program_arena(program));
    IdMap* seen_sprite = id_map_alloc(program_arena(program));
    IdMap* seen_routine = id_map_alloc(program_arena(program));
    IdBitSet* reachable = id_bitset_alloc(program_arena(program));
    IdMap* live_buf = id_map_alloc(program_arena(program));
    if (name_bt == nullptr || slot_map_col(program, slot_bt) != Status::Ok || routine_map_col(program, routine_bt) != Status::Ok || param_map_col(program, param_eff) != Status::Ok || sprite_map_col(program, seen_sprite) != Status::Ok || routine_map_col(program, seen_routine) != Status::Ok || stmt_bits_col(program, reachable) != Status::Ok || buf_map_col(program, live_buf) != Status::Ok) return Status::Full;
    for (IrBufId buf = ir_buf_first(program); !ir_buf_none(buf); buf = ir_next_buf(program, buf)) buf_map_set(live_buf, buf, ir_buf_bt(program, buf) == static_cast<U8>(BindTime::Dynamic) ? static_cast<U8>(Bt::Dynamic) : static_cast<U8>(Bt::Static));
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) ir_set_stmt_bt(program, stmt, static_cast<U8>(BindTime::Dynamic));
    for (IrSlotId slot = ir_slot_first(program); !ir_slot_none(slot); slot = ir_next_slot(program, slot)) {
        if (ir_slot_bt(program, slot) == static_cast<U8>(BindTime::Static)) slot_map_set(slot_bt, slot, static_cast<U8>(Bt::Static));
        else slot_map_set(slot_bt, slot, static_cast<U8>(Bt::Dynamic));
        if (ir_slot_bt(program, slot) == static_cast<U8>(BindTime::Infer)) slot_map_set(slot_bt, slot, static_cast<U8>(Bt::Static));
    }
    for (IrParamId param = ir_param_first(program); !ir_param_none(param); param = ir_next_param(program, param)) {
        if (ir_param_bt(program, param) == static_cast<U8>(BindTime::Dynamic)) param_map_set(param_eff, param, static_cast<U8>(BindTime::Dynamic));
        else if (ir_param_bt(program, param) == static_cast<U8>(BindTime::Static)) param_map_set(param_eff, param, static_cast<U8>(BindTime::Static));
        else if (ir_param_type(program, param) == static_cast<U8>(Type::Frame)) param_map_set(param_eff, param, static_cast<U8>(BindTime::Static));
        else param_map_set(param_eff, param, static_cast<U8>(BindTime::Dynamic));
    }
    for (IrRoutineId routine = ir_routine_first(program); !ir_routine_none(routine); routine = ir_next_routine(program, routine)) {
        routine_map_set(routine_bt, routine, static_cast<U8>(Bt::Static));
        for (IrParamId at = ir_routine_param_first(program, routine); !ir_param_none(at); at = ir_routine_param_next(program, routine, at)) {
            if (ir_param_bt(program, at) == static_cast<U8>(BindTime::Dynamic)) param_map_set(param_eff, at, static_cast<U8>(BindTime::Dynamic));
            else param_map_set(param_eff, at, static_cast<U8>(BindTime::Static));
        }
    }
    for (IrSpriteId sprite = ir_sprite_first(program); !ir_sprite_none(sprite); sprite = ir_next_sprite(program, sprite)) {
        for (IrParamId at = ir_sprite_param_first(program, sprite); !ir_param_none(at); at = ir_sprite_param_next(program, sprite, at)) {
            if (ir_param_type(program, at) == static_cast<U8>(Type::Frame) && ir_param_bt(program, at) != static_cast<U8>(BindTime::Dynamic)) {
                param_map_set(param_eff, at, static_cast<U8>(BindTime::Static));
            }
        }
    }

    IrSpriteId main = ir_main_sprite(program);
    if (!ir_sprite_live(program, main)) {
        IrSpriteId found = program_find_sprite(program, program_syms(program) == nullptr ? SymId{} : sym_find(program_syms(program), "main", 4));
        if (!ir_sprite_none(found)) {
            ir_set_main_sprite(program, found);
            main = ir_main_sprite(program);
        }
    }
    if (ir_sprite_live(program, main)) enqueue_sprite(seen_sprite, program, main);
    U32 guard = 0;
    while ((!ir_sprite_none(pending_sprite(program, seen_sprite)) || !ir_routine_none(pending_routine(program, seen_routine))) && guard++ < bta_sprite_walk(program) + bta_routine_walk(program) + bta_stmt_walk(program) + 8u) {
        while (!ir_routine_none(pending_routine(program, seen_routine))) {
            IrRoutineId r = pending_routine(program, seen_routine);
            routine_map_set(seen_routine, r, 2);
            Status st = analyze_unit(program, ir_routine_entry(program, r), r, IrSpriteId{}, param_eff, name_bt, slot_bt, routine_bt, live_buf, error);
            if (st != Status::Ok) return st;
            BtaJobs jobs{};
            if (bta_jobs_init(program, &jobs) != Status::Ok) return Status::Full;
            if (collect_unit(program, ir_routine_entry(program, r), &jobs) != Status::Ok) return Status::Full;
            for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
                for (IrStmtId marked = ir_stmt_list_first(jobs.ids[k]); !ir_stmt_none(marked); marked = ir_stmt_list_next(jobs.ids[k], marked)) ir_stmt_bits_mark(reachable, marked);
            }
            st = join_call_jobs(program, jobs.ids[static_cast<U32>(StmtOp::Call)], name_bt, slot_bt, param_eff, error);
            if (st != Status::Ok) return st;
            for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Call)]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Call)], job_pc)) {
                IrRoutineId callee = ir_stmt_c_routine(program, job_pc);
                if (ir_routine_live(program, callee) && routine_map_get(seen_routine, callee) != 2) {
                    routine_map_set(seen_routine, callee, 1);
                }
            }
        }
        IrSpriteId s = pending_sprite(program, seen_sprite);
        if (ir_sprite_none(s)) break;
        sprite_map_set(seen_sprite, s, 2);
        Status st = analyze_unit(program, ir_sprite_entry(program, s), IrRoutineId{}, s, param_eff, name_bt, slot_bt, routine_bt, live_buf, error);
        if (st != Status::Ok) return st;
        BtaJobs jobs{};
        if (bta_jobs_init(program, &jobs) != Status::Ok) return Status::Full;
        if (collect_unit(program, ir_sprite_entry(program, s), &jobs) != Status::Ok) return Status::Full;
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[k]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[k], job_pc)) ir_stmt_bits_mark(reachable, job_pc);
        }
        IdMap* before_param = id_map_alloc(program_arena(program));
        if (param_map_col(program, before_param) != Status::Ok) return Status::Full;
        for (IrParamId param = ir_param_first(program); !ir_param_none(param); param = ir_next_param(program, param)) param_map_set(before_param, param, param_map_get(param_eff, param));
        st = join_unit_calls(program, ir_sprite_entry(program, s), name_bt, slot_bt, param_eff, error);
        if (st != Status::Ok) return st;
        for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Call)]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Call)], job_pc)) {
            IrRoutineId callee = ir_stmt_c_routine(program, job_pc);
            if (!ir_routine_live(program, callee)) continue;
            Bool lifted = false;
            for (IrParamId at = ir_routine_param_first(program, callee); !ir_param_none(at); at = ir_routine_param_next(program, callee, at)) {
                if (param_map_get(before_param, at) != param_map_get(param_eff, at)) lifted = true;
            }
            if (routine_map_get(seen_routine, callee) != 2 || lifted) {
                routine_map_set(seen_routine, callee, 1);
            }
        }
        for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Tail)]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Tail)], job_pc)) {
            IrSpriteId callee = ir_stmt_c_sprite(program, job_pc);
            if (!ir_sprite_live(program, callee)) continue;
            Bool lifted = false;
            for (IrParamId at = ir_sprite_param_first(program, callee); !ir_param_none(at); at = ir_sprite_param_next(program, callee, at)) {
                if (param_map_get(before_param, at) != param_map_get(param_eff, at)) lifted = true;
            }
            if (sprite_map_get(seen_sprite, callee) != 2 || lifted) {
                sprite_map_set(seen_sprite, callee, 1);
            }
        }
        if (!ir_stmt_list_empty(jobs.ids[static_cast<U32>(StmtOp::TailFrame)])) {
            for (IrSpriteId t = ir_sprite_first(program); !ir_sprite_none(t); t = ir_next_sprite(program, t)) {
                if (sprite_map_get(seen_sprite, t) != 2) {
                    sprite_map_set(seen_sprite, t, 1);
                }
            }
        }
        for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Frame)]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Frame)], job_pc)) {
            IrSpriteId callee = ir_stmt_c_sprite(program, job_pc);
            if (ir_sprite_live(program, callee) && sprite_map_get(seen_sprite, callee) != 2) {
                sprite_map_set(seen_sprite, callee, 1);
            }
        }
    }
    Status finite = mark_finite_and_dead(program, reachable, name_bt, nullptr);
    if (finite != Status::Ok) return finite;
    IdBitSet* reach_sprite = id_bitset_alloc(program_arena(program));
    if (sprite_bits_col(program, reach_sprite) != Status::Ok) return Status::Full;
    for (IrSpriteId s = ir_sprite_first(program); !ir_sprite_none(s); s = ir_next_sprite(program, s)) {
        if (sprite_map_get(seen_sprite, s)) ir_sprite_bits_mark(reach_sprite, s);
    }
    Status growing = mark_growing_params(program, reach_sprite, param_eff, name_bt, nullptr);
    if (growing != Status::Ok) return growing;
    for (IrSpriteId s = ir_sprite_first(program); !ir_sprite_none(s); s = ir_next_sprite(program, s)) {
        if (!sprite_map_get(seen_sprite, s)) continue;
        Status st = analyze_unit(program, ir_sprite_entry(program, s), IrRoutineId{}, s, param_eff, name_bt, slot_bt, routine_bt, live_buf, error);
        if (st != Status::Ok) return st;
        BtaJobs jobs{};
        if (bta_jobs_init(program, &jobs) != Status::Ok) return Status::Full;
        if (collect_unit(program, ir_sprite_entry(program, s), &jobs) != Status::Ok) return Status::Full;
        for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Call)]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Call)], job_pc)) {
            IrStmtId pc = job_pc;
            IrRoutineId callee = ir_stmt_c_routine(program, pc);
            if (!ir_routine_live(program, callee)) continue;
            Bool all_static = true;
            IdMap* saved = id_map_alloc(program_arena(program));
            IdMap* saved_stmt = id_map_alloc(program_arena(program));
            SymCol* saved_name = bta_name_col(program);
            if (saved_name == nullptr) return Status::Full;
            if (param_map_col(program, saved) != Status::Ok || stmt_map_col(program, saved_stmt) != Status::Ok || saved_name == nullptr) return Status::Full;
            for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) stmt_map_set(saved_stmt, stmt, ir_stmt_bt(program, stmt));
            name_copy(program, saved_name, name_bt);
            IrArgId arg = ir_stmt_arg_first(program, pc);
            IrParamId at = ir_routine_param_first(program, callee);
            while (!ir_arg_none(arg) && !ir_param_none(at)) {
                param_map_set(saved, at, param_map_get(param_eff, at));
                Bt got = atom_bt(program, name_bt, slot_bt, ir_arg_atom(program, arg));
                if (got != Bt::Static) all_static = false;
                param_map_set(param_eff, at, got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic));
                arg = ir_stmt_arg_next(program, pc, arg);
                at = ir_routine_param_next(program, callee, at);
            }
            if (all_static) {
                Status analyzed = analyze_unit(program, ir_routine_entry(program, callee), callee, IrSpriteId{}, param_eff, name_bt, slot_bt, routine_bt, live_buf, error);
                if (analyzed != Status::Ok) return analyzed;
                Bool ret_static = true;
                BtaJobs callee_jobs{};
                if (bta_jobs_init(program, &callee_jobs) != Status::Ok) return Status::Full;
                if (collect_unit(program, ir_routine_entry(program, callee), &callee_jobs) != Status::Ok) return Status::Full;
                for (IrStmtId ret_pc = ir_stmt_list_first(callee_jobs.ids[static_cast<U32>(StmtOp::Return)]); !ir_stmt_none(ret_pc); ret_pc = ir_stmt_list_next(callee_jobs.ids[static_cast<U32>(StmtOp::Return)], ret_pc)) {
                    if (ir_stmt_bt(program, ret_pc) != static_cast<U8>(BindTime::Static)) ret_static = false;
                }
                for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) ir_set_stmt_bt(program, stmt, stmt_map_get(saved_stmt, stmt));
                name_copy(program, name_bt, saved_name);
                if (ret_static) {
                    ir_set_stmt_bt(program, pc, static_cast<U8>(BindTime::Static));
                    ir_or_stmt_flags(program, pc, FlagSpecialize);
                    SymId dst = ir_stmt_dst(program, pc);
                    if (name_known(program, dst)) name_set(program, name_bt, dst, static_cast<U8>(Bt::Static));
                } else {
                    ir_set_stmt_bt(program, pc, static_cast<U8>(BindTime::Dynamic));
                    SymId dst = ir_stmt_dst(program, pc);
                    if (name_known(program, dst)) name_set(program, name_bt, dst, static_cast<U8>(Bt::Dynamic));
                }
            }
            arg = ir_stmt_arg_first(program, pc);
            at = ir_routine_param_first(program, callee);
            while (!ir_arg_none(arg) && !ir_param_none(at)) {
                param_map_set(param_eff, at, param_map_get(saved, at));
                arg = ir_stmt_arg_next(program, pc, arg);
                at = ir_routine_param_next(program, callee, at);
            }
        }
    }
    Status cong = congruent_division(program, reachable, name_bt, slot_bt, nullptr, error);
    if (cong != Status::Ok) return cong;
    stamp_stmt_flags(st, nullptr);
    stamp_call_flags(program, nullptr, name_bt);
    cong = congruent_division(program, reachable, name_bt, slot_bt, nullptr, error);
    if (cong != Status::Ok) return cong;
    stamp_stmt_flags(st, nullptr);
    stamp_call_flags(program, nullptr, name_bt);
    return check_static_demands(program, name_bt, slot_bt, reachable, error);
}

Void stamp_stmt_flags(ArcState* st, const IdMap* stmt_div) noexcept {
    Program* program = arc_program(st);
    if (program == nullptr) return;
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) {
        U32 keep = ir_stmt_flags(program, stmt) & (DemandStatic | DemandDynamic | FlagGeneralize | FlagUnfold | FlagResidualCall | FlagCompress | FlagSpecialize | FlagLift);
        U32 flags = keep;
        if (stmt_div_get(program, stmt_div, stmt) == static_cast<U8>(BindTime::Static)) flags |= FlagStatic | FlagLive;
        else flags |= FlagDynamic | FlagLive;
        if (stmt_has_flag(keep, DemandDynamic)) flags |= FlagDynamic;
        ir_set_stmt_flags(program, stmt, flags);
        ir_set_stmt_bt(program, stmt, stmt_div_get(program, stmt_div, stmt) == static_cast<U8>(BindTime::Static) ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic));
    }
}

static Bt div_atom(const Program* program, const SymCol* name_bt, const IdMap* slot_div, IrAtomId atom) noexcept {
    if (!ir_atom_live(program, atom)) return Bt::Dynamic;
    U8 op = ir_atom_op(program, atom);
    if (op == static_cast<U8>(AtomOp::Int) || op == static_cast<U8>(AtomOp::Bool) || op == static_cast<U8>(AtomOp::Float)) return Bt::Static;
    if (op == static_cast<U8>(AtomOp::Local)) {
        SymId name = ir_atom_name(program, atom);
        if (!name_known(program, name)) return Bt::Dynamic;
        return static_cast<Bt>(name_get(program, name_bt, name));
    }
    if (op == static_cast<U8>(AtomOp::Slot)) {
        IrSlotId slot = ir_atom_slot(program, atom);
        if (!ir_slot_live(program, slot)) return Bt::Dynamic;
        Bt got = slot_map_get(slot_div, slot) == static_cast<U8>(BindTime::Static) ? Bt::Static : Bt::Dynamic;
        SymId frame = ir_atom_frame(program, atom);
        if (!name_known(program, frame)) return Bt::Dynamic;
        return join_bt(got, static_cast<Bt>(name_get(program, name_bt, frame)));
    }
    if (op == static_cast<U8>(AtomOp::Buf)) {
        IrBufId buf = ir_atom_buf(program, atom);
        if (!ir_buf_live(program, buf)) return Bt::Dynamic;
        if (ir_buf_bt(program, buf) == static_cast<U8>(BindTime::Dynamic)) return Bt::Dynamic;
        return Bt::Static;
    }
    return Bt::Dynamic;
}

static Status analyze_division_unit(const Program* program, IrStmtId entry, IrRoutineId routine, IrSpriteId sprite, const IdMap* param_div, IdMap* slot_div, IdMap* stmt_div, SymCol* name_bt, IdMap* live_buf) noexcept {
    name_fill(program, name_bt, static_cast<U8>(Bt::Static));
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) {
        if (ir_stmt_op(program, stmt) != static_cast<U8>(StmtOp::Phi) || !ir_stmt_has_flag(program, stmt, FlagGeneralize)) continue;
        SymId name = ir_stmt_dst(program, stmt);
        if (name_known(program, name)) name_set(program, name_bt, name, static_cast<U8>(Bt::Dynamic));
    }
    if (ir_routine_live(program, routine)) {
        for (IrParamId at = ir_routine_param_first(program, routine); !ir_param_none(at); at = ir_routine_param_next(program, routine, at)) {
            SymId name = ir_param_name(program, at);
            if (name_known(program, name)) name_set(program, name_bt, name, param_map_get(param_div, at) == static_cast<U8>(BindTime::Static) ? static_cast<U8>(Bt::Static) : static_cast<U8>(Bt::Dynamic));
        }
    } else if (ir_sprite_live(program, sprite)) {
        for (IrParamId at = ir_sprite_param_first(program, sprite); !ir_param_none(at); at = ir_sprite_param_next(program, sprite, at)) {
            SymId name = ir_param_name(program, at);
            if (name_known(program, name)) name_set(program, name_bt, name, param_map_get(param_div, at) == static_cast<U8>(BindTime::Static) ? static_cast<U8>(Bt::Static) : static_cast<U8>(Bt::Dynamic));
        }
    }
    BtaJobs jobs{};
    Status ready = bta_jobs_init(const_cast<Program*>(program), &jobs);
    if (ready != Status::Ok) return ready;
    Status collected = collect_unit(const_cast<Program*>(program), entry, &jobs);
    if (collected != Status::Ok) return collected;
    for (U32 iter = 0; iter < bta_stmt_walk(program) + bta_name_count(program) + 4u; ++iter) {
        Bool changed = false;
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[k]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[k], job_pc)) {
                IrStmtId pc = job_pc;
                U8 op = ir_stmt_op(program, pc);
                Bt got = Bt::Static;
                if (op == static_cast<U8>(StmtOp::Let)) got = div_atom(program, name_bt, slot_div, ir_stmt_a_atom(program, pc));
                else if (stmt_is_unary(op) || stmt_is_cast(op)) got = div_atom(program, name_bt, slot_div, ir_stmt_a_atom(program, pc));
                else if (stmt_is_sizeof(op)) got = Bt::Static;
                else if (stmt_is_comma(op)) got = join_bt(div_atom(program, name_bt, slot_div, ir_stmt_a_atom(program, pc)), div_atom(program, name_bt, slot_div, ir_stmt_b_atom(program, pc)));
                else if (op == static_cast<U8>(StmtOp::Select)) got = join_bt(div_atom(program, name_bt, slot_div, ir_stmt_a_atom(program, pc)), join_bt(div_atom(program, name_bt, slot_div, ir_stmt_b_atom(program, pc)), div_atom(program, name_bt, slot_div, ir_stmt_c_atom(program, pc))));
                else if (stmt_is_bin(op)) {
                    got = join_bt(div_atom(program, name_bt, slot_div, ir_stmt_a_atom(program, pc)), div_atom(program, name_bt, slot_div, ir_stmt_b_atom(program, pc)));
                } else if (op == static_cast<U8>(StmtOp::Load)) {
                    got = join_bt(div_atom(program, name_bt, slot_div, ir_stmt_a_atom(program, pc)), div_atom(program, name_bt, slot_div, ir_stmt_b_atom(program, pc)));
                    IrBufId buf = buf_of_atom(program, ir_stmt_a_atom(program, pc));
                    if (!ir_buf_none(buf)) {
                        got = join_bt(got, buf_bt_of(program, buf, live_buf));
                        if (got == Bt::Dynamic && live_buf != nullptr && ir_buf_bt(program, buf) != static_cast<U8>(BindTime::Static) && buf_map_get(live_buf, buf) != static_cast<U8>(Bt::Dynamic)) {
                            buf_map_set(live_buf, buf, static_cast<U8>(Bt::Dynamic));
                            changed = true;
                        }
                    } else {
                        for (IrSlotId slot = ir_slot_first(program); !ir_slot_none(slot); slot = ir_next_slot(program, slot)) {
                            if (slot_map_get(slot_div, slot) != static_cast<U8>(BindTime::Static)) got = Bt::Dynamic;
                        }
                    }
                } else if (op == static_cast<U8>(StmtOp::Phi) || op == static_cast<U8>(StmtOp::Call)) {
                    got = ir_stmt_has_flag(program, pc, FlagGeneralize) ? Bt::Dynamic : Bt::Static;
                    for (IrArgId arg = ir_stmt_arg_first(program, pc); !ir_arg_none(arg); arg = ir_stmt_arg_next(program, pc, arg)) got = join_bt(got, div_atom(program, name_bt, slot_div, ir_arg_atom(program, arg)));
                    if (op == static_cast<U8>(StmtOp::Call) && ir_routine_live(program, ir_stmt_c_routine(program, pc))) {
                        IrRoutineId callee = ir_stmt_c_routine(program, pc);
                        BtaJobs ret_jobs{};
                        if (bta_jobs_init(const_cast<Program*>(program), &ret_jobs) != Status::Ok) return Status::Full;
                        if (collect_unit(const_cast<Program*>(program), ir_routine_entry(program, callee), &ret_jobs) != Status::Ok) return Status::Full;
                        for (IrStmtId ret_pc = ir_stmt_list_first(ret_jobs.ids[static_cast<U32>(StmtOp::Return)]); !ir_stmt_none(ret_pc); ret_pc = ir_stmt_list_next(ret_jobs.ids[static_cast<U32>(StmtOp::Return)], ret_pc)) {
                            if (stmt_map_get(stmt_div, ret_pc) == static_cast<U8>(BindTime::Dynamic)) got = Bt::Dynamic;
                        }
                    }
                } else if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br) || op == static_cast<U8>(StmtOp::Halt) || op == static_cast<U8>(StmtOp::Return)) {
                    got = div_atom(program, name_bt, slot_div, ir_stmt_a_atom(program, pc));
                } else if (op == static_cast<U8>(StmtOp::Store)) {
                    got = join_bt(div_atom(program, name_bt, slot_div, ir_stmt_a_atom(program, pc)), div_atom(program, name_bt, slot_div, ir_stmt_b_atom(program, pc)));
                    IrSlotId slot = ir_stmt_slot(program, pc);
                    if (ir_slot_live(program, slot) && ir_slot_bt(program, slot) == static_cast<U8>(BindTime::Dynamic)) got = Bt::Dynamic;
                    if (ir_slot_live(program, slot) && slot_map_get(slot_div, slot) == static_cast<U8>(BindTime::Static) && got == Bt::Dynamic) {
                        slot_map_set(slot_div, slot, static_cast<U8>(BindTime::Dynamic));
                        changed = true;
                    }
                } else if (op == static_cast<U8>(StmtOp::AddrStore)) {
                    got = join_bt(div_atom(program, name_bt, slot_div, ir_stmt_a_atom(program, pc)), join_bt(div_atom(program, name_bt, slot_div, ir_stmt_b_atom(program, pc)), div_atom(program, name_bt, slot_div, ir_stmt_c_atom(program, pc))));
                    IrBufId buf = buf_of_atom(program, ir_stmt_a_atom(program, pc));
                    if (ir_buf_none(buf)) got = Bt::Dynamic;
                    else {
                        got = join_bt(got, buf_bt_of(program, buf, live_buf));
                        if (got == Bt::Dynamic && live_buf != nullptr && ir_buf_bt(program, buf) != static_cast<U8>(BindTime::Static) && buf_map_get(live_buf, buf) != static_cast<U8>(Bt::Dynamic)) {
                            buf_map_set(live_buf, buf, static_cast<U8>(Bt::Dynamic));
                            changed = true;
                        }
                    }
                } else if (op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufRealloc)) {
                    got = div_atom(program, name_bt, slot_div, ir_stmt_a_atom(program, pc));
                    IrBufId buf = ir_stmt_c_buf(program, pc);
                    if (ir_buf_live(program, buf)) got = join_bt(got, buf_bt_of(program, buf, live_buf));
                    if (got == Bt::Dynamic && ir_buf_live(program, buf) && live_buf != nullptr && ir_buf_bt(program, buf) != static_cast<U8>(BindTime::Static) && buf_map_get(live_buf, buf) != static_cast<U8>(Bt::Dynamic)) {
                        buf_map_set(live_buf, buf, static_cast<U8>(Bt::Dynamic));
                        changed = true;
                    }
                } else if (op == static_cast<U8>(StmtOp::BufFree)) {
                    got = Bt::Static;
                    IrBufId buf = ir_stmt_c_buf(program, pc);
                    if (ir_buf_live(program, buf)) got = buf_bt_of(program, buf, live_buf);
                    if (got == Bt::Dynamic && ir_buf_live(program, buf) && live_buf != nullptr && ir_buf_bt(program, buf) != static_cast<U8>(BindTime::Static) && buf_map_get(live_buf, buf) != static_cast<U8>(Bt::Dynamic)) {
                        buf_map_set(live_buf, buf, static_cast<U8>(Bt::Dynamic));
                        changed = true;
                    }
                } else if (op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame)) {
                    got = op == static_cast<U8>(StmtOp::TailFrame) ? div_atom(program, name_bt, slot_div, ir_stmt_a_atom(program, pc)) : Bt::Static;
                    for (IrArgId arg = ir_stmt_arg_first(program, pc); !ir_arg_none(arg); arg = ir_stmt_arg_next(program, pc, arg)) got = join_bt(got, div_atom(program, name_bt, slot_div, ir_arg_atom(program, arg)));
                } else if (op == static_cast<U8>(StmtOp::Label) || op == static_cast<U8>(StmtOp::Jmp) || op == static_cast<U8>(StmtOp::Alloc) || op == static_cast<U8>(StmtOp::Frame)) {
                    got = Bt::Static;
                } else if (op >= static_cast<U8>(StmtOp::Count)) {
                    return Status::BadArg;
                }
                if (ir_stmt_has_flag(program, pc, DemandDynamic)) got = Bt::Dynamic;
                U8 want = got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic);
                if (stmt_map_get(stmt_div, pc) != want) {
                    stmt_map_set(stmt_div, pc, want);
                    changed = true;
                }
                if (!sym_none(ir_stmt_dst(program, pc)) && op != static_cast<U8>(StmtOp::Store) && op != static_cast<U8>(StmtOp::Label)) {
                    SymId name = ir_stmt_dst(program, pc);
                    if (name_known(program, name) && name_get(program, name_bt, name) == static_cast<U8>(Bt::Static) && got == Bt::Dynamic) {
                        name_set(program, name_bt, name, static_cast<U8>(Bt::Dynamic));
                        changed = true;
                    }
                }
            }
        }
        if (!changed) break;
    }
    return lift_dynamic_joins(const_cast<Program*>(program), entry, name_bt, stmt_div);
}

Status program_division(ArcState* st, const U8* main_div, U32 main_argc, IdMap* param_div, IdMap* slot_div, IdMap* stmt_div) noexcept {
    Program* program = arc_program(st);
    if (program == nullptr || param_div == nullptr || slot_div == nullptr || stmt_div == nullptr) return Status::BadArg;
    for (IrParamId param = ir_param_first(program); !ir_param_none(param); param = ir_next_param(program, param)) {
        if (ir_param_bt(program, param) == static_cast<U8>(BindTime::Dynamic)) param_map_set(param_div, param, static_cast<U8>(BindTime::Dynamic));
        else if (ir_param_bt(program, param) == static_cast<U8>(BindTime::Static)) param_map_set(param_div, param, static_cast<U8>(BindTime::Static));
        else param_map_set(param_div, param, static_cast<U8>(BindTime::Static));
    }
    IrSpriteId main = ir_main_sprite(program);
    if (!ir_sprite_live(program, main)) {
        IrSpriteId found = program_find_sprite(program, program_syms(program) == nullptr ? SymId{} : sym_find(program_syms(program), "main", 4));
        if (!ir_sprite_none(found)) {
            ir_set_main_sprite(program, found);
            main = ir_main_sprite(program);
        }
    }
    if (ir_sprite_live(program, main)) {
        IrParamId first = ir_sprite_param_first(program, main);
        if (!ir_param_none(first)) param_map_set(param_div, first, static_cast<U8>(BindTime::Static));
        U32 value_i = 0;
        for (IrParamId at = ir_param_none(first) ? IrParamId{} : ir_sprite_param_next(program, main, first); !ir_param_none(at); at = ir_sprite_param_next(program, main, at)) {
            if (ir_param_type(program, at) == static_cast<U8>(Type::Frame)) {
                if (ir_param_bt(program, at) == static_cast<U8>(BindTime::Dynamic)) param_map_set(param_div, at, static_cast<U8>(BindTime::Dynamic));
                else param_map_set(param_div, at, static_cast<U8>(BindTime::Static));
                continue;
            }
            if (value_i >= main_argc) return Status::BadArg;
            if (ir_param_bt(program, at) == static_cast<U8>(BindTime::Dynamic)) param_map_set(param_div, at, static_cast<U8>(BindTime::Dynamic));
            else if (ir_param_bt(program, at) == static_cast<U8>(BindTime::Static)) param_map_set(param_div, at, static_cast<U8>(BindTime::Static));
            else param_map_set(param_div, at, main_div[value_i]);
            ++value_i;
        }
        if (value_i != main_argc) return Status::BadArg;
    }
    for (IrSlotId slot = ir_slot_first(program); !ir_slot_none(slot); slot = ir_next_slot(program, slot)) {
        slot_map_set(slot_div, slot, ir_slot_bt(program, slot) == static_cast<U8>(BindTime::Dynamic) ? static_cast<U8>(BindTime::Dynamic) : static_cast<U8>(BindTime::Static));
    }
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) stmt_map_set(stmt_div, stmt, static_cast<U8>(BindTime::Static));
    SymCol* name_bt = nullptr;
    name_bt = bta_name_col(program);
    if (name_bt == nullptr) return Status::Full;
    IdMap* live_buf_store = id_map_alloc(program_arena(program));
    IdMap* live_buf = live_buf_store;
    if (name_bt == nullptr || buf_map_col(program, live_buf) != Status::Ok) return Status::Full;
    for (IrBufId buf = ir_buf_first(program); !ir_buf_none(buf); buf = ir_next_buf(program, buf)) buf_map_set(live_buf, buf, ir_buf_bt(program, buf) == static_cast<U8>(BindTime::Dynamic) ? static_cast<U8>(Bt::Dynamic) : static_cast<U8>(Bt::Static));

    IdBitSet* reach_sprite = id_bitset_alloc(program_arena(program));
    IdBitSet* reach_routine = id_bitset_alloc(program_arena(program));
    IdBitSet* reachable = id_bitset_alloc(program_arena(program));
    if (sprite_bits_col(program, reach_sprite) != Status::Ok || routine_bits_col(program, reach_routine) != Status::Ok || stmt_bits_col(program, reachable) != Status::Ok) return Status::Full;
    Status reached = mark_units_from_main(program, reach_sprite, reach_routine, reachable);
    if (reached != Status::Ok) return reached;
    for (U32 pass = 0; pass < bta_sprite_walk(program) + bta_routine_walk(program) + 4u; ++pass) {
        Bool lifted = false;
        for (IrRoutineId r = ir_routine_first(program); !ir_routine_none(r); r = ir_next_routine(program, r)) {
            if (!ir_routine_bits_marked(reach_routine, r)) continue;
            Status st = analyze_division_unit(program, ir_routine_entry(program, r), r, IrSpriteId{}, param_div, slot_div, stmt_div, name_bt, live_buf);
            if (st != Status::Ok) return st;
        }
        for (IrSpriteId s = ir_sprite_first(program); !ir_sprite_none(s); s = ir_next_sprite(program, s)) {
            if (!ir_sprite_bits_marked(reach_sprite, s)) continue;
            Status st = analyze_division_unit(program, ir_sprite_entry(program, s), IrRoutineId{}, s, param_div, slot_div, stmt_div, name_bt, live_buf);
            if (st != Status::Ok) return st;
        }
        for (IrSpriteId s = ir_sprite_first(program); !ir_sprite_none(s); s = ir_next_sprite(program, s)) {
            if (!ir_sprite_bits_marked(reach_sprite, s)) continue;
            analyze_division_unit(program, ir_sprite_entry(program, s), IrRoutineId{}, s, param_div, slot_div, stmt_div, name_bt, live_buf);
            IdBitSet* seen = id_bitset_alloc(program_arena(program));
            IrStmtList* stack = ir_stmt_list_alloc(program_arena(program));
            if (stmt_bits_col(program, seen) != Status::Ok || ir_stmt_list_init(stack, program) != Status::Ok) return Status::Full;
            if (ir_stmt_list_push(stack, ir_sprite_entry(program, s)) != Status::Ok) return Status::Full;
            while (!ir_stmt_list_empty(stack)) {
                IrStmtId pc = ir_stmt_list_pop(stack);
                if (!ir_stmt_live(program, pc) || ir_stmt_bits_marked(seen, pc)) continue;
                ir_stmt_bits_mark(seen, pc);
                U8 op = ir_stmt_op(program, pc);
                if (op == static_cast<U8>(StmtOp::Tail) && ir_sprite_live(program, ir_stmt_c_sprite(program, pc))) {
                    IrSpriteId callee = ir_stmt_c_sprite(program, pc);
                    IrArgId arg = ir_stmt_arg_first(program, pc);
                    IrParamId at = ir_sprite_param_first(program, callee);
                    while (!ir_arg_none(arg) && !ir_param_none(at)) {
                        Bt got = div_atom(program, name_bt, slot_div, ir_arg_atom(program, arg));
                        if (ir_param_bt(program, at) != static_cast<U8>(BindTime::Dynamic)) {
                            if (got == Bt::Dynamic && ir_param_bt(program, at) == static_cast<U8>(BindTime::Static)) return Status::BadArg;
                            if (got == Bt::Dynamic && param_map_get(param_div, at) != static_cast<U8>(BindTime::Dynamic)) {
                                param_map_set(param_div, at, static_cast<U8>(BindTime::Dynamic));
                                lifted = true;
                            }
                        }
                        arg = ir_stmt_arg_next(program, pc, arg);
                        at = ir_sprite_param_next(program, callee, at);
                    }
                } else if (op == static_cast<U8>(StmtOp::Call) && ir_routine_live(program, ir_stmt_c_routine(program, pc))) {
                    IrRoutineId callee = ir_stmt_c_routine(program, pc);
                    IrArgId arg = ir_stmt_arg_first(program, pc);
                    IrParamId at = ir_routine_param_first(program, callee);
                    while (!ir_arg_none(arg) && !ir_param_none(at)) {
                        Bt got = div_atom(program, name_bt, slot_div, ir_arg_atom(program, arg));
                        if (ir_param_bt(program, at) != static_cast<U8>(BindTime::Dynamic)) {
                            if (got == Bt::Dynamic && ir_param_bt(program, at) == static_cast<U8>(BindTime::Static)) return Status::BadArg;
                            if (got == Bt::Dynamic && param_map_get(param_div, at) != static_cast<U8>(BindTime::Dynamic)) {
                                param_map_set(param_div, at, static_cast<U8>(BindTime::Dynamic));
                                lifted = true;
                            }
                        }
                        arg = ir_stmt_arg_next(program, pc, arg);
                        at = ir_routine_param_next(program, callee, at);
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
        }
        for (IrRoutineId r = ir_routine_first(program); !ir_routine_none(r); r = ir_next_routine(program, r)) {
            if (!ir_routine_bits_marked(reach_routine, r)) continue;
            analyze_division_unit(program, ir_routine_entry(program, r), r, IrSpriteId{}, param_div, slot_div, stmt_div, name_bt, live_buf);
            IdBitSet* seen = id_bitset_alloc(program_arena(program));
            IrStmtList* stack = ir_stmt_list_alloc(program_arena(program));
            if (stmt_bits_col(program, seen) != Status::Ok || ir_stmt_list_init(stack, program) != Status::Ok) return Status::Full;
            if (ir_stmt_list_push(stack, ir_routine_entry(program, r)) != Status::Ok) return Status::Full;
            while (!ir_stmt_list_empty(stack)) {
                IrStmtId pc = ir_stmt_list_pop(stack);
                if (!ir_stmt_live(program, pc) || ir_stmt_bits_marked(seen, pc)) continue;
                ir_stmt_bits_mark(seen, pc);
                if (ir_stmt_op(program, pc) == static_cast<U8>(StmtOp::Call) && ir_routine_live(program, ir_stmt_c_routine(program, pc))) {
                    IrRoutineId callee = ir_stmt_c_routine(program, pc);
                    IrArgId arg = ir_stmt_arg_first(program, pc);
                    IrParamId at = ir_routine_param_first(program, callee);
                    while (!ir_arg_none(arg) && !ir_param_none(at)) {
                        Bt got = div_atom(program, name_bt, slot_div, ir_arg_atom(program, arg));
                        if (ir_param_bt(program, at) != static_cast<U8>(BindTime::Dynamic)) {
                            if (got == Bt::Dynamic && ir_param_bt(program, at) == static_cast<U8>(BindTime::Static)) return Status::BadArg;
                            if (got == Bt::Dynamic && param_map_get(param_div, at) != static_cast<U8>(BindTime::Dynamic)) {
                                param_map_set(param_div, at, static_cast<U8>(BindTime::Dynamic));
                                lifted = true;
                            }
                        }
                        arg = ir_stmt_arg_next(program, pc, arg);
                        at = ir_routine_param_next(program, callee, at);
                    }
                }
                U8 op = ir_stmt_op(program, pc);
                if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) {
                    if (ir_stmt_list_push(stack, ir_stmt_b_stmt(program, pc)) != Status::Ok) return Status::Full;
                    if (ir_stmt_list_push(stack, ir_stmt_c_stmt(program, pc)) != Status::Ok) return Status::Full;
                } else if (op == static_cast<U8>(StmtOp::Jmp)) {
                    if (ir_stmt_list_push(stack, ir_stmt_b_stmt(program, pc)) != Status::Ok) return Status::Full;
                } else if (!ir_stmt_none(ir_stmt_next(program, pc))) {
                    if (ir_stmt_list_push(stack, ir_stmt_next(program, pc)) != Status::Ok) return Status::Full;
                }
            }
        }
        if (!lifted) break;
    }
    for (IrSpriteId s = ir_sprite_first(program); !ir_sprite_none(s); s = ir_next_sprite(program, s)) {
        if (!ir_sprite_bits_marked(reach_sprite, s)) continue;
        analyze_division_unit(program, ir_sprite_entry(program, s), IrRoutineId{}, s, param_div, slot_div, stmt_div, name_bt, live_buf);
        BtaJobs jobs{};
        if (bta_jobs_init(program, &jobs) != Status::Ok) return Status::Full;
        if (collect_unit(program, ir_sprite_entry(program, s), &jobs) != Status::Ok) return Status::Full;
        for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[static_cast<U32>(StmtOp::Call)]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[static_cast<U32>(StmtOp::Call)], job_pc)) {
            IrStmtId pc = job_pc;
            IrRoutineId callee = ir_stmt_c_routine(program, pc);
            if (!ir_routine_live(program, callee) || !ir_routine_bits_marked(reach_routine, callee)) continue;
            Bool all_static = true;
            IdMap* saved = id_map_alloc(program_arena(program));
            IdMap* saved_stmt = id_map_alloc(program_arena(program));
            SymCol* saved_name = bta_name_col(program);
            if (saved_name == nullptr) return Status::Full;
            if (param_map_col(program, saved) != Status::Ok || stmt_map_col(program, saved_stmt) != Status::Ok || saved_name == nullptr) return Status::Full;
            for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) stmt_map_set(saved_stmt, stmt, stmt_map_get(stmt_div, stmt));
            name_copy(program, saved_name, name_bt);
            IrArgId arg = ir_stmt_arg_first(program, pc);
            IrParamId at = ir_routine_param_first(program, callee);
            while (!ir_arg_none(arg) && !ir_param_none(at)) {
                param_map_set(saved, at, param_map_get(param_div, at));
                Bt got = div_atom(program, name_bt, slot_div, ir_arg_atom(program, arg));
                if (got != Bt::Static) all_static = false;
                param_map_set(param_div, at, got == Bt::Static ? static_cast<U8>(BindTime::Static) : static_cast<U8>(BindTime::Dynamic));
                arg = ir_stmt_arg_next(program, pc, arg);
                at = ir_routine_param_next(program, callee, at);
            }
            if (all_static) {
                analyze_division_unit(program, ir_routine_entry(program, callee), callee, IrSpriteId{}, param_div, slot_div, stmt_div, name_bt, live_buf);
                Bool ret_static = true;
                BtaJobs callee_jobs{};
                if (bta_jobs_init(program, &callee_jobs) != Status::Ok) return Status::Full;
                if (collect_unit(program, ir_routine_entry(program, callee), &callee_jobs) != Status::Ok) return Status::Full;
                for (IrStmtId ret_pc = ir_stmt_list_first(callee_jobs.ids[static_cast<U32>(StmtOp::Return)]); !ir_stmt_none(ret_pc); ret_pc = ir_stmt_list_next(callee_jobs.ids[static_cast<U32>(StmtOp::Return)], ret_pc)) {
                    if (stmt_map_get(stmt_div, ret_pc) != static_cast<U8>(BindTime::Static)) ret_static = false;
                }
                for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) stmt_map_set(stmt_div, stmt, stmt_map_get(saved_stmt, stmt));
                name_copy(program, name_bt, saved_name);
                if (ret_static) {
                    stmt_map_set(stmt_div, pc, static_cast<U8>(BindTime::Static));
                    ir_or_stmt_flags(program, pc, FlagSpecialize);
                    SymId dst = ir_stmt_dst(program, pc);
                    if (name_known(program, dst)) name_set(program, name_bt, dst, static_cast<U8>(Bt::Static));
                }
            }
            arg = ir_stmt_arg_first(program, pc);
            at = ir_routine_param_first(program, callee);
            while (!ir_arg_none(arg) && !ir_param_none(at)) {
                param_map_set(param_div, at, param_map_get(saved, at));
                arg = ir_stmt_arg_next(program, pc, arg);
                at = ir_routine_param_next(program, callee, at);
            }
        }
    }
    IdMap* slot_bt = id_map_alloc(program_arena(program));
    IdMap* saved_div = id_map_alloc(program_arena(program));
    if (slot_map_col(program, slot_bt) != Status::Ok || stmt_map_col(program, saved_div) != Status::Ok) return Status::Full;
    for (IrSlotId slot = ir_slot_first(program); !ir_slot_none(slot); slot = ir_next_slot(program, slot)) slot_map_set(slot_bt, slot, slot_map_get(slot_div, slot) == static_cast<U8>(BindTime::Static) ? static_cast<U8>(Bt::Static) : static_cast<U8>(Bt::Dynamic));
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) stmt_map_set(saved_div, stmt, stmt_map_get(stmt_div, stmt));
    name_fill(program, name_bt, static_cast<U8>(Bt::Static));
    for (IrSpriteId s = ir_sprite_first(program); !ir_sprite_none(s); s = ir_next_sprite(program, s)) {
        if (!ir_sprite_bits_marked(reach_sprite, s)) continue;
        SymCol* unit_bt = bta_name_col(program);
        if (unit_bt == nullptr) return Status::Full;
        analyze_division_unit(program, ir_sprite_entry(program, s), IrRoutineId{}, s, param_div, slot_div, stmt_div, unit_bt, live_buf);
        BtaJobs jobs{};
        if (bta_jobs_init(program, &jobs) != Status::Ok) return Status::Full;
        if (collect_unit(program, ir_sprite_entry(program, s), &jobs) != Status::Ok) return Status::Full;
        for (IrParamId at = ir_sprite_param_first(program, s); !ir_param_none(at); at = ir_sprite_param_next(program, s, at)) {
            SymId name = ir_param_name(program, at);
            if (name_known(program, name)) name_set(program, name_bt, name, name_get(program, unit_bt, name));
        }
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[k]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[k], job_pc)) {
                SymId dst = ir_stmt_dst(program, job_pc);
                if (name_known(program, dst) && name_get(program, unit_bt, dst) == static_cast<U8>(Bt::Dynamic)) name_set(program, name_bt, dst, static_cast<U8>(Bt::Dynamic));
            }
        }
    }
    for (IrRoutineId r = ir_routine_first(program); !ir_routine_none(r); r = ir_next_routine(program, r)) {
        if (!ir_routine_bits_marked(reach_routine, r)) continue;
        SymCol* unit_bt = bta_name_col(program);
        if (unit_bt == nullptr) return Status::Full;
        analyze_division_unit(program, ir_routine_entry(program, r), r, IrSpriteId{}, param_div, slot_div, stmt_div, unit_bt, live_buf);
        BtaJobs jobs{};
        if (bta_jobs_init(program, &jobs) != Status::Ok) return Status::Full;
        if (collect_unit(program, ir_routine_entry(program, r), &jobs) != Status::Ok) return Status::Full;
        for (IrParamId at = ir_routine_param_first(program, r); !ir_param_none(at); at = ir_routine_param_next(program, r, at)) {
            SymId name = ir_param_name(program, at);
            if (name_known(program, name)) name_set(program, name_bt, name, name_get(program, unit_bt, name));
        }
        for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
            for (IrStmtId job_pc = ir_stmt_list_first(jobs.ids[k]); !ir_stmt_none(job_pc); job_pc = ir_stmt_list_next(jobs.ids[k], job_pc)) {
                SymId dst = ir_stmt_dst(program, job_pc);
                if (name_known(program, dst) && name_get(program, unit_bt, dst) == static_cast<U8>(Bt::Dynamic)) name_set(program, name_bt, dst, static_cast<U8>(Bt::Dynamic));
            }
        }
    }
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) stmt_map_set(stmt_div, stmt, stmt_map_get(saved_div, stmt));
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) {
        if (stmt_map_get(stmt_div, stmt) != static_cast<U8>(BindTime::Static)) continue;
        SymId dst = ir_stmt_dst(program, stmt);
        if (name_known(program, dst) && ir_stmt_op(program, stmt) != static_cast<U8>(StmtOp::Store) && ir_stmt_op(program, stmt) != static_cast<U8>(StmtOp::Label)) name_set(program, name_bt, dst, static_cast<U8>(Bt::Static));
    }
    Status finite = mark_finite_and_dead(program, reachable, name_bt, stmt_div);
    if (finite != Status::Ok) return finite;
    Status growing = mark_growing_params(program, reach_sprite, param_div, name_bt, stmt_div);
    if (growing != Status::Ok) return growing;
    IdBitSet* poly_static = id_bitset_alloc(program_arena(program));
    if (stmt_bits_col(program, poly_static) != Status::Ok) return Status::Full;
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) {
        if (ir_stmt_op(program, stmt) == static_cast<U8>(StmtOp::Call) && stmt_map_get(stmt_div, stmt) == static_cast<U8>(BindTime::Static)) ir_stmt_bits_mark(poly_static, stmt);
    }
    for (IrSpriteId s = ir_sprite_first(program); !ir_sprite_none(s); s = ir_next_sprite(program, s)) {
        if (!ir_sprite_bits_marked(reach_sprite, s)) continue;
        Status st = analyze_division_unit(program, ir_sprite_entry(program, s), IrRoutineId{}, s, param_div, slot_div, stmt_div, name_bt, live_buf);
        if (st != Status::Ok) return st;
    }
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) {
        if (!ir_stmt_bits_marked(poly_static, stmt)) continue;
        stmt_map_set(stmt_div, stmt, static_cast<U8>(BindTime::Static));
        SymId dst = ir_stmt_dst(program, stmt);
        if (name_known(program, dst)) name_set(program, name_bt, dst, static_cast<U8>(Bt::Static));
    }
    for (IrSlotId slot = ir_slot_first(program); !ir_slot_none(slot); slot = ir_next_slot(program, slot)) slot_map_set(slot_bt, slot, slot_map_get(slot_div, slot) == static_cast<U8>(BindTime::Static) ? static_cast<U8>(Bt::Static) : static_cast<U8>(Bt::Dynamic));
    Status cong = congruent_division(program, reachable, name_bt, slot_bt, stmt_div, nullptr);
    if (cong != Status::Ok) return cong;
    stamp_stmt_flags(st, stmt_div);
    stamp_call_flags(program, stmt_div, name_bt);
    cong = congruent_division(program, reachable, name_bt, slot_bt, stmt_div, nullptr);
    if (cong != Status::Ok) return cong;
    stamp_stmt_flags(st, stmt_div);
    stamp_call_flags(program, stmt_div, name_bt);
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) {
        if (ir_stmt_has_flag(program, stmt, DemandStatic) && stmt_map_get(stmt_div, stmt) != static_cast<U8>(BindTime::Static)) return Status::BadArg;
        if (!ir_stmt_has_flag(program, stmt, FlagDynamic)) continue;
        Bool lift = false;
        if (ir_atom_live(program, ir_stmt_a_atom(program, stmt))) {
            U8 aop = ir_atom_op(program, ir_stmt_a_atom(program, stmt));
            if (aop == static_cast<U8>(AtomOp::Int) || aop == static_cast<U8>(AtomOp::Bool) || aop == static_cast<U8>(AtomOp::Float)) lift = true;
        }
        if (ir_atom_live(program, ir_stmt_b_atom(program, stmt))) {
            U8 bop = ir_atom_op(program, ir_stmt_b_atom(program, stmt));
            if (bop == static_cast<U8>(AtomOp::Int) || bop == static_cast<U8>(AtomOp::Bool) || bop == static_cast<U8>(AtomOp::Float)) lift = true;
        }
        if (lift) ir_or_stmt_flags(program, stmt, FlagLift);
    }
    return Status::Ok;
}

Status program_bta(ArcState* st, ParseError* error) noexcept {
    if (st == nullptr) return Status::BadArg;
    return program_bta_tables(st, error);
}

Status program_check(ArcState* st) noexcept { return program_bta(st, nullptr); }

} // namespace pe
