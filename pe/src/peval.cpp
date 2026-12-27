#include "pe/api.hpp"
#include "pe/env.hpp"
#include "pe/bta.hpp"
#include "pe/id.hpp"
#include "pe/num.hpp"
#include "pe/parse.hpp"
#include "pe/peval.hpp"
#include "pe/piece.hpp"
#include "pe/ir_gen.hpp"
#include "pe/sym.hpp"
#include "pe/step.hpp"

namespace pe {

struct SpecKey {
    IrSpriteId sprite;
    U32 hash;
    U32 slot_mask_words;
    IdMap* static_mask;
    IdMap* static_slot;
    IdMap* static_slot_kind;
    U32 extra_count;
    U8* extra_static;
    I64* extra_value;
    U8* extra_kind;
    IrSpriteId residual_sprite;
};

struct AbsLocal {
    SymId name;
    AbsVal val;
};

struct PePoint {
    EnvRoot env_root;
    PieceRoot piece_root;
    PieceAddr frame_base;
    IrClassId frame_class;
    EnvRoot frame_local_root;
};

struct Pe {
    const Program* src;
    Program* dst;
    Arena* arena;
    Env* env;
    PieceTable* store;
    EnvRoot env_root;
    PieceRoot piece_root;
    PieceAddr frame_base;
    EnvRoot frame_local_root;
    PieceAddr* frame_bases;
    IrClassId* frame_classes;
    U32 frame_count;
    U32 frame_cap;
    IrClassId frame_class;
    IrSpriteId sprite;
    IrSpriteId residual_unit;
    IdMap* slot_map;
    IdMap* slot_boot;
    IdMap* slot_boot_kind;
    IdMap* slots;
    AbsLocal* locals;
    U32 local_count;
    U32 local_cap;
    SpecKey* keys;
    U32 key_count;
    U32 key_cap;
    U32 steps;
    U32 tmp_seq;
    IrStmtId emit_head;
    IrStmtId emit_tail;
    IrRoutineId unfold_routine[32];
    U32 unfold_n;
    IrStmtId pred_label;
    IrStmtId cur_label;
    U8 live_dynamic;
    U8 jumped;
    U8 mem_dirty;
    U8 buf_dirty;
    IdMap* buf_desc;
    U32 buf_desc_n;
    PieceAddr* store_atom_addr;
    IrAtomId* store_atom;
    U32 store_atom_n;
    IdMap* residual_label;
    IdMap* param_div;
    IdMap* slot_div;
    IdMap* stmt_div;
    Status status;
    IrStmtId pc;
    U8 mode;
    IrStmtId* trace;
    U32 trace_n;
    U32 trace_cap;
    struct PeKont* kont;
    U32 kont_n;
    U32 kont_cap;
    AbsVal yielded;
    IrStmtId yield_dst;
    IrStmtId yield_next;
    Bool residualize;
    U32 routine_saved_locals;
    IrStmtId routine_saved_head;
    IrStmtId routine_saved_tail;
    U32 routine_saved_stmt;
    U32 routine_saved_arg;
    U32 routine_saved_atom;
    IrStmtId routine_saved_pred;
    IrStmtId routine_saved_cur;
    U8 routine_saved_jumped;
    PePoint routine_saved_point;
    IrRoutineId active_routine;
    struct PePendingUnit* pending_unit;
    U32 pending_unit_n;
    U32 pending_unit_cap;
    U32 pending_unit_head;
    struct PePendingBlock* pending_block;
    U32 pending_block_n;
    U32 pending_block_cap;
    U32 pending_block_head;
    U8* marked_unit;
    IrRoutineId* share_routine;
    U32* share_hash;
    IrAtomId* share_atom;
    U32 share_n;
    U32 share_cap;
};

enum class PeKontOp : U8 { SpriteFinish = 0, RoutineFinish = 1, BranchElse = 2, BranchJoin = 3, TailEmit = 4, FrameEmit = 5, CallFinish = 6, BlockFinish = 7 };

enum class PePendingKind : U8 { Unit = 0, Block = 1 };

struct PePendingUnit {
    IrSpriteId sprite;
    IrSpriteId residual;
    AbsVal* extras;
    U32 extra_n;
    IdMap* slots;
    PePoint point;
    U32 frame_count;
};

struct PePendingBlock {
    IrSpriteId sprite;
    IrSpriteId residual;
    IrStmtId pc;
    IrStmtId patch_stmt;
    U8 patch_side;
    PePoint point;
    IdMap* slot_map;
    IrStmtId emit_head;
    IrStmtId emit_tail;
    IrStmtId pred_label;
    IrStmtId cur_label;
    U32 local_count;
    U8 live_dynamic;
    U8 jumped;
    IdMap* residual_label;
};

struct PeKont {
    U8 op;
    U8 is_br;
    PePoint point;
    IrSpriteId sprite;
    IrSpriteId residual;
    IrSpriteId saved_sprite;
    U32 saved_locals;
    IrSpriteId saved_residual;
    IdMap* saved_map;
    IdMap* label_copy;
    IrStmtId saved_head;
    IrStmtId saved_tail;
    IrStmtId saved_pred;
    IrStmtId then_pc;
    IrStmtId else_pc;
    AbsVal cond;
    AbsVal* extras;
    U32 extra_n;
    SymId dst_name;
    IrStmtId next_pc;
    IrStmtId frame_pc;
    ProgramMark saved_mark;
    U32 saved_share;
    IrStmtId saved_cur;
    U8 saved_jumped;
    U8 saved_mode;
    U8 saved_residualize;
    U8 call_type;
    IrRoutineId routine;
};

static Bool div_static_stmt(const Pe* pe, IrStmtId pc) noexcept {
    if (pe->src != nullptr && ir_stmt_live(pe->src, pc) && stmt_has_flag(ir_stmt_flags(pe->src, pc), FlagGeneralize)) return false;
    if (pe->src != nullptr && ir_stmt_live(pe->src, pc) && stmt_has_flag(ir_stmt_flags(pe->src, pc), FlagStatic)) return true;
    U8 stmt_bt = 0;
    if (id_map_ready(pe->stmt_div)) ir_stmt_map_get(pe->stmt_div, pc, &stmt_bt);
    return id_map_ready(pe->stmt_div) && ir_stmt_live(pe->src, pc) && stmt_bt == static_cast<U8>(BindTime::Static);
}

static Bool pe_label_dynamic_ctrl(Pe* pe, IrStmtId label) noexcept {
    IdBitSet* seen = id_bitset_alloc(pe->arena);
    if (ir_stmt_bits_init(seen, pe->src) != Status::Ok) return true;
    IrStmtId pc = label;
    if (ir_stmt_live(pe->src, pc) && ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::Label)) pc = ir_stmt_next(pe->src, pc);
    while (ir_stmt_live(pe->src, pc) && !ir_stmt_bits_marked(seen, pc)) {
        ir_stmt_bits_mark(seen, pc);
        U8 op = ir_stmt_op(pe->src, pc);
        if (op == static_cast<U8>(StmtOp::Phi) && !stmt_has_flag(ir_stmt_flags(pe->src, pc), FlagGeneralize) && !div_static_stmt(pe, pc)) return true;
        if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) return !div_static_stmt(pe, pc);
        if (op == static_cast<U8>(StmtOp::Halt) || op == static_cast<U8>(StmtOp::Return) || op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame)) return false;
        if (op == static_cast<U8>(StmtOp::Jmp)) {
            pc = ir_stmt_b_stmt(pe->src, pc);
            if (ir_stmt_live(pe->src, pc) && ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::Label)) pc = ir_stmt_next(pe->src, pc);
            continue;
        }
        pc = ir_stmt_next(pe->src, pc);
    }
    return false;
}

static Bool div_static_param(const Pe* pe, IrParamId at) noexcept {
    U8 param_bt = 0;
    if (id_map_ready(pe->param_div)) ir_param_map_get(pe->param_div, at, &param_bt);
    return id_map_ready(pe->param_div) && ir_param_live(pe->src, at) && param_bt == static_cast<U8>(BindTime::Static);
}

static Bool div_static_slot(const Pe* pe, IrSlotId slot) noexcept {
    U8 slot_bt = 0;
    if (id_map_ready(pe->slot_div)) ir_slot_map_get(pe->slot_div, slot, &slot_bt);
    return id_map_ready(pe->slot_div) && ir_slot_live(pe->src, slot) && slot_bt == static_cast<U8>(BindTime::Static);
}

static U32 hash_mix(U32 h, U32 v) noexcept {
    h ^= v + 0x9e3779b9u + (h << 6) + (h >> 2);
    return h;
}

static Bool abs_static(AbsVal v) noexcept { return v.op == static_cast<U8>(AbsOp::StaticInt) || v.op == static_cast<U8>(AbsOp::StaticBool); }

static Bool pe_value_static(AbsVal v) noexcept {
    return abs_static(v) || v.op == static_cast<U8>(AbsOp::Frame);
}

static Bool pe_safety_static(Pe* pe, IrStmtId pc, AbsVal v) noexcept {
    if (!div_static_stmt(pe, pc)) return true;
    if (pe_value_static(v)) return true;
    pe->status = Status::BadArg;
    return false;
}

static AbsVal abs_int(I64 x) noexcept {
    AbsVal v{};
    v.op = static_cast<U8>(AbsOp::StaticInt);
    v.payload = x;
    v.atom = IrAtomId{};
    v.pad[0] = static_cast<U8>(ValKind::Int);
    return v;
}

static AbsVal abs_scalar(I64 x, U8 kind) noexcept {
    AbsVal v = abs_int(x);
    v.pad[0] = kind;
    return v;
}

static AbsVal abs_bool(I64 x) noexcept {
    AbsVal v{};
    v.op = static_cast<U8>(AbsOp::StaticBool);
    v.payload = x ? 1 : 0;
    v.atom = IrAtomId{};
    v.pad[0] = static_cast<U8>(ValKind::Bool);
    return v;
}

static AbsVal abs_dyn(IrAtomId atom) noexcept {
    AbsVal v{};
    v.op = static_cast<U8>(AbsOp::Dynamic);
    v.atom = atom;
    v.payload = 0;
    return v;
}

static AbsVal abs_frame(PieceAddr base, IrAtomId atom) noexcept {
    AbsVal v{};
    v.op = static_cast<U8>(AbsOp::Frame);
    v.atom = atom;
    v.payload = 0;
    v.addr = base;
    return v;
}

static Bool abs_frame_known(AbsVal v) noexcept { return v.op == static_cast<U8>(AbsOp::Frame) && !piece_addr_none(v.addr); }

static Bool pe_map_ready(const IdMap* map) noexcept { return id_map_ready(map); }

static Status pe_fill_stmt_none(const Program* program, IdMap* map) noexcept {
    IrStmtId none{};
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) ir_stmt_map_set(map, stmt, &none);
    return Status::Ok;
}

static Status pe_fill_slot_none(const Program* program, IdMap* map) noexcept {
    IrSlotId none{};
    for (IrSlotId slot = ir_slot_first(program); !ir_slot_none(slot); slot = ir_next_slot(program, slot)) ir_slot_map_set(map, slot, &none);
    return Status::Ok;
}

static Status pe_fill_atom_none(const Program* program, IdMap* map) noexcept {
    IrAtomId none{};
    for (IrAtomId atom = ir_atom_first(program); !ir_atom_none(atom); atom = ir_next_atom(program, atom)) ir_atom_map_set(map, atom, &none);
    return Status::Ok;
}

static Status pe_init_stmt_id_map(const Program* program, IdMap* map) noexcept {
    if (ir_stmt_map_init(map, program, sizeof(IrStmtId)) != Status::Ok) return Status::Full;
    return pe_fill_stmt_none(program, map);
}

static Status pe_init_slot_id_map(const Program* program, IdMap* map) noexcept {
    if (ir_slot_map_init(map, program, sizeof(IrSlotId)) != Status::Ok) return Status::Full;
    return pe_fill_slot_none(program, map);
}

static Status pe_copy_stmt_map(const Program* program, IdMap* dst, const IdMap* src) noexcept {
    if (pe_init_stmt_id_map(program, dst) != Status::Ok) return Status::Full;
    if (!pe_map_ready(src)) return Status::Ok;
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) {
        IrStmtId value{};
        ir_stmt_map_get(src, stmt, &value);
        ir_stmt_map_set(dst, stmt, &value);
    }
    return Status::Ok;
}

static Status pe_copy_slot_abs(const Program* program, IdMap* dst, const IdMap* src) noexcept {
    if (ir_slot_map_init(dst, program, sizeof(AbsVal)) != Status::Ok) return Status::Full;
    if (!pe_map_ready(src)) return Status::Ok;
    for (IrSlotId slot = ir_slot_first(program); !ir_slot_none(slot); slot = ir_next_slot(program, slot)) {
        AbsVal value{};
        ir_slot_map_get(src, slot, &value);
        ir_slot_map_set(dst, slot, &value);
    }
    return Status::Ok;
}

static AbsVal pe_slot_val(const Pe* pe, IrSlotId slot) noexcept {
    AbsVal v = abs_dyn(IrAtomId{});
    if (pe != nullptr && pe_map_ready(pe->slots)) ir_slot_map_get(pe->slots, slot, &v);
    return v;
}
static Void pe_set_slot_val(Pe* pe, IrSlotId slot, AbsVal v) noexcept {
    if (pe != nullptr && pe_map_ready(pe->slots)) ir_slot_map_set(pe->slots, slot, &v);
}
static AbsVal pe_slot_val_from(const IdMap* slots, IrSlotId slot) noexcept {
    AbsVal v = abs_dyn(IrAtomId{});
    if (pe_map_ready(slots)) ir_slot_map_get(slots, slot, &v);
    return v;
}
static IrStmtId pe_mapped_stmt(const IdMap* table, IrStmtId id) noexcept {
    IrStmtId out{};
    if (pe_map_ready(table)) ir_stmt_map_get(table, id, &out);
    return out;
}
static Void pe_map_stmt(IdMap* table, IrStmtId id, IrStmtId value) noexcept {
    if (pe_map_ready(table)) ir_stmt_map_set(table, id, &value);
}
static IrSlotId pe_mapped_slot(const IdMap* table, IrSlotId id) noexcept {
    IrSlotId out{};
    if (pe_map_ready(table)) ir_slot_map_get(table, id, &out);
    return out;
}
static Void pe_map_slot(IdMap* table, IrSlotId id, IrSlotId value) noexcept {
    if (pe_map_ready(table)) ir_slot_map_set(table, id, &value);
}
static PieceAddr pe_buf_desc_at(const Pe* pe, IrBufId buf) noexcept {
    PieceAddr desc{};
    if (pe != nullptr && pe_map_ready(pe->buf_desc)) ir_buf_map_get(pe->buf_desc, buf, &desc);
    return desc;
}
static Void pe_set_buf_desc(Pe* pe, IrBufId buf, PieceAddr desc) noexcept {
    if (pe != nullptr && pe_map_ready(pe->buf_desc)) ir_buf_map_set(pe->buf_desc, buf, &desc);
}

static SymId dst_intern(Program* dst, const Char* text, U32 len) noexcept {
    if (dst == nullptr || program_syms(dst) == nullptr || text == nullptr) return SymId{};
    return sym_intern(program_syms(dst), text, len);
}

static SymId dst_find(const Program* dst, const Char* text, U32 len) noexcept {
    if (dst == nullptr || program_syms(dst) == nullptr || text == nullptr) return SymId{};
    return sym_find(program_syms(dst), text, len);
}

static SymId dst_intern_src(Pe* pe, SymId src_name) noexcept {
    const Program* src = pe->src;
    if (src == nullptr || program_syms(src) == nullptr || sym_none(src_name)) return SymId{};
    if (sym_none(src_name) || sym_len(program_syms(src), src_name) == 0) return SymId{};
    return dst_intern(pe->dst, sym_text(program_syms(src), src_name), sym_len(program_syms(src), src_name));
}

static SymId fresh_tmp(Pe* pe) noexcept {
    Char buf[16];
    buf[0] = '$';
    buf[1] = 'p';
    U32 n = pe->tmp_seq++;
    U32 i = 2;
    Char tmp[12];
    U32 t = 0;
    if (n == 0) tmp[t++] = '0';
    while (n != 0) {
        tmp[t++] = static_cast<Char>('0' + (n % 10u));
        n /= 10u;
    }
    while (t != 0) buf[i++] = tmp[--t];
    return dst_intern(pe->dst, buf, i);
}

static Void chain_append(Pe* pe, IrStmtId stmt) noexcept {
    if (ir_stmt_none(stmt)) return;
    if (ir_stmt_none(pe->emit_head)) pe->emit_head = stmt;
    else ir_set_stmt_next(pe->dst, pe->emit_tail, stmt);
    pe->emit_tail = stmt;
    while (!ir_stmt_none(ir_stmt_next(pe->dst, pe->emit_tail))) pe->emit_tail = ir_stmt_next(pe->dst, pe->emit_tail);
}

static Status pe_push_kont(Pe* pe, PeKont kont) noexcept {
    if (pe->kont_n == pe->kont_cap) {
        U32 cap = pe->kont_cap == 0 ? 8u : pe->kont_cap * 2u;
        PeKont* next = static_cast<PeKont*>(arena_alloc(pe->arena, sizeof(PeKont) * cap, alignof(PeKont)));
        if (next == nullptr) return Status::Full;
        for (U32 i = 0; i < pe->kont_n; ++i) next[i] = pe->kont[i];
        pe->kont = next;
        pe->kont_cap = cap;
    }
    pe->kont[pe->kont_n++] = kont;
    return Status::Ok;
}

static Cell abs_cell(AbsVal v) noexcept;
static AbsVal cell_abs(Cell cell) noexcept;
static Void pe_note_atom(Pe* pe, PieceAddr addr, IrAtomId atom) noexcept;
static IrAtomId pe_atom_at(const Pe* pe, PieceAddr addr) noexcept;
static AbsVal pe_load_slot(Pe* pe, IrSlotId slot, SymId frame_name) noexcept;
static Void pe_store_addr(Pe* pe, PieceAddr addr, AbsVal v) noexcept;
static Void pe_refresh_slots(Pe* pe) noexcept;
static PePoint pe_save_point(Pe* pe) noexcept;
static Void pe_restore_point(Pe* pe, PePoint point) noexcept;
static IrAtomId pe_slot_atom(Pe* pe, IrSlotId src_slot, SymId frame_name) noexcept;
static IrAtomId pe_dst_frame_atom(Pe* pe) noexcept;
static PieceAddr pe_store_end(const Pe* pe) noexcept;

static PieceAddr pe_store_end(const Pe* pe) noexcept { return piece_store_end(pe->store, pe->piece_root); }

static U32 pe_slot_walk(const Program* program) noexcept {
    U32 n = 0;
    for (IrSlotId slot = ir_slot_first(program); !ir_slot_none(slot); slot = ir_next_slot(program, slot)) ++n;
    return n;
}

static AbsVal local_get(Pe* pe, SymId name) noexcept {
    StoreAddr found = env_find(pe->env, pe->env_root, name);
    if (store_addr_none(found)) {
        pe->status = Status::Runtime;
        return abs_int(0);
    }
    PieceAddr addr = piece_addr_store(found);
    Cell cell{};
    if (piece_get(pe->store, pe->piece_root, addr, &cell) != Status::Ok) {
        pe->status = Status::Runtime;
        return abs_int(0);
    }
    AbsVal v = cell_abs(cell);
    if (!abs_static(v)) v.atom = pe_atom_at(pe, addr);
    StoreAddr inst = env_find(pe->env, pe->frame_local_root, name);
    if (!store_addr_none(inst)) return abs_frame(piece_addr_store(inst), v.atom);
    return v;
}

static Void local_set(Pe* pe, SymId name, AbsVal val) noexcept {
    PieceAddr at{};
    EnvRoot next = env_root_none();
    AbsVal stored = val;
    if (val.op == static_cast<U8>(AbsOp::Frame)) {
        if (ir_atom_none(stored.atom)) stored.atom = program_add_local(pe->dst, dst_intern_src(pe, name));
        stored.op = static_cast<U8>(AbsOp::Dynamic);
        if (env_insert(pe->env, pe->frame_local_root, name, store_addr_piece(piece_addr_none(val.addr) ? piece_addr_begin() : val.addr), &next) != Status::Ok) {
            pe->status = Status::Full;
            return;
        }
        pe->frame_local_root = next;
    }
    PieceRoot piece_next{};
    if (piece_push(pe->store, pe->piece_root, abs_cell(stored), &piece_next, &at) != Status::Ok) {
        pe->status = Status::Full;
        return;
    }
    pe->piece_root = piece_next;
    pe_note_atom(pe, at, stored.atom);
    if (env_insert(pe->env, pe->env_root, name, store_addr_piece(at), &next) != Status::Ok) {
        pe->status = Status::Full;
        return;
    }
    pe->env_root = next;
    pe->local_count += 1;
}

static Status pe_bind_sprite_slots(Pe* pe, IrSpriteId sprite) noexcept {
    for (IrSlotId slot = ir_slot_first(pe->src); !ir_slot_none(slot); slot = ir_next_slot(pe->src, slot)) {
        if (ir_slot_sprite(pe->src, slot) != sprite) continue;
        EnvRoot next = env_root_none();
        if (env_insert_slot(pe->env, pe->env_root, slot, store_addr_piece(piece_addr_add(pe->frame_base, ir_slot_offset(pe->src, slot))), &next) != Status::Ok) return Status::Full;
        pe->env_root = next;
    }
    return Status::Ok;
}

static IrAtomId residual_atom(Pe* pe, AbsVal v) noexcept {
    if (v.op == static_cast<U8>(AbsOp::StaticInt)) {
        AtomOp op = type_is_float(v.pad[0]) ? AtomOp::Float : AtomOp::Int;
        IrAtomId atom = program_add_atom(pe->dst, op, v.payload);
        program_set_atom_kind(pe->dst, atom, v.pad[0] == 0 && !type_is_float(v.pad[0]) ? static_cast<U8>(ValKind::Int) : v.pad[0]);
        return atom;
    }
    if (v.op == static_cast<U8>(AbsOp::StaticBool)) return program_add_atom(pe->dst, AtomOp::Bool, v.payload);
    if (!ir_atom_none(v.atom)) return v.atom;
    return program_add_atom(pe->dst, AtomOp::Int, 0);
}

static AbsVal eval_src_atom(Pe* pe, IrAtomId atom) noexcept {
    const Program* src = pe->src;
    if (!ir_atom_live(src, atom)) {
        pe->status = Status::Runtime;
        return abs_int(0);
    }
    U8 op = ir_atom_op(src, atom);
    I64 payload = ir_atom_payload(src, atom);
    if (op == static_cast<U8>(AtomOp::Int) || op == static_cast<U8>(AtomOp::Float)) return abs_scalar(payload, ir_atom_kind(src, atom));
    if (op == static_cast<U8>(AtomOp::Bool)) return abs_bool(payload);
    if (op == static_cast<U8>(AtomOp::Local)) return local_get(pe, ir_atom_name(src, atom));
    if (op == static_cast<U8>(AtomOp::Slot)) {
        IrSlotId slot = ir_atom_slot(src, atom);
        if (!ir_slot_live(src, slot)) {
            pe->status = Status::Runtime;
            return abs_int(0);
        }
        if (ir_slot_sprite(src, slot) != pe->sprite) {
            pe->status = Status::Runtime;
            return abs_int(0);
        }
        return pe_load_slot(pe, slot, ir_atom_frame(src, atom));
    }
    pe->status = Status::Runtime;
    return abs_int(0);
}

static Bool pe_buf_atom(Pe* pe, IrAtomId atom, IrBufId* id) noexcept {
    if (!ir_atom_live(pe->src, atom) || ir_atom_op(pe->src, atom) != static_cast<U8>(AtomOp::Buf)) return false;
    IrBufId buf = ir_atom_buf(pe->src, atom);
    if (!ir_buf_live(pe->src, buf)) return false;
    *id = buf;
    return true;
}

static Status pe_buf_read_desc(Pe* pe, IrBufId buf, PieceAddr* base, I64* len) noexcept {
    if (!ir_buf_live(pe->src, buf)) return Status::Runtime;
    PieceAddr desc = pe_buf_desc_at(pe, buf);
    Cell b{};
    Cell n{};
    if (piece_get(pe->store, pe->piece_root, desc, &b) != Status::Ok) return Status::Runtime;
    if (piece_get(pe->store, pe->piece_root, piece_addr_add(desc, 1u), &n) != Status::Ok) return Status::Runtime;
    if (base != nullptr) {
        if (!piece_cell_addr(b, base)) *base = PieceAddr{};
    }
    *len = n.data;
    return Status::Ok;
}

static Status pe_buf_write_desc(Pe* pe, IrBufId buf, PieceAddr base, I64 len) noexcept {
    if (!ir_buf_live(pe->src, buf)) return Status::Runtime;
    PieceAddr desc = pe_buf_desc_at(pe, buf);
    PieceRoot next{};
    Cell b = piece_addr_none(base) ? Cell{-1, static_cast<U8>(AbsOp::StaticInt)} : piece_addr_cell(base, static_cast<U8>(AbsOp::StaticInt));
    Cell n{len, static_cast<U8>(AbsOp::StaticInt)};
    if (piece_set(pe->store, pe->piece_root, desc, b, &next) != Status::Ok) return Status::Full;
    pe->piece_root = next;
    if (piece_set(pe->store, pe->piece_root, piece_addr_add(desc, 1u), n, &next) != Status::Ok) return Status::Full;
    pe->piece_root = next;
    return Status::Ok;
}

static Status pe_buf_read_born(Pe* pe, IrBufId buf, I64* born) noexcept {
    if (!ir_buf_live(pe->src, buf)) return Status::Runtime;
    Cell v{};
    if (piece_get(pe->store, pe->piece_root, piece_addr_add(pe_buf_desc_at(pe, buf), 2u), &v) != Status::Ok) return Status::Runtime;
    *born = v.data;
    return Status::Ok;
}

static Status pe_buf_write_born(Pe* pe, IrBufId buf, I64 born) noexcept {
    if (!ir_buf_live(pe->src, buf)) return Status::Runtime;
    PieceRoot next{};
    Cell v{born, static_cast<U8>(AbsOp::StaticInt)};
    if (piece_set(pe->store, pe->piece_root, piece_addr_add(pe_buf_desc_at(pe, buf), 2u), v, &next) != Status::Ok) return Status::Full;
    pe->piece_root = next;
    return Status::Ok;
}

static Status pe_buf_push_zeros(Pe* pe, U32 n, PieceAddr* base) noexcept {
    PieceAddr start = pe_store_end(pe);
    for (U32 i = 0; i < n; ++i) {
        PieceAddr at{};
        PieceRoot next{};
        Cell zero{0, static_cast<U8>(AbsOp::StaticInt)};
        if (piece_push(pe->store, pe->piece_root, zero, &next, &at) != Status::Ok || at != piece_addr_add(start, i)) return Status::Full;
        pe->piece_root = next;
    }
    *base = start;
    return Status::Ok;
}

static Status pe_buf_lazy_init(Pe* pe, IrBufId buf) noexcept {
    if (!ir_buf_live(pe->src, buf) || ir_buf_kind(pe->src, buf) != static_cast<U8>(BufKind::Lazy)) return Status::Runtime;
    I64 born = 0;
    PieceAddr base{};
    I64 len = 0;
    if (pe_buf_read_born(pe, buf, &born) != Status::Ok || pe_buf_read_desc(pe, buf, &base, &len) != Status::Ok) return Status::Runtime;
    if (!piece_addr_none(base)) return Status::Ok;
    if (born != 0) return Status::Runtime;
    PieceAddr neu{};
    U32 size = ir_buf_size(pe->src, buf);
    if (pe_buf_push_zeros(pe, size, &neu) != Status::Ok) return Status::Full;
    if (pe_buf_write_desc(pe, buf, neu, static_cast<I64>(size)) != Status::Ok) return Status::Runtime;
    if (pe_buf_write_born(pe, buf, 1) != Status::Ok) return Status::Runtime;
    return Status::Ok;
}

static Status pe_buf_touch(Pe* pe, IrBufId buf) noexcept {
    PieceAddr base{};
    I64 len = 0;
    if (pe_buf_read_desc(pe, buf, &base, &len) != Status::Ok) return Status::Runtime;
    if (!piece_addr_none(base)) return Status::Ok;
    return pe_buf_lazy_init(pe, buf);
}

static Status pe_init_buffers(Pe* pe) noexcept {
    pe->buf_desc_n = 0;
    for (IrBufId walk = ir_buf_first(pe->src); !ir_buf_none(walk); walk = ir_next_buf(pe->src, walk)) pe->buf_desc_n += 1u;
    if (ir_buf_map_init(pe->buf_desc, pe->src, sizeof(PieceAddr)) != Status::Ok) return Status::Full;
    for (IrBufId buf = ir_buf_first(pe->src); !ir_buf_none(buf); buf = ir_next_buf(pe->src, buf)) {
        PieceAddr desc = pe_store_end(pe);
        PieceAddr at{};
        PieceRoot next{};
        Cell unalloc{-1, static_cast<U8>(AbsOp::StaticInt)};
        Cell zero{0, static_cast<U8>(AbsOp::StaticInt)};
        if (piece_push(pe->store, pe->piece_root, unalloc, &next, &at) != Status::Ok || at != desc) return Status::Full;
        pe->piece_root = next;
        if (piece_push(pe->store, pe->piece_root, zero, &next, &at) != Status::Ok || at != piece_addr_add(desc, 1u)) return Status::Full;
        pe->piece_root = next;
        if (piece_push(pe->store, pe->piece_root, zero, &next, &at) != Status::Ok || at != piece_addr_add(desc, 2u)) return Status::Full;
        pe->piece_root = next;
        pe_set_buf_desc(pe, buf, desc);
        if (ir_buf_kind(pe->src, buf) != static_cast<U8>(BufKind::Fixed)) continue;
        PieceAddr neu{};
        U32 size = ir_buf_size(pe->src, buf);
        if (pe_buf_push_zeros(pe, size, &neu) != Status::Ok) return Status::Full;
        if (pe_buf_write_desc(pe, buf, neu, static_cast<I64>(size)) != Status::Ok) return Status::Runtime;
        if (pe_buf_write_born(pe, buf, 1) != Status::Ok) return Status::Runtime;
    }
    return Status::Ok;
}

static Bool pe_buf_index(Pe* pe, IrBufId buf, AbsVal off, PieceAddr* at) noexcept {
    PieceAddr base{};
    I64 len = 0;
    if (!abs_static(off) || off.payload < 0) return false;
    if (pe_buf_touch(pe, buf) != Status::Ok) return false;
    if (pe_buf_read_desc(pe, buf, &base, &len) != Status::Ok) return false;
    if (piece_addr_none(base) || off.payload >= len) return false;
    *at = piece_addr_add(base, static_cast<U32>(off.payload));
    return true;
}

static Cell abs_cell(AbsVal v) noexcept {
    Cell cell{};
    cell.kind = v.op;
    if (v.op == static_cast<U8>(AbsOp::StaticInt) && v.pad[0] != static_cast<U8>(ValKind::Int)) cell.kind = static_cast<U8>(64u + v.pad[0]);
    if (v.op == static_cast<U8>(AbsOp::Frame) || v.pad[0] == static_cast<U8>(ValKind::Addr)) return piece_addr_cell(v.addr, cell.kind);
    cell.data = abs_static(v) ? v.payload : 0;
    return cell;
}

static Void pe_note_atom(Pe* pe, PieceAddr addr, IrAtomId atom) noexcept {
    if (pe == nullptr || piece_addr_none(addr)) return;
    for (U32 i = 0; i < pe->store_atom_n; ++i) {
        if (pe->store_atom_addr[i] == addr) {
            pe->store_atom[i] = atom;
            return;
        }
    }
    U32 cap = pe->store_atom_n + 1u;
    PieceAddr* next_addr = static_cast<PieceAddr*>(arena_alloc(pe->arena, sizeof(PieceAddr) * cap, 4));
    IrAtomId* next_atom = static_cast<IrAtomId*>(arena_alloc(pe->arena, sizeof(IrAtomId) * cap, 4));
    if (next_addr == nullptr || next_atom == nullptr) { pe->status = Status::Full; return; }
    for (U32 i = 0; i < pe->store_atom_n; ++i) {
        next_addr[i] = pe->store_atom_addr[i];
        next_atom[i] = pe->store_atom[i];
    }
    next_addr[pe->store_atom_n] = addr;
    next_atom[pe->store_atom_n] = atom;
    pe->store_atom_addr = next_addr;
    pe->store_atom = next_atom;
    pe->store_atom_n = cap;
}

static IrAtomId pe_atom_at(const Pe* pe, PieceAddr addr) noexcept {
    if (pe == nullptr || pe->store_atom == nullptr || piece_addr_none(addr)) return IrAtomId{};
    for (U32 i = 0; i < pe->store_atom_n; ++i) {
        if (pe->store_atom_addr[i] == addr) return pe->store_atom[i];
    }
    return IrAtomId{};
}

static AbsVal cell_abs(Cell cell) noexcept {
    AbsVal v{};
    if (cell.kind >= 64u) {
        v.op = static_cast<U8>(AbsOp::StaticInt);
        v.pad[0] = static_cast<U8>(cell.kind - 64u);
        v.payload = cell.data;
        return v;
    }
    v.op = cell.kind;
    if (abs_static(v)) v.payload = cell.data;
    else v.atom = IrAtomId{};
    if (v.op == static_cast<U8>(AbsOp::StaticInt)) v.pad[0] = static_cast<U8>(ValKind::Int);
    if (v.op == static_cast<U8>(AbsOp::StaticBool)) v.pad[0] = static_cast<U8>(ValKind::Bool);
    if (cell.kind == static_cast<U8>(ValKind::Addr) || cell.kind == static_cast<U8>(AbsOp::Frame)) piece_cell_addr(cell, &v.addr);
    return v;
}

static Bool pe_slot_addr_on_frame(Pe* pe, IrSlotId slot, SymId frame_name, PieceAddr* addr) noexcept {
    if (!ir_slot_live(pe->src, slot) || ir_slot_sprite(pe->src, slot) != pe->sprite || sym_none(frame_name)) return false;
    AbsVal frame = local_get(pe, frame_name);
    if (pe->status != Status::Ok || !abs_frame_known(frame)) return false;
    for (U32 i = 0; i < pe->frame_count; ++i) {
        if (pe->frame_bases[i] == frame.addr) {
            if (pe->frame_classes[i] != ir_slot_class(pe->src, slot)) return false;
            *addr = piece_addr_add(frame.addr, ir_slot_offset(pe->src, slot));
            return true;
        }
    }
    return false;
}

static Bool pe_frame_instance_known(Pe* pe, SymId frame_name) noexcept {
    if (sym_none(frame_name)) return false;
    AbsVal frame = local_get(pe, frame_name);
    return pe->status == Status::Ok && abs_frame_known(frame);
}

static AbsVal pe_load_slot(Pe* pe, IrSlotId slot, SymId frame_name) noexcept {
    if (!ir_slot_live(pe->src, slot) || ir_slot_sprite(pe->src, slot) != pe->sprite || sym_none(frame_name)) {
        pe->status = Status::Runtime;
        return abs_int(0);
    }
    if (!pe_frame_instance_known(pe, frame_name)) {
        if (pe->status != Status::Ok) return abs_int(0);
        return abs_dyn(pe_slot_atom(pe, slot, frame_name));
    }
    PieceAddr addr{};
    if (!pe_slot_addr_on_frame(pe, slot, frame_name, &addr)) {
        pe->status = Status::Runtime;
        return abs_int(0);
    }
    Cell cell{};
    if (piece_get(pe->store, pe->piece_root, addr, &cell) != Status::Ok) {
        pe->status = Status::Runtime;
        return abs_int(0);
    }
    AbsVal v = cell_abs(cell);
    if (!abs_static(v)) v.atom = pe_atom_at(pe, addr);
    if (!abs_static(v) && ir_atom_none(v.atom)) v.atom = pe_slot_atom(pe, slot, frame_name);
    return v;
}

static Void pe_store_addr(Pe* pe, PieceAddr addr, AbsVal v) noexcept {
    PieceRoot next{};
    if (piece_set(pe->store, pe->piece_root, addr, abs_cell(v), &next) != Status::Ok) {
        pe->status = Status::Full;
        return;
    }
    pe->piece_root = next;
    pe_note_atom(pe, addr, v.atom);
}

static Void pe_store_slot(Pe* pe, IrSlotId slot, SymId frame_name, AbsVal v) noexcept {
    if (!ir_slot_live(pe->src, slot) || ir_slot_sprite(pe->src, slot) != pe->sprite || sym_none(frame_name)) {
        pe->status = Status::Runtime;
        return;
    }
    if (!pe_frame_instance_known(pe, frame_name)) {
        if (pe->status == Status::Ok) pe->mem_dirty = 1;
        return;
    }
    PieceAddr addr{};
    if (!pe_slot_addr_on_frame(pe, slot, frame_name, &addr)) {
        pe->status = Status::Runtime;
        return;
    }
    pe_store_addr(pe, addr, v);
    if (addr == piece_addr_add(pe->frame_base, ir_slot_offset(pe->src, slot))) pe_set_slot_val(pe, slot, v);
}

static PieceAddr pe_slot_addr(Pe* pe, IrSlotId slot) noexcept { return piece_addr_add(pe->frame_base, ir_slot_offset(pe->src, slot)); }

static Bool pe_addr_of(Pe* pe, AbsVal addr, PieceAddr* out) noexcept {
    if (abs_frame_known(addr)) {
        *out = addr.addr;
        return true;
    }
    if (addr.op == static_cast<U8>(AbsOp::StaticInt) && !piece_addr_none(addr.addr)) {
        *out = addr.addr;
        return true;
    }
    if (addr.op == static_cast<U8>(AbsOp::StaticInt) && addr.payload >= 0) {
        Cell cell{addr.payload, static_cast<U8>(ValKind::Addr)};
        return piece_cell_addr(cell, out);
    }
    (void)pe;
    return false;
}

static Status pe_load_addr(Pe* pe, PieceAddr addr, AbsVal* out) noexcept {
    Cell cell{};
    Status st = piece_get(pe->store, pe->piece_root, addr, &cell);
    if (st != Status::Ok) return st;
    *out = cell_abs(cell);
    if (!abs_static(*out)) out->atom = pe_atom_at(pe, addr);
    return Status::Ok;
}

static Void pe_refresh_slots(Pe* pe) noexcept {
    for (IrSlotId slot = ir_slot_first(pe->src); !ir_slot_none(slot); slot = ir_next_slot(pe->src, slot)) {
        if (ir_slot_class(pe->src, slot) != pe->frame_class) {
            pe_set_slot_val(pe, slot, abs_dyn(IrAtomId{}));
            continue;
        }
        Cell cell{};
        PieceAddr addr = pe_slot_addr(pe, slot);
        if (piece_get(pe->store, pe->piece_root, addr, &cell) != Status::Ok) {
            pe->status = Status::Runtime;
            return;
        }
        AbsVal value = cell_abs(cell);
        if (!abs_static(value)) value.atom = pe_atom_at(pe, addr);
        pe_set_slot_val(pe, slot, value);
    }
}

static PePoint pe_save_point(Pe* pe) noexcept {
    PePoint point{pe->env_root, pe->piece_root, pe->frame_base, pe->frame_class, pe->frame_local_root};
    return point;
}

static Void pe_restore_point(Pe* pe, PePoint point) noexcept {
    pe->env_root = point.env_root;
    pe->piece_root = point.piece_root;
    pe->frame_base = point.frame_base;
    pe->frame_class = point.frame_class;
    pe->frame_local_root = point.frame_local_root;
    pe_refresh_slots(pe);
}

static Status pe_grow_frames(Pe* pe, U32 need) noexcept {
    if (need <= pe->frame_cap) return Status::Ok;
    U32 cap = pe->frame_cap == 0 ? 4u : pe->frame_cap;
    while (cap < need) cap *= 2u;
    PieceAddr* next = static_cast<PieceAddr*>(arena_alloc(pe->arena, sizeof(PieceAddr) * cap, 4));
    IrClassId* next_class = static_cast<IrClassId*>(arena_alloc(pe->arena, sizeof(IrClassId) * cap, 4));
    if (next == nullptr || next_class == nullptr) return Status::Full;
    for (U32 i = 0; i < pe->frame_count; ++i) {
        next[i] = pe->frame_bases[i];
        next_class[i] = pe->frame_classes[i];
    }
    pe->frame_bases = next;
    pe->frame_classes = next_class;
    pe->frame_cap = cap;
    return Status::Ok;
}

static Status pe_alloc_frame(Pe* pe, IrClassId cls, PieceAddr* instance) noexcept {
    if (!ir_class_live(pe->src, cls)) return Status::BadArg;
    if (pe_grow_frames(pe, pe->frame_count + 1u) != Status::Ok) return Status::Full;
    PieceAddr base = pe_store_end(pe);
    PieceAddr at{};
    PieceRoot next{};
    if (piece_push(pe->store, pe->piece_root, abs_cell(abs_frame(PieceAddr{}, IrAtomId{})), &next, &at) != Status::Ok || at != base) return Status::Full;
    pe->piece_root = next;
    U32 field = 0;
    for (IrSlotId slot = ir_slot_first(pe->src); !ir_slot_none(slot); slot = ir_next_slot(pe->src, slot)) {
        if (ir_slot_class(pe->src, slot) != cls) continue;
        AbsVal init = abs_int(0);
        if (ir_slot_init_kind(pe->src, slot) == static_cast<U8>(ValKind::Bool)) init = abs_bool(ir_slot_init_data(pe->src, slot));
        else init = abs_scalar(ir_slot_init_data(pe->src, slot), type_kind(ir_slot_type(pe->src, slot)));
        if (piece_push(pe->store, pe->piece_root, abs_cell(init), &next, &at) != Status::Ok || at != piece_addr_add(base, 1u + field)) return Status::Full;
        pe->piece_root = next;
        ++field;
    }
    U32 id = pe->frame_count++;
    pe->frame_bases[id] = base;
    pe->frame_classes[id] = cls;
    *instance = base;
    return Status::Ok;
}

static Void pe_enter_frame(Pe* pe, PieceAddr instance) noexcept {
    for (U32 i = 0; i < pe->frame_count; ++i) {
        if (pe->frame_bases[i] == instance) {
            pe->frame_base = pe->frame_bases[i];
            pe->frame_class = pe->frame_classes[i];
            pe_refresh_slots(pe);
            return;
        }
    }
    pe->status = Status::Runtime;
}

static Void pe_force_all_slots_dynamic(Pe* pe) noexcept {
    for (IrSlotId slot = ir_slot_first(pe->src); !ir_slot_none(slot); slot = ir_next_slot(pe->src, slot)) {
        if (ir_slot_class(pe->src, slot) != pe->frame_class) continue;
        pe_store_addr(pe, pe_slot_addr(pe, slot), abs_dyn(IrAtomId{}));
        pe_set_slot_val(pe, slot, abs_dyn(IrAtomId{}));
    }
}

static Void pe_force_sprite_slots_dynamic(Pe* pe, IrSpriteId sprite) noexcept {
    for (IrSlotId slot = ir_slot_first(pe->src); !ir_slot_none(slot); slot = ir_next_slot(pe->src, slot)) {
        if (ir_slot_sprite(pe->src, slot) != sprite) continue;
        pe_store_addr(pe, pe_slot_addr(pe, slot), abs_dyn(IrAtomId{}));
        pe_set_slot_val(pe, slot, abs_dyn(IrAtomId{}));
    }
}

static IrSlotId pe_dst_slot(Pe* pe, IrSlotId src_slot) noexcept {
    if (!pe_map_ready(pe->slot_map) || !ir_slot_live(pe->src, src_slot)) return src_slot;
    return pe_mapped_slot(pe->slot_map, src_slot);
}

static IrAtomId pe_dst_frame_atom(Pe* pe) noexcept {
    if (!ir_sprite_live(pe->dst, pe->residual_unit) || ir_sprite_param_count(pe->dst, pe->residual_unit) == 0) {
        pe->status = Status::Runtime;
        return program_add_atom(pe->dst, AtomOp::Int, 0);
    }
    SymId name = ir_param_name(pe->dst, ir_sprite_param_begin(pe->dst, pe->residual_unit));
    return program_add_local(pe->dst, name);
}

static IrAtomId pe_slot_atom(Pe* pe, IrSlotId src_slot, SymId frame_name) noexcept {
    IrSlotId slot = pe_dst_slot(pe, src_slot);
    if (ir_slot_none(slot)) {
        pe->status = Status::Runtime;
        return program_add_atom(pe->dst, AtomOp::Int, 0);
    }
    IrAtomId atom = program_add_atom(pe->dst, AtomOp::Slot, 0);
    ir_set_atom_slot(pe->dst, atom, slot);
    program_set_atom_frame(pe->dst, atom, dst_intern_src(pe, frame_name));
    return atom;
}

static AbsVal force_dyn(Pe* pe, AbsVal v) noexcept {
    if (!abs_static(v)) return v;
    IrAtomId atom = residual_atom(pe, v);
    if (ir_stmt_live(pe->src, pe->pc) && stmt_has_flag(ir_stmt_flags(pe->src, pe->pc), FlagLift)) {
        SymId tmp = fresh_tmp(pe);
        IrStmtId st = program_add_stmt(pe->dst, StmtOp::Let);
        ir_set_stmt_dst(pe->dst, st, tmp);
        ir_set_stmt_type(pe->dst, st, v.op == static_cast<U8>(AbsOp::StaticBool) ? static_cast<U8>(Type::Bool) : (v.pad[0] == 0 ? static_cast<U8>(Type::Int) : v.pad[0]));
        ir_set_stmt_a_atom(pe->dst, st, atom);
        chain_append(pe, st);
        atom = program_add_local(pe->dst, tmp);
    }
    return abs_dyn(atom);
}

static Void pe_sprite_step(Pe* pe, IrStmtId pc);
static Void specialize_linear_stmt(Pe* pe, IrStmtId pc) noexcept;
static Status pe_drive(Pe* pe) noexcept;
static IrSpriteId pe_begin_sprite(Pe* pe, IrSpriteId sprite, const AbsVal* extras, U32 extra_n);
static IrSpriteId pe_reserve_sprite(Pe* pe, IrSpriteId sprite, const AbsVal* extras, U32 extra_n);
static Status pe_start_pending(Pe* pe) noexcept;
static Void pe_begin_routine(Pe* pe, IrRoutineId routine, const AbsVal* args, U32 argc);
static Void pe_routine_step(Pe* pe) noexcept;
static Void pe_apply_kont(Pe* pe) noexcept;
static Status pe_enqueue_block(Pe* pe, IrStmtId pc, IrStmtId patch_stmt, U8 patch_side) noexcept;

static U32 key_hash(const Program* src, IrSpriteId sprite, const IdMap* slots, const AbsVal* extras, U32 extra_n) noexcept {
    SymId sprite_name = ir_sprite_name(src, sprite);
    U32 h = 2166136261u;
    if (program_syms(src) != nullptr && !sym_none(sprite_name)) {
        const Char* text = sym_text(program_syms(src), sprite_name);
        U32 n = sym_len(program_syms(src), sprite_name);
        for (U32 i = 0; i < n; ++i) h = hash_mix(h, static_cast<U8>(text[i]));
    }
    for (IrSlotId slot = ir_slot_first(src); !ir_slot_none(slot); slot = ir_next_slot(src, slot)) {
        AbsVal value{};
        if (pe_map_ready(slots)) ir_slot_map_get(slots, slot, &value);
        h = hash_mix(h, value.op);
        if (abs_static(value)) {
            h = hash_mix(h, static_cast<U32>(value.payload));
            h = hash_mix(h, static_cast<U32>(value.payload >> 32));
        }
    }
    for (U32 i = 0; i < extra_n; ++i) {
        h = hash_mix(h, extras[i].op);
        if (pe_value_static(extras[i])) h = hash_mix(h, static_cast<U32>(extras[i].payload));
    }
    return h;
}

static Bool key_eq(Pe* pe, const SpecKey* key, IrSpriteId sprite, const AbsVal* extras, U32 extra_n) noexcept {
    if (key->sprite != sprite || key->extra_count != extra_n) return false;
    for (IrSlotId slot = ir_slot_first(pe->src); !ir_slot_none(slot); slot = ir_next_slot(pe->src, slot)) {
        AbsVal value = pe_slot_val(pe, slot);
        U32 mask = 0;
        I64 saved = 0;
        U8 kind = 0;
        ir_slot_map_get(key->static_mask, slot, &mask);
        ir_slot_map_get(key->static_slot, slot, &saved);
        ir_slot_map_get(key->static_slot_kind, slot, &kind);
        Bool now_static = abs_static(value);
        Bool was_static = mask != 0;
        if (now_static != was_static) return false;
        if (now_static && (saved != value.payload || kind != value.op)) return false;
    }
    for (U32 i = 0; i < extra_n; ++i) {
        Bool now_static = pe_value_static(extras[i]);
        Bool was_static = key->extra_static[i] != 0;
        if (now_static != was_static) return false;
        if (now_static && key->extra_value[i] != extras[i].payload) return false;
    }
    return true;
}

static U32 find_key(Pe* pe, IrSpriteId sprite, const AbsVal* extras, U32 extra_n) noexcept {
    U32 h = key_hash(pe->src, sprite, pe->slots, extras, extra_n);
    for (U32 i = 0; i < pe->key_count; ++i) {
        if (pe->keys[i].hash == h && key_eq(pe, &pe->keys[i], sprite, extras, extra_n)) return i;
    }
    return pe->key_count;
}

static Status add_key(Pe* pe, IrSpriteId sprite, const AbsVal* extras, U32 extra_n, IrSpriteId residual_sprite) noexcept {
    if (pe->key_count == pe->key_cap) {
        U32 cap = pe->key_cap == 0 ? 8u : pe->key_cap * 2u;
        SpecKey* next = static_cast<SpecKey*>(arena_alloc(pe->arena, sizeof(SpecKey) * cap, alignof(SpecKey)));
        if (next == nullptr) return Status::Full;
        for (U32 i = 0; i < pe->key_count; ++i) next[i] = pe->keys[i];
        pe->keys = next;
        pe->key_cap = cap;
    }
    SpecKey* key = &pe->keys[pe->key_count++];
    key->sprite = sprite;
    key->hash = key_hash(pe->src, sprite, pe->slots, extras, extra_n);
    key->slot_mask_words = pe_slot_walk(pe->src);
    key->static_mask = id_map_alloc(pe->arena);
    key->static_slot = id_map_alloc(pe->arena);
    key->static_slot_kind = id_map_alloc(pe->arena);
    if (key->static_mask == nullptr || key->static_slot == nullptr || key->static_slot_kind == nullptr) return Status::Full;
    if (ir_slot_map_init(key->static_mask, pe->src, sizeof(U32)) != Status::Ok) return Status::Full;
    if (ir_slot_map_init(key->static_slot, pe->src, sizeof(I64)) != Status::Ok) return Status::Full;
    if (ir_slot_map_init(key->static_slot_kind, pe->src, 1) != Status::Ok) return Status::Full;
    key->extra_count = extra_n;
    key->extra_static = static_cast<U8*>(arena_alloc(pe->arena, extra_n + 1u, 1));
    key->extra_value = static_cast<I64*>(arena_alloc(pe->arena, sizeof(I64) * (extra_n + 1u), 8));
    key->extra_kind = static_cast<U8*>(arena_alloc(pe->arena, extra_n + 1u, 1));
    if (!pe_map_ready(key->static_mask) || key->extra_static == nullptr) return Status::Full;
    for (IrSlotId slot = ir_slot_first(pe->src); !ir_slot_none(slot); slot = ir_next_slot(pe->src, slot)) {
        AbsVal value = pe_slot_val(pe, slot);
        U32 mask = abs_static(value) ? 1u : 0u;
        ir_slot_map_set(key->static_mask, slot, &mask);
        ir_slot_map_set(key->static_slot, slot, &value.payload);
        ir_slot_map_set(key->static_slot_kind, slot, &value.op);
    }
    for (U32 i = 0; i < extra_n; ++i) {
        key->extra_static[i] = pe_value_static(extras[i]) ? 1 : 0;
        key->extra_value[i] = extras[i].payload;
        key->extra_kind[i] = extras[i].op;
    }
    key->residual_sprite = residual_sprite;
    return Status::Ok;
}

static SymId sprite_name_for(Pe* pe, IrSpriteId src_sprite, U32 index) noexcept {
    if (index == 0 && src_sprite == ir_main_sprite(pe->src)) return dst_intern(pe->dst, "main", 4);
    Char buf[64];
    SymId src_name = ir_sprite_name(pe->src, src_sprite);
    const Char* base = program_syms(pe->src) == nullptr ? "" : sym_text(program_syms(pe->src), src_name);
    U32 src_len = program_syms(pe->src) == nullptr ? 0 : sym_len(program_syms(pe->src), src_name);
    U32 n = 0;
    while (n < src_len && n + 8u < sizeof(buf)) {
        buf[n] = base[n];
        ++n;
    }
    buf[n++] = '$';
    U32 v = index;
    Char tmp[12];
    U32 t = 0;
    if (v == 0) tmp[t++] = '0';
    while (v != 0) {
        tmp[t++] = static_cast<Char>('0' + (v % 10u));
        v /= 10u;
    }
    while (t != 0) buf[n++] = tmp[--t];
    return dst_intern(pe->dst, buf, n);
}

static Void emit_store_static_slots(Pe* pe) noexcept {
    for (IrSlotId slot = ir_slot_first(pe->src); !ir_slot_none(slot); slot = ir_next_slot(pe->src, slot)) {
        if (ir_slot_sprite(pe->src, slot) != pe->sprite) continue;
        AbsVal value = pe_slot_val(pe, slot);
        if (!abs_static(value)) continue;
        IrStmtId st = program_add_stmt(pe->dst, StmtOp::Store);
        IrSlotId dst_slot = pe_dst_slot(pe, slot);
        if (ir_slot_none(dst_slot)) continue;
        ir_set_stmt_slot(pe->dst, st, dst_slot);
        ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, value));
        ir_set_stmt_b_atom(pe->dst, st, pe_dst_frame_atom(pe));
        chain_append(pe, st);
    }
}

static Void copy_slots_to_residual(Pe* pe) noexcept {
    program_mark_slots_indexed(pe->dst);
    for (IrSlotId slot = ir_slot_first(pe->src); !ir_slot_none(slot); slot = ir_next_slot(pe->src, slot)) {
        SymId sprite_name = dst_intern_src(pe, ir_sprite_name(pe->src, ir_slot_sprite(pe->src, slot)));
        SymId var_name = dst_intern_src(pe, ir_slot_name(pe->src, slot));
        IrSpriteId sprite = program_find_sprite(pe->dst, sprite_name);
        if (ir_sprite_none(sprite)) {
            // Residual sprites are renamed; keep original owner sprite as a dummy owner for printing.
            sprite = ir_sprite_first(pe->dst);
        }
        program_add_slot(pe->dst, sprite, var_name);
        (void)sprite_name;
    }
}

static Void copy_routine(Pe* pe, IrRoutineId routine);

static AbsVal* pe_copy_abs(Pe* pe, const AbsVal* src, U32 n) noexcept {
    AbsVal* out = static_cast<AbsVal*>(arena_alloc(pe->arena, sizeof(AbsVal) * (n + 1u), alignof(AbsVal)));
    if (out == nullptr) return nullptr;
    for (U32 i = 0; i < n; ++i) out[i] = src[i];
    return out;
}

static Status pe_grow_pending_unit(Pe* pe) noexcept {
    if (pe->pending_unit_n < pe->pending_unit_cap) return Status::Ok;
    U32 cap = pe->pending_unit_cap == 0 ? 8u : pe->pending_unit_cap * 2u;
    PePendingUnit* next = static_cast<PePendingUnit*>(arena_alloc(pe->arena, sizeof(PePendingUnit) * cap, alignof(PePendingUnit)));
    if (next == nullptr) return Status::Full;
    for (U32 i = 0; i < pe->pending_unit_n; ++i) next[i] = pe->pending_unit[i];
    pe->pending_unit = next;
    pe->pending_unit_cap = cap;
    return Status::Ok;
}

static Status pe_grow_pending_block(Pe* pe) noexcept {
    if (pe->pending_block_n < pe->pending_block_cap) return Status::Ok;
    U32 cap = pe->pending_block_cap == 0 ? 8u : pe->pending_block_cap * 2u;
    PePendingBlock* next = static_cast<PePendingBlock*>(arena_alloc(pe->arena, sizeof(PePendingBlock) * cap, alignof(PePendingBlock)));
    if (next == nullptr) return Status::Full;
    for (U32 i = 0; i < pe->pending_block_n; ++i) next[i] = pe->pending_block[i];
    pe->pending_block = next;
    pe->pending_block_cap = cap;
    return Status::Ok;
}

static Status pe_enqueue_unit(Pe* pe, IrSpriteId sprite, IrSpriteId residual, const AbsVal* extras, U32 extra_n) noexcept {
    if (pe_grow_pending_unit(pe) != Status::Ok) return Status::Full;
    PePendingUnit* item = &pe->pending_unit[pe->pending_unit_n++];
    item->sprite = sprite;
    item->residual = residual;
    item->extras = pe_copy_abs(pe, extras, extra_n);
    item->extra_n = extra_n;
    item->point = pe_save_point(pe);
    item->frame_count = pe->frame_count;
    if (item->extras == nullptr) return Status::Full;
    item->slots = id_map_alloc(pe->arena);
    if (item->slots == nullptr || pe_copy_slot_abs(pe->src, item->slots, pe->slots) != Status::Ok) return Status::Full;
    return Status::Ok;
}

static Status pe_enqueue_block(Pe* pe, IrStmtId pc, IrStmtId patch_stmt, U8 patch_side) noexcept {
    if (pe_grow_pending_block(pe) != Status::Ok) return Status::Full;
    PePendingBlock* item = &pe->pending_block[pe->pending_block_n++];
    item->sprite = pe->sprite;
    item->residual = pe->residual_unit;
    item->pc = pc;
    item->patch_stmt = patch_stmt;
    item->patch_side = patch_side;
    item->point = pe_save_point(pe);
    item->slot_map = pe->slot_map;
    item->emit_head = IrStmtId{};
    item->emit_tail = IrStmtId{};
    item->pred_label = pe->pred_label;
    item->cur_label = pe->cur_label;
    item->local_count = pe->local_count;
    item->live_dynamic = pe->live_dynamic;
    item->jumped = pe->jumped;
    item->residual_label = pe->residual_label;
    return Status::Ok;
}

static IrSpriteId pe_reserve_sprite(Pe* pe, IrSpriteId sprite, const AbsVal* extras, U32 extra_n) {
    U32 found = find_key(pe, sprite, extras, extra_n);
    if (found < pe->key_count) return pe->keys[found].residual_sprite;
    U32 index = 0;
    for (U32 i = 0; i < pe->key_count; ++i) {
        if (pe->keys[i].sprite == sprite) ++index;
    }
    SymId original = dst_intern_src(pe, ir_sprite_name(pe->src, sprite));
    SymId name = original;
    if (ir_sprite_none(ir_sprite_first(pe->dst))) name = dst_intern(pe->dst, "main", 4);
    else if (!ir_sprite_none(program_find_sprite(pe->dst, original)) || !ir_routine_none(program_find_routine(pe->dst, original))) {
        U32 suffix = index;
        do {
            name = sprite_name_for(pe, sprite, suffix++);
        } while (!ir_sprite_none(program_find_sprite(pe->dst, name)) || !ir_routine_none(program_find_routine(pe->dst, name)));
    }
    IrSpriteId residual = program_add_sprite(pe->dst, name);
    ir_set_sprite_origin(pe->dst, residual, sprite);
    ir_set_sprite_class(pe->dst, residual, program_find_class(pe->dst, dst_intern_src(pe, ir_class_name(pe->src, ir_sprite_class(pe->src, sprite)))));
    SymId owner_name = ir_sprite_name(pe->dst, residual);
    IdMap* slot_map = id_map_alloc(pe->arena);
    if (pe_init_slot_id_map(pe->src, slot_map) != Status::Ok) {
        pe->status = Status::Full;
        return IrSpriteId{};
    }
    for (IrSlotId slot = ir_slot_first(pe->src); !ir_slot_none(slot); slot = ir_next_slot(pe->src, slot)) {
        if (ir_slot_sprite(pe->src, slot) != sprite) continue;
        IrSlotId dst_slot = program_add_slot(pe->dst, residual, dst_intern_src(pe, ir_slot_name(pe->src, slot)));
        if (ir_slot_none(dst_slot)) {
            pe->status = Status::Full;
            return IrSpriteId{};
        }
        ir_set_slot_owner_name(pe->dst, dst_slot, owner_name);
        I64 boot = 0;
        U8 boot_kind = static_cast<U8>(ValKind::Int);
        if (pe_map_ready(pe->slot_boot)) ir_slot_map_get(pe->slot_boot, slot, &boot);
        if (pe_map_ready(pe->slot_boot_kind)) ir_slot_map_get(pe->slot_boot_kind, slot, &boot_kind);
        ir_set_slot_init_data(pe->dst, dst_slot, boot);
        ir_set_slot_init_kind(pe->dst, dst_slot, boot_kind);
        ir_set_slot_type(pe->dst, dst_slot, ir_slot_type(pe->src, slot));
        pe_map_slot(slot_map, slot, dst_slot);
    }
    for (IrParamId param = ir_sprite_param_first(pe->src, sprite); !ir_param_none(param); param = ir_sprite_param_next(pe->src, sprite, param)) {
        SymId pname = dst_intern_src(pe, ir_param_name(pe->src, param));
        IrParamId added = program_add_param(pe->dst, pname);
        ir_set_param_type(pe->dst, added, ir_param_type(pe->src, param));
        if (ir_param_type(pe->src, param) == static_cast<U8>(Type::Frame)) {
            ir_set_param_class(pe->dst, added, program_find_class(pe->dst, dst_intern_src(pe, ir_class_name(pe->src, ir_param_class(pe->src, param)))));
        }
        ir_set_sprite_param_count(pe->dst, residual, ir_sprite_param_count(pe->dst, residual) + 1u);
    }
    if (residual != ir_sprite_first(pe->dst) && pe->sprite == sprite) {
        U32 slot_ord = 0;
        for (IrSlotId slot = ir_slot_first(pe->src); !ir_slot_none(slot); slot = ir_next_slot(pe->src, slot)) {
            if (ir_slot_sprite(pe->src, slot) != sprite) continue;
            Char buf[16];
            buf[0] = '$';
            buf[1] = 'v';
            U32 n = slot_ord++;
            U32 p = 2;
            Char tmp[12];
            U32 t = 0;
            if (n == 0) tmp[t++] = '0';
            while (n != 0) {
                tmp[t++] = static_cast<Char>('0' + (n % 10u));
                n /= 10u;
            }
            while (t != 0) buf[p++] = tmp[--t];
            SymId pname = dst_intern(pe->dst, buf, p);
            IrParamId added = program_add_param(pe->dst, pname);
            ir_set_param_type(pe->dst, added, ir_slot_type(pe->src, slot));
            ir_set_sprite_param_count(pe->dst, residual, ir_sprite_param_count(pe->dst, residual) + 1u);
        }
    }
    if (add_key(pe, sprite, extras, extra_n, residual) != Status::Ok) {
        pe->status = Status::Full;
        return IrSpriteId{};
    }
    if (pe_enqueue_unit(pe, sprite, residual, extras, extra_n) != Status::Ok) {
        pe->status = Status::Full;
        return IrSpriteId{};
    }
    (void)slot_map;
    return residual;
}

static IrSpriteId pe_begin_sprite(Pe* pe, IrSpriteId sprite, const AbsVal* extras, U32 extra_n) {
    U32 found = find_key(pe, sprite, extras, extra_n);
    IrSpriteId residual = found < pe->key_count ? pe->keys[found].residual_sprite : pe_reserve_sprite(pe, sprite, extras, extra_n);
    if (ir_sprite_none(residual) || pe->status != Status::Ok) return IrSpriteId{};
    if (found >= pe->key_count) {
        // Newly reserved units start from the pending queue.
        return residual;
    }
    if (!ir_stmt_none(ir_sprite_entry(pe->dst, residual))) return residual;

    PeKont finish{};
    finish.op = static_cast<U8>(PeKontOp::SpriteFinish);
    finish.point = pe_save_point(pe);
    finish.saved_sprite = pe->sprite;
    finish.saved_locals = pe->local_count;
    finish.saved_map = pe->slot_map;
    finish.saved_residual = pe->residual_unit;
    finish.saved_head = pe->emit_head;
    finish.saved_tail = pe->emit_tail;
    finish.label_copy = pe->residual_label;
    pe->sprite = sprite;
    pe->env_root = env_root_none();
    pe->frame_local_root = env_root_none();
    pe->local_count = 0;
    if (pe_init_slot_id_map(pe->src, pe->slot_map) != Status::Ok) {
        pe->status = Status::Full;
        pe_restore_point(pe, finish.point);
        pe->sprite = finish.saved_sprite;
        pe->local_count = finish.saved_locals;
        return IrSpriteId{};
    }
    if (pe_bind_sprite_slots(pe, sprite) != Status::Ok) {
        pe->status = Status::Full;
        pe_restore_point(pe, finish.point);
        pe->sprite = finish.saved_sprite;
        pe->local_count = finish.saved_locals;
        return IrSpriteId{};
    }

    Bool initial_main = residual == ir_sprite_first(pe->dst) && sprite == ir_main_sprite(pe->src);
    pe->residual_unit = residual;
    for (IrSlotId slot = ir_slot_first(pe->src); !ir_slot_none(slot); slot = ir_next_slot(pe->src, slot)) {
        if (ir_slot_sprite(pe->src, slot) != sprite) continue;
        SymId var_name = dst_intern_src(pe, ir_slot_name(pe->src, slot));
        for (IrSlotId dst_slot = ir_slot_first(pe->dst); !ir_slot_none(dst_slot); dst_slot = ir_next_slot(pe->dst, dst_slot)) {
            if (ir_slot_sprite(pe->dst, dst_slot) == residual && ir_slot_name(pe->dst, dst_slot) == var_name) {
                pe_map_slot(pe->slot_map, slot, dst_slot);
                break;
            }
        }
    }
    U32 extra_i = 0;
    for (IrParamId param = ir_sprite_param_first(pe->src, sprite); !ir_param_none(param) && extra_i < extra_n; param = ir_sprite_param_next(pe->src, sprite, param)) {
        SymId pname = dst_intern_src(pe, ir_param_name(pe->src, param));
        if (extras[extra_i].op == static_cast<U8>(AbsOp::Frame)) {
            IrAtomId atom = program_add_local(pe->dst, pname);
            local_set(pe, ir_param_name(pe->src, param), abs_frame(extras[extra_i].addr, atom));
        } else if (div_static_param(pe, param) && abs_static(extras[extra_i])) local_set(pe, ir_param_name(pe->src, param), extras[extra_i]);
        else {
            IrAtomId atom = program_add_local(pe->dst, pname);
            local_set(pe, ir_param_name(pe->src, param), abs_dyn(atom));
        }
        extra_i += 1;
    }
    Bool pass_slots = !initial_main && ir_sprite_param_count(pe->dst, residual) > extra_n;
    if (pass_slots) {
        U32 slot_ord = 0;
        for (IrSlotId slot = ir_slot_first(pe->src); !ir_slot_none(slot); slot = ir_next_slot(pe->src, slot)) {
            if (ir_slot_sprite(pe->src, slot) != sprite) continue;
            Char buf[16];
            buf[0] = '$';
            buf[1] = 'v';
            U32 n = slot_ord++;
            U32 p = 2;
            Char tmp[12];
            U32 t = 0;
            if (n == 0) tmp[t++] = '0';
            while (n != 0) {
                tmp[t++] = static_cast<Char>('0' + (n % 10u));
                n /= 10u;
            }
            while (t != 0) buf[p++] = tmp[--t];
            SymId pname = dst_find(pe->dst, buf, p);
            IrAtomId atom = program_add_local(pe->dst, pname);
            local_set(pe, pname, abs_dyn(atom));
        }
    }

    pe->emit_head = IrStmtId{};
    pe->emit_tail = IrStmtId{};
    if (pass_slots) {
        U32 slot_ord = 0;
        for (IrSlotId slot = ir_slot_first(pe->src); !ir_slot_none(slot); slot = ir_next_slot(pe->src, slot)) {
            if (ir_slot_sprite(pe->src, slot) != sprite) continue;
            Char buf[16];
            buf[0] = '$';
            buf[1] = 'v';
            U32 n = slot_ord++;
            U32 p = 2;
            Char tmp[12];
            U32 t = 0;
            if (n == 0) tmp[t++] = '0';
            while (n != 0) {
                tmp[t++] = static_cast<Char>('0' + (n % 10u));
                n /= 10u;
            }
            while (t != 0) buf[p++] = tmp[--t];
            SymId pname = dst_find(pe->dst, buf, p);
            SymId frame_name = ir_param_name(pe->src, ir_sprite_param_begin(pe->src, sprite));
            pe_store_slot(pe, slot, frame_name, local_get(pe, pname));
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Store);
            ir_set_stmt_slot(pe->dst, st, pe_mapped_slot(pe->slot_map, slot));
            ir_set_stmt_a_atom(pe->dst, st, program_add_local(pe->dst, pname));
            ir_set_stmt_b_atom(pe->dst, st, pe_dst_frame_atom(pe));
            chain_append(pe, st);
        }
    }
    emit_store_static_slots(pe);
    pe->pred_label = IrStmtId{};
    pe->cur_label = IrStmtId{};
    pe->jumped = 0;
    IdMap* saved_labels = pe->residual_label;
    IdMap* label_copy = id_map_alloc(pe->arena);
    if (label_copy == nullptr || pe_copy_stmt_map(pe->src, label_copy, saved_labels) != Status::Ok) {
        pe->status = Status::Full;
        return IrSpriteId{};
    }
    for (U32 i = 0; i < extra_n; ++i) {
        if (!abs_static(extras[i]) && extras[i].op != static_cast<U8>(AbsOp::Frame)) pe->live_dynamic = 1;
    }
    if (pe_map_ready(pe->residual_label)) pe_fill_stmt_none(pe->src, pe->residual_label);
    finish.residual = residual;
    finish.sprite = sprite;
    finish.label_copy = label_copy;
    if (pe_push_kont(pe, finish) != Status::Ok) {
        pe->status = Status::Full;
        return IrSpriteId{};
    }
    pe->mode = 0;
    pe->pc = ir_sprite_entry(pe->src, sprite);
    return residual;
}

static AbsVal emit_residual_call(Pe* pe, IrRoutineId routine, const AbsVal* args, U32 argc) noexcept {
    IrAtomId* atoms = static_cast<IrAtomId*>(arena_alloc(pe->arena, sizeof(IrAtomId) * (argc + 1u), 4));
    if (atoms == nullptr) {
        pe->status = Status::Full;
        return abs_dyn(IrAtomId{});
    }
    U32 hash = 2166136261u;
    SymId routine_name = ir_routine_name(pe->src, routine);
    if (program_syms(pe->src) != nullptr && !sym_none(routine_name)) {
        const Char* text = sym_text(program_syms(pe->src), routine_name);
        U32 n = sym_len(program_syms(pe->src), routine_name);
        for (U32 i = 0; i < n; ++i) hash = hash_mix(hash, static_cast<U8>(text[i]));
    }
    for (U32 a = 0; a < argc; ++a) {
        atoms[a] = residual_atom(pe, force_dyn(pe, args[a]));
        hash = hash_mix(hash, args[a].op);
        hash = hash_mix(hash, static_cast<U32>(args[a].payload));
        hash = hash_mix(hash, ir_atom_op(pe->dst, args[a].atom));
        hash = hash_mix(hash, static_cast<U32>(ir_atom_payload(pe->dst, args[a].atom)));
        hash = hash_mix(hash, ir_atom_op(pe->dst, atoms[a]));
        hash = hash_mix(hash, static_cast<U32>(ir_atom_payload(pe->dst, atoms[a])));
    }
    Bool touches_mem = false;
    IdBitSet* seen = id_bitset_alloc(pe->arena);
    IrStmtList* stack = ir_stmt_list_alloc(pe->arena);
    if (ir_stmt_bits_init(seen, pe->src) != Status::Ok || ir_stmt_list_init(stack, pe->src) != Status::Ok) {
        pe->status = Status::Full;
        return abs_dyn(IrAtomId{});
    }
    if (ir_routine_live(pe->src, routine) && ir_stmt_list_push(stack, ir_routine_entry(pe->src, routine)) != Status::Ok) {
        pe->status = Status::Full;
        return abs_dyn(IrAtomId{});
    }
    while (!ir_stmt_list_empty(stack)) {
        IrStmtId pc = ir_stmt_list_pop(stack);
        if (!ir_stmt_live(pe->src, pc) || ir_stmt_bits_marked(seen, pc)) continue;
        ir_stmt_bits_mark(seen, pc);
        U8 op = ir_stmt_op(pe->src, pc);
        if (op == static_cast<U8>(StmtOp::Load) || op == static_cast<U8>(StmtOp::Store) || op == static_cast<U8>(StmtOp::AddrStore) || op == static_cast<U8>(StmtOp::Alloc) || op == static_cast<U8>(StmtOp::Frame) || op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufFree) || op == static_cast<U8>(StmtOp::BufRealloc) || op == static_cast<U8>(StmtOp::Call)) touches_mem = true;
        if (op == static_cast<U8>(StmtOp::Jmp) && ir_stmt_live(pe->src, ir_stmt_b_stmt(pe->src, pc))) {
            if (ir_stmt_list_push(stack, ir_stmt_b_stmt(pe->src, pc)) != Status::Ok) {
                pe->status = Status::Full;
                return abs_dyn(IrAtomId{});
            }
        } else if (op == static_cast<U8>(StmtOp::Br) || op == static_cast<U8>(StmtOp::If)) {
            if (ir_stmt_live(pe->src, ir_stmt_b_stmt(pe->src, pc)) && ir_stmt_list_push(stack, ir_stmt_b_stmt(pe->src, pc)) != Status::Ok) {
                pe->status = Status::Full;
                return abs_dyn(IrAtomId{});
            }
            if (ir_stmt_live(pe->src, ir_stmt_c_stmt(pe->src, pc)) && ir_stmt_list_push(stack, ir_stmt_c_stmt(pe->src, pc)) != Status::Ok) {
                pe->status = Status::Full;
                return abs_dyn(IrAtomId{});
            }
        } else if (!ir_stmt_none(ir_stmt_next(pe->src, pc))) {
            if (ir_stmt_list_push(stack, ir_stmt_next(pe->src, pc)) != Status::Ok) {
                pe->status = Status::Full;
                return abs_dyn(IrAtomId{});
            }
        }
    }
    if (!touches_mem) {
        for (U32 i = 0; i < pe->share_n; ++i) {
            if (pe->share_routine[i] == routine && pe->share_hash[i] == hash) {
                pe->live_dynamic = 1;
                return abs_dyn(pe->share_atom[i]);
            }
        }
    }
    IrStmtId st = program_add_stmt(pe->dst, StmtOp::Call);
    SymId tmp = fresh_tmp(pe);
    ir_set_stmt_dst(pe->dst, st, tmp);
    ir_set_stmt_c_routine(pe->dst, st, routine);
    ir_set_stmt_type(pe->dst, st, ir_routine_result(pe->src, routine));
    for (U32 a = 0; a < argc; ++a) program_add_arg(pe->dst, atoms[a]);
    ir_set_stmt_arg_count(pe->dst, st, argc);
    chain_append(pe, st);
    IrAtomId atom = program_add_local(pe->dst, tmp);
    if (pe->share_n == pe->share_cap) {
        U32 cap = pe->share_cap == 0 ? 8u : pe->share_cap * 2u;
        IrRoutineId* routines = static_cast<IrRoutineId*>(arena_alloc(pe->arena, sizeof(IrRoutineId) * cap, 4));
        U32* hashes = static_cast<U32*>(arena_alloc(pe->arena, sizeof(U32) * cap, 4));
        IrAtomId* shared = static_cast<IrAtomId*>(arena_alloc(pe->arena, sizeof(IrAtomId) * cap, 4));
        if (routines == nullptr || hashes == nullptr || shared == nullptr) {
            pe->status = Status::Full;
            return abs_dyn(atom);
        }
        for (U32 i = 0; i < pe->share_n; ++i) {
            routines[i] = pe->share_routine[i];
            hashes[i] = pe->share_hash[i];
            shared[i] = pe->share_atom[i];
        }
        pe->share_routine = routines;
        pe->share_hash = hashes;
        pe->share_atom = shared;
        pe->share_cap = cap;
    }
    if (!touches_mem) {
        pe->share_routine[pe->share_n] = routine;
        pe->share_hash[pe->share_n] = hash;
        pe->share_atom[pe->share_n] = atom;
        pe->share_n += 1;
    }
    pe->live_dynamic = 1;
    return abs_dyn(atom);
}

static Void pe_begin_routine(Pe* pe, IrRoutineId routine, const AbsVal* args, U32 argc) {
    if (ir_stmt_live(pe->src, pe->pc) && stmt_has_flag(ir_stmt_flags(pe->src, pe->pc), FlagResidualCall)) {
        pe->yielded = emit_residual_call(pe, routine, args, argc);
        return;
    }
    for (U32 i = 0; i < pe->unfold_n; ++i) {
        if (pe->unfold_routine[i] == routine) {
            pe->yielded = emit_residual_call(pe, routine, args, argc);
            return;
        }
    }
    if (pe->unfold_n >= 32) {
        pe->yielded = emit_residual_call(pe, routine, args, argc);
        return;
    }
    pe->unfold_routine[pe->unfold_n++] = routine;

    PeKont finish{};
    finish.op = static_cast<U8>(PeKontOp::RoutineFinish);
    finish.point = pe_save_point(pe);
    finish.saved_locals = pe->local_count;
    finish.saved_head = pe->emit_head;
    finish.saved_tail = pe->emit_tail;
    finish.saved_mark = program_mark(pe->dst);
    finish.saved_share = pe->share_n;
    finish.saved_pred = pe->pred_label;
    finish.saved_cur = pe->cur_label;
    finish.saved_jumped = pe->jumped;
    finish.saved_mode = pe->mode;
    finish.saved_residualize = pe->residualize ? 1 : 0;
    finish.routine = routine;
    finish.extras = const_cast<AbsVal*>(args);
    finish.extra_n = argc;
    pe->env_root = env_root_none();
    pe->local_count = 0;
    pe->pred_label = IrStmtId{};
    pe->cur_label = IrStmtId{};
    pe->jumped = 0;
    pe->residualize = false;
    pe->active_routine = routine;
    U32 arg_i = 0;
    for (IrParamId param = ir_routine_param_first(pe->src, routine); !ir_param_none(param) && arg_i < argc; param = ir_routine_param_next(pe->src, routine, param)) {
        local_set(pe, ir_param_name(pe->src, param), args[arg_i]);
        arg_i += 1;
    }
    if (pe_push_kont(pe, finish) != Status::Ok) {
        pe->status = Status::Full;
        return;
    }
    pe->mode = 1;
    pe->pc = ir_routine_entry(pe->src, routine);
}

static Void pe_routine_step(Pe* pe) noexcept {
    IrStmtId pc = pe->pc;
    if (ir_stmt_none(pc) || pe->status != Status::Ok) return;
    U8 op = ir_stmt_op(pe->src, pc);
    if (op == static_cast<U8>(StmtOp::Return)) {
        pe->yielded = eval_src_atom(pe, ir_stmt_a_atom(pe->src, pc));
        if (!pe_safety_static(pe, pc, pe->yielded)) {
            pe->pc = IrStmtId{};
            return;
        }
        pe->pc = IrStmtId{};
        return;
    }
    if (op == static_cast<U8>(StmtOp::Label)) {
        if (!pe->jumped) pe->pred_label = pe->cur_label;
        pe->jumped = 0;
        pe->cur_label = pc;
        pe->pc = ir_stmt_next(pe->src, pc);
        return;
    }
    if (op == static_cast<U8>(StmtOp::Jmp)) {
        pe->pred_label = pe->cur_label;
        pe->jumped = 1;
        pe->pc = ir_stmt_b_stmt(pe->src, pc);
        return;
    }
    if (op == static_cast<U8>(StmtOp::Br)) {
        AbsVal cond = eval_src_atom(pe, ir_stmt_a_atom(pe->src, pc));
        if (div_static_stmt(pe, pc) && !pe_safety_static(pe, pc, cond)) {
            pe->pc = IrStmtId{};
            return;
        }
        if (div_static_stmt(pe, pc) && abs_static(cond)) {
            pe->pred_label = pe->cur_label;
            pe->jumped = 1;
            pe->pc = cond.payload != 0 ? ir_stmt_b_stmt(pe->src, pc) : ir_stmt_c_stmt(pe->src, pc);
            return;
        }
        pe->residualize = true;
        pe->pc = IrStmtId{};
        return;
    }
    if (op == static_cast<U8>(StmtOp::Phi)) {
        AbsVal chosen = abs_int(0);
        Bool found = false;
        for (IrArgId at = ir_stmt_arg_first(pe->src, pc); !ir_arg_none(at); at = ir_stmt_arg_next(pe->src, pc, at)) {
            if (ir_arg_pred(pe->src, at) == pe->pred_label) {
                chosen = eval_src_atom(pe, ir_arg_atom(pe->src, at));
                found = true;
                break;
            }
        }
        if (!found) {
            pe->status = Status::Runtime;
            pe->pc = IrStmtId{};
            return;
        }
        if (!pe_safety_static(pe, pc, chosen)) {
            pe->pc = IrStmtId{};
            return;
        }
        local_set(pe, ir_stmt_dst(pe->src, pc), chosen);
        if (!div_static_stmt(pe, pc)) {
            pe->residualize = true;
            pe->pc = IrStmtId{};
            return;
        }
        pe->pc = ir_stmt_next(pe->src, pc);
        return;
    }
    if (op == static_cast<U8>(StmtOp::If)) {
        AbsVal cond = eval_src_atom(pe, ir_stmt_a_atom(pe->src, pc));
        if (div_static_stmt(pe, pc) && !pe_safety_static(pe, pc, cond)) {
            pe->pc = IrStmtId{};
            return;
        }
        if (div_static_stmt(pe, pc) && abs_static(cond)) {
            pe->pc = cond.payload != 0 ? ir_stmt_b_stmt(pe->src, pc) : ir_stmt_c_stmt(pe->src, pc);
            return;
        }
        pe->residualize = true;
        pe->pc = IrStmtId{};
        return;
    }
    specialize_linear_stmt(pe, pc);
    if (pe->pc == pc) pe->pc = ir_stmt_next(pe->src, pc);
}

static Void specialize_linear_stmt(Pe* pe, IrStmtId pc) noexcept {
    U8 op = ir_stmt_op(pe->src, pc);
    if (op == static_cast<U8>(StmtOp::Let)) {
        AbsVal v = eval_src_atom(pe, ir_stmt_a_atom(pe->src, pc));
        if (!pe_safety_static(pe, pc, v)) return;
        local_set(pe, ir_stmt_dst(pe->src, pc), v);
        if (!div_static_stmt(pe, pc)) {
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Let);
            ir_set_stmt_dst(pe->dst, st, dst_intern_src(pe, ir_stmt_dst(pe->src, pc)));
            ir_set_stmt_type(pe->dst, st, ir_stmt_type(pe->src, pc));
            if (ir_stmt_type(pe->src, pc) == static_cast<U8>(Type::Frame)) ir_set_stmt_c_class(pe->dst, st, program_find_class(pe->dst, dst_intern_src(pe, ir_class_name(pe->src, ir_stmt_c_class(pe->src, pc)))));
            ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, v));
            chain_append(pe, st);
        }
        return;
    }
    if (stmt_is_cast(op)) {
        AbsVal a = eval_src_atom(pe, ir_stmt_a_atom(pe->src, pc));
        if (div_static_stmt(pe, pc)) {
            if (!abs_static(a)) { pe->status = Status::BadArg; return; }
            Value av{a.payload, a.pad[0]};
            Value rv{};
            if (!num_convert(av, ir_stmt_type(pe->src, pc), &rv)) { pe->status = Status::Type; return; }
            local_set(pe, ir_stmt_dst(pe->src, pc), rv.kind == static_cast<U8>(ValKind::Bool) ? abs_bool(rv.data) : abs_scalar(rv.data, rv.kind));
            return;
        }
        IrStmtId st = program_add_stmt(pe->dst, StmtOp::Cast);
        SymId dst_name = dst_intern_src(pe, ir_stmt_dst(pe->src, pc));
        ir_set_stmt_dst(pe->dst, st, dst_name);
        ir_set_stmt_type(pe->dst, st, ir_stmt_type(pe->src, pc));
        ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, a)));
        chain_append(pe, st);
        local_set(pe, ir_stmt_dst(pe->src, pc), abs_dyn(program_add_local(pe->dst, dst_name)));
        return;
    }
    if (stmt_is_sizeof(op)) {
        I64 size = static_cast<I64>(ir_stmt_c_size(pe->src, pc));
        if (!ir_atom_none(ir_stmt_a_atom(pe->src, pc))) {
            AbsVal a = eval_src_atom(pe, ir_stmt_a_atom(pe->src, pc));
            size = static_cast<I64>(type_size(a.pad[0]));
            if (!div_static_stmt(pe, pc) && !abs_static(a)) {
                IrStmtId st = program_add_stmt(pe->dst, StmtOp::Sizeof);
                SymId dst_name = dst_intern_src(pe, ir_stmt_dst(pe->src, pc));
                ir_set_stmt_dst(pe->dst, st, dst_name);
                ir_set_stmt_type(pe->dst, st, static_cast<U8>(Type::Int));
                ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, a)));
                ir_set_stmt_c_size(pe->dst, st, ir_stmt_c_size(pe->src, pc));
                chain_append(pe, st);
                local_set(pe, ir_stmt_dst(pe->src, pc), abs_dyn(program_add_local(pe->dst, dst_name)));
                return;
            }
        }
        local_set(pe, ir_stmt_dst(pe->src, pc), abs_int(size));
        if (!div_static_stmt(pe, pc)) {
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Let);
            ir_set_stmt_dst(pe->dst, st, dst_intern_src(pe, ir_stmt_dst(pe->src, pc)));
            ir_set_stmt_type(pe->dst, st, static_cast<U8>(Type::Int));
            ir_set_stmt_a_atom(pe->dst, st, program_add_atom(pe->dst, AtomOp::Int, size));
            chain_append(pe, st);
        }
        return;
    }
    if (stmt_is_comma(op)) {
        AbsVal a = eval_src_atom(pe, ir_stmt_a_atom(pe->src, pc));
        AbsVal b = eval_src_atom(pe, ir_stmt_b_atom(pe->src, pc));
        if (div_static_stmt(pe, pc)) {
            local_set(pe, ir_stmt_dst(pe->src, pc), b);
            return;
        }
        IrStmtId st = program_add_stmt(pe->dst, StmtOp::Comma);
        SymId dst_name = dst_intern_src(pe, ir_stmt_dst(pe->src, pc));
        ir_set_stmt_dst(pe->dst, st, dst_name);
        ir_set_stmt_type(pe->dst, st, ir_stmt_type(pe->src, pc));
        ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, a)));
        ir_set_stmt_b_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, b)));
        chain_append(pe, st);
        local_set(pe, ir_stmt_dst(pe->src, pc), abs_dyn(program_add_local(pe->dst, dst_name)));
        return;
    }
    if (stmt_is_unary(op)) {
        AbsVal a = eval_src_atom(pe, ir_stmt_a_atom(pe->src, pc));
        if (div_static_stmt(pe, pc)) {
            if (!abs_static(a)) { pe->status = Status::BadArg; return; }
            Value av{a.payload, a.pad[0]};
            Value rv = num_unary(av, op);
            local_set(pe, ir_stmt_dst(pe->src, pc), rv.kind == static_cast<U8>(ValKind::Bool) ? abs_bool(rv.data) : abs_scalar(rv.data, rv.kind));
            return;
        }
        IrStmtId st = program_add_stmt(pe->dst, static_cast<StmtOp>(op));
        SymId dst_name = dst_intern_src(pe, ir_stmt_dst(pe->src, pc));
        ir_set_stmt_dst(pe->dst, st, dst_name);
        ir_set_stmt_type(pe->dst, st, ir_stmt_type(pe->src, pc));
        ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, a)));
        chain_append(pe, st);
        local_set(pe, ir_stmt_dst(pe->src, pc), abs_dyn(program_add_local(pe->dst, dst_name)));
        return;
    }
    if (op == static_cast<U8>(StmtOp::Select)) {
        AbsVal cond = eval_src_atom(pe, ir_stmt_a_atom(pe->src, pc));
        AbsVal yes = eval_src_atom(pe, ir_stmt_b_atom(pe->src, pc));
        AbsVal no = eval_src_atom(pe, ir_stmt_c_atom(pe->src, pc));
        if (div_static_stmt(pe, pc) && abs_static(cond)) {
            local_set(pe, ir_stmt_dst(pe->src, pc), cond.payload != 0 ? yes : no);
            return;
        }
        IrStmtId st = program_add_stmt(pe->dst, StmtOp::Select);
        SymId dst_name = dst_intern_src(pe, ir_stmt_dst(pe->src, pc));
        ir_set_stmt_dst(pe->dst, st, dst_name);
        ir_set_stmt_type(pe->dst, st, ir_stmt_type(pe->src, pc));
        ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, cond)));
        ir_set_stmt_b_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, yes)));
        ir_set_stmt_c_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, no)));
        chain_append(pe, st);
        local_set(pe, ir_stmt_dst(pe->src, pc), abs_dyn(program_add_local(pe->dst, dst_name)));
        return;
    }
    if (stmt_is_bin(op)) {
        AbsVal a = eval_src_atom(pe, ir_stmt_a_atom(pe->src, pc));
        AbsVal b = eval_src_atom(pe, ir_stmt_b_atom(pe->src, pc));
        if (div_static_stmt(pe, pc)) {
            if (!abs_static(a) || !abs_static(b)) {
                pe->status = Status::BadArg;
                return;
            }
            Value av{a.payload, a.pad[0]};
            Value bv{b.payload, b.pad[0]};
            if (!num_bin_ok(av, bv, op)) { pe->status = Status::Runtime; return; }
            Value rv = num_bin(av, bv, op);
            AbsVal r = rv.kind == static_cast<U8>(ValKind::Bool) ? abs_bool(rv.data) : abs_scalar(rv.data, rv.kind);
            local_set(pe, ir_stmt_dst(pe->src, pc), r);
            return;
        }
        IrStmtId st = program_add_stmt(pe->dst, static_cast<StmtOp>(op));
        SymId dst_name = dst_intern_src(pe, ir_stmt_dst(pe->src, pc));
        ir_set_stmt_dst(pe->dst, st, dst_name);
        ir_set_stmt_type(pe->dst, st, ir_stmt_type(pe->src, pc));
        ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, a)));
        ir_set_stmt_b_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, b)));
        chain_append(pe, st);
        IrAtomId atom = program_add_local(pe->dst, dst_name);
        local_set(pe, ir_stmt_dst(pe->src, pc), abs_dyn(atom));
        return;
    }
    if (op == static_cast<U8>(StmtOp::Store)) {
        AbsVal v = eval_src_atom(pe, ir_stmt_a_atom(pe->src, pc));
        IrSlotId slot = ir_stmt_slot(pe->src, pc);
        if (ir_slot_sprite(pe->src, slot) != pe->sprite) {
            pe->status = Status::Runtime;
            return;
        }
        SymId frame_name = SymId{};
        if (ir_atom_live(pe->src, ir_stmt_b_atom(pe->src, pc)) && ir_atom_op(pe->src, ir_stmt_b_atom(pe->src, pc)) == static_cast<U8>(AtomOp::Local)) {
            frame_name = ir_atom_name(pe->src, ir_stmt_b_atom(pe->src, pc));
        }
        if (!pe_safety_static(pe, pc, v)) return;
        pe_store_slot(pe, slot, frame_name, v);
        if (!div_static_stmt(pe, pc) || !abs_static(v)) pe->mem_dirty = 1;
        IrStmtId st = program_add_stmt(pe->dst, StmtOp::Store);
        ir_set_stmt_slot(pe->dst, st, pe_dst_slot(pe, slot));
        ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, v)));
        ir_set_stmt_b_atom(pe->dst, st, sym_none(frame_name) ? pe_dst_frame_atom(pe) : program_add_local(pe->dst, dst_intern_src(pe, frame_name)));
        chain_append(pe, st);
        return;
    }
    if (op == static_cast<U8>(StmtOp::Alloc)) {
        PieceAddr instance{};
        if (pe_alloc_frame(pe, ir_stmt_c_class(pe->src, pc), &instance) != Status::Ok) {
            pe->status = Status::Full;
            return;
        }
        IrStmtId st = program_add_stmt(pe->dst, StmtOp::Alloc);
        SymId dst_name = dst_intern_src(pe, ir_stmt_dst(pe->src, pc));
        ir_set_stmt_dst(pe->dst, st, dst_name);
        ir_set_stmt_type(pe->dst, st, static_cast<U8>(Type::Frame));
        ir_set_stmt_c_class(pe->dst, st, program_find_class(pe->dst, dst_intern_src(pe, ir_class_name(pe->src, ir_stmt_c_class(pe->src, pc)))));
        chain_append(pe, st);
        IrAtomId atom = program_add_local(pe->dst, dst_name);
        local_set(pe, ir_stmt_dst(pe->src, pc), abs_frame(instance, atom));
        return;
    }
    if (op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufRealloc)) {
        AbsVal size = eval_src_atom(pe, ir_stmt_a_atom(pe->src, pc));
        IrBufId buf = ir_stmt_c_buf(pe->src, pc);
        PieceAddr base{};
        I64 len = 0;
        Bool sized = abs_static(size) && size.payload >= 0;
        if (op == static_cast<U8>(StmtOp::BufRealloc)) pe_buf_touch(pe, buf);
        if (sized && pe_buf_read_desc(pe, buf, &base, &len) == Status::Ok) {
            Bool realloc_op = op == static_cast<U8>(StmtOp::BufRealloc);
            if ((!realloc_op && piece_addr_none(base)) || (realloc_op && !piece_addr_none(base))) {
                PieceAddr neu{};
                if (pe_buf_push_zeros(pe, static_cast<U32>(size.payload), &neu) != Status::Ok) {
                    pe->status = Status::Full;
                    return;
                }
                if (realloc_op) {
                    U32 keep = static_cast<U32>(len) < static_cast<U32>(size.payload) ? static_cast<U32>(len) : static_cast<U32>(size.payload);
                    for (U32 c = 0; c < keep; ++c) {
                        AbsVal cell{};
                        if (pe_load_addr(pe, piece_addr_add(base, c), &cell) != Status::Ok) {
                            pe->status = Status::Runtime;
                            return;
                        }
                        pe_store_addr(pe, piece_addr_add(neu, c), cell);
                    }
                }
                if (pe_buf_write_desc(pe, buf, neu, size.payload) != Status::Ok || pe_buf_write_born(pe, buf, 1) != Status::Ok) {
                    pe->status = Status::Runtime;
                    return;
                }
                if (div_static_stmt(pe, pc)) return;
            } else if (div_static_stmt(pe, pc)) {
                pe->status = Status::Runtime;
                return;
            }
        } else if (div_static_stmt(pe, pc)) {
            pe->status = Status::Runtime;
            return;
        }
        pe->buf_dirty = 1;
        IrStmtId st = program_add_stmt(pe->dst, static_cast<StmtOp>(op));
        ir_set_stmt_c_buf(pe->dst, st, buf);
        ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, size)));
        chain_append(pe, st);
        pe->live_dynamic = 1;
        return;
    }
    if (op == static_cast<U8>(StmtOp::BufFree)) {
        IrBufId buf = ir_stmt_c_buf(pe->src, pc);
        PieceAddr base{};
        I64 len = 0;
        pe_buf_touch(pe, buf);
        if (pe_buf_read_desc(pe, buf, &base, &len) == Status::Ok && !piece_addr_none(base)) {
            if (pe_buf_write_desc(pe, buf, PieceAddr{}, 0) != Status::Ok) {
                pe->status = Status::Runtime;
                return;
            }
            if (div_static_stmt(pe, pc)) return;
        } else if (div_static_stmt(pe, pc)) {
            pe->status = Status::Runtime;
            return;
        }
        pe->buf_dirty = 1;
        IrStmtId st = program_add_stmt(pe->dst, StmtOp::BufFree);
        ir_set_stmt_c_buf(pe->dst, st, buf);
        chain_append(pe, st);
        pe->live_dynamic = 1;
        return;
    }
    if (op == static_cast<U8>(StmtOp::Load)) {
        IrBufId buf{};
        AbsVal off = eval_src_atom(pe, ir_stmt_b_atom(pe->src, pc));
        if (pe_buf_atom(pe, ir_stmt_a_atom(pe->src, pc), &buf)) {
            PieceAddr at{};
            if (div_static_stmt(pe, pc) && !pe->buf_dirty) {
                if (!pe_buf_index(pe, buf, off, &at)) {
                    pe->status = Status::Runtime;
                    return;
                }
                AbsVal loaded{};
                if (pe_load_addr(pe, at, &loaded) == Status::Ok && abs_static(loaded)) {
                    Value in{loaded.payload, loaded.pad[0]};
                    Value typed{};
                    if (!num_cast(in, ir_stmt_type(pe->src, pc), &typed)) {
                        pe->status = Status::Type;
                        return;
                    }
                    local_set(pe, ir_stmt_dst(pe->src, pc), abs_scalar(typed.data, typed.kind));
                    return;
                }
            }
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Load);
            SymId dst_name = dst_intern_src(pe, ir_stmt_dst(pe->src, pc));
            ir_set_stmt_dst(pe->dst, st, dst_name);
            ir_set_stmt_type(pe->dst, st, ir_stmt_type(pe->src, pc));
            IrAtomId buf_atom = program_add_atom(pe->dst, AtomOp::Buf, 0);
            ir_set_atom_buf(pe->dst, buf_atom, buf);
            ir_set_stmt_a_atom(pe->dst, st, buf_atom);
            ir_set_stmt_b_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, off)));
            chain_append(pe, st);
            IrAtomId atom = program_add_local(pe->dst, dst_name);
            local_set(pe, ir_stmt_dst(pe->src, pc), abs_dyn(atom));
            pe->live_dynamic = 1;
            return;
        }
        AbsVal addr = eval_src_atom(pe, ir_stmt_a_atom(pe->src, pc));
        PieceAddr base{};
        if (div_static_stmt(pe, pc) && !pe->mem_dirty && pe_addr_of(pe, addr, &base) && abs_static(off) && off.payload >= 0) {
            if (off.payload > 0xffffffffll) {
                pe->status = Status::Runtime;
                return;
            }
            AbsVal loaded{};
            if (pe_load_addr(pe, piece_addr_add(base, static_cast<U32>(off.payload)), &loaded) == Status::Ok && abs_static(loaded)) {
                Value in{loaded.payload, loaded.pad[0]};
                Value typed{};
                if (!num_cast(in, ir_stmt_type(pe->src, pc), &typed)) {
                    pe->status = Status::Type;
                    return;
                }
                local_set(pe, ir_stmt_dst(pe->src, pc), abs_scalar(typed.data, typed.kind));
                return;
            }
        }
        IrStmtId st = program_add_stmt(pe->dst, StmtOp::Load);
        SymId dst_name = dst_intern_src(pe, ir_stmt_dst(pe->src, pc));
        ir_set_stmt_dst(pe->dst, st, dst_name);
        ir_set_stmt_type(pe->dst, st, ir_stmt_type(pe->src, pc));
        ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, addr)));
        ir_set_stmt_b_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, off)));
        chain_append(pe, st);
        IrAtomId atom = program_add_local(pe->dst, dst_name);
        local_set(pe, ir_stmt_dst(pe->src, pc), abs_dyn(atom));
        pe->live_dynamic = 1;
        return;
    }
    if (op == static_cast<U8>(StmtOp::AddrStore)) {
        IrBufId buf{};
        AbsVal off = eval_src_atom(pe, ir_stmt_b_atom(pe->src, pc));
        AbsVal v = eval_src_atom(pe, ir_stmt_c_atom(pe->src, pc));
        if (pe_buf_atom(pe, ir_stmt_a_atom(pe->src, pc), &buf)) {
            PieceAddr at{};
            Bool known = pe_buf_index(pe, buf, off, &at);
            if (div_static_stmt(pe, pc) && !known) {
                pe->status = Status::Runtime;
                return;
            }
            if (known) pe_store_addr(pe, at, v);
            if (div_static_stmt(pe, pc) && known && abs_static(v)) return;
            pe->buf_dirty = 1;
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::AddrStore);
            IrAtomId buf_atom = program_add_atom(pe->dst, AtomOp::Buf, 0);
            ir_set_atom_buf(pe->dst, buf_atom, buf);
            ir_set_stmt_a_atom(pe->dst, st, buf_atom);
            ir_set_stmt_b_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, off)));
            ir_set_stmt_c_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, v)));
            chain_append(pe, st);
            pe->live_dynamic = 1;
            return;
        }
        AbsVal addr = eval_src_atom(pe, ir_stmt_a_atom(pe->src, pc));
        PieceAddr base{};
        Bool known = pe_addr_of(pe, addr, &base) && abs_static(off) && off.payload >= 0;
        if (known && off.payload > 0xffffffffll) {
            pe->status = Status::Runtime;
            return;
        }
        if (known) pe_store_addr(pe, piece_addr_add(base, static_cast<U32>(off.payload)), v);
        if (div_static_stmt(pe, pc) && known && abs_static(v)) return;
        pe->mem_dirty = 1;
        IrStmtId st = program_add_stmt(pe->dst, StmtOp::AddrStore);
        ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, addr)));
        ir_set_stmt_b_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, off)));
        ir_set_stmt_c_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, v)));
        chain_append(pe, st);
        pe->live_dynamic = 1;
        return;
    }
    if (op == static_cast<U8>(StmtOp::Call)) {
        IrRoutineId routine = ir_stmt_c_routine(pe->src, pc);
        U32 argc = ir_stmt_arg_count(pe->src, pc);
        AbsVal* args = static_cast<AbsVal*>(arena_alloc(pe->arena, sizeof(AbsVal) * (argc + 1u), alignof(AbsVal)));
        if (args == nullptr) {
            pe->status = Status::Full;
            return;
        }
        U32 i = 0;
        for (IrArgId at = ir_stmt_arg_first(pe->src, pc); !ir_arg_none(at); at = ir_stmt_arg_next(pe->src, pc, at)) {
            args[i++] = eval_src_atom(pe, ir_arg_atom(pe->src, at));
            if (div_static_stmt(pe, pc) && !pe_safety_static(pe, pc, args[i - 1u])) return;
        }
        if (!div_static_stmt(pe, pc) || stmt_has_flag(ir_stmt_flags(pe->src, pc), FlagResidualCall)) {
            AbsVal result = emit_residual_call(pe, routine, args, argc);
            pe->buf_dirty = 1;
            pe->mem_dirty = 1;
            local_set(pe, ir_stmt_dst(pe->src, pc), result);
            SymId dst_name = dst_intern_src(pe, ir_stmt_dst(pe->src, pc));
            if (!ir_atom_none(result.atom) && ir_atom_op(pe->dst, result.atom) == static_cast<U8>(AtomOp::Local) && ir_atom_name(pe->dst, result.atom) != dst_name) {
                IrStmtId st = program_add_stmt(pe->dst, StmtOp::Let);
                ir_set_stmt_dst(pe->dst, st, dst_name);
                ir_set_stmt_type(pe->dst, st, ir_stmt_type(pe->src, pc));
                ir_set_stmt_a_atom(pe->dst, st, result.atom);
                chain_append(pe, st);
                IrAtomId atom = program_add_local(pe->dst, dst_name);
                local_set(pe, ir_stmt_dst(pe->src, pc), abs_dyn(atom));
            }
            return;
        }
        U8 caller_mode = pe->mode;
        PeKont done{};
        done.op = static_cast<U8>(PeKontOp::CallFinish);
        done.dst_name = ir_stmt_dst(pe->src, pc);
        done.next_pc = ir_stmt_next(pe->src, pc);
        done.saved_mode = caller_mode;
        done.call_type = ir_stmt_type(pe->src, pc);
        U32 before = pe->kont_n;
        if (pe_push_kont(pe, done) != Status::Ok) {
            pe->status = Status::Full;
            return;
        }
        pe_begin_routine(pe, routine, args, argc);
        if (pe->status != Status::Ok) return;
        if (pe->kont_n != before + 1u) return;
        pe->kont_n = before;
        AbsVal result = pe->yielded;
        local_set(pe, ir_stmt_dst(pe->src, pc), result);
        if (abs_static(result)) return;
        SymId dst_name = dst_intern_src(pe, ir_stmt_dst(pe->src, pc));
        if (!ir_atom_none(result.atom) && ir_atom_op(pe->dst, result.atom) == static_cast<U8>(AtomOp::Local) && ir_atom_name(pe->dst, result.atom) != dst_name) {
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Let);
            ir_set_stmt_dst(pe->dst, st, dst_name);
            ir_set_stmt_type(pe->dst, st, ir_stmt_type(pe->src, pc));
            ir_set_stmt_a_atom(pe->dst, st, result.atom);
            chain_append(pe, st);
            IrAtomId atom = program_add_local(pe->dst, dst_name);
            local_set(pe, ir_stmt_dst(pe->src, pc), abs_dyn(atom));
        }
        return;
    }
}

static Void patch_residual_phi(Pe* pe, IrStmtId src_label) noexcept {
    if (!ir_stmt_live(pe->src, src_label) || ir_stmt_none(pe_mapped_stmt(pe->residual_label, src_label))) return;
    SymId pred_name = ir_stmt_none(pe->pred_label) ? dst_intern(pe->dst, "entry", 5) : dst_intern_src(pe, ir_stmt_dst(pe->src, pe->pred_label));
    IrStmtId pc = ir_stmt_next(pe->dst, pe_mapped_stmt(pe->residual_label, src_label));
    while (!ir_stmt_none(pc) && ir_stmt_live(pe->dst, pc) && ir_stmt_op(pe->dst, pc) == static_cast<U8>(StmtOp::Phi)) {
        IrArgId src_at{};
        for (IrArgId at = ir_stmt_arg_first(pe->dst, pc); !ir_arg_none(at); at = ir_stmt_arg_next(pe->dst, pc, at)) {
            if (ir_arg_pred_name(pe->dst, at) != pred_name) continue;
            IrStmtId walk = ir_stmt_next(pe->src, src_label);
            while (!ir_stmt_none(walk) && ir_stmt_live(pe->src, walk) && ir_stmt_op(pe->src, walk) != static_cast<U8>(StmtOp::Phi)) walk = ir_stmt_next(pe->src, walk);
            while (!ir_stmt_none(walk) && ir_stmt_live(pe->src, walk) && ir_stmt_op(pe->src, walk) == static_cast<U8>(StmtOp::Phi)) {
                if (dst_intern_src(pe, ir_stmt_dst(pe->src, walk)) == ir_stmt_dst(pe->dst, pc)) break;
                walk = ir_stmt_next(pe->src, walk);
            }
            src_at = ir_stmt_arg_first(pe->src, walk);
            for (IrArgId skip = ir_stmt_arg_first(pe->dst, pc); skip != at && !ir_arg_none(src_at); skip = ir_stmt_arg_next(pe->dst, pc, skip)) src_at = ir_stmt_arg_next(pe->src, walk, src_at);
            if (!ir_stmt_live(pe->src, walk) || ir_stmt_op(pe->src, walk) != static_cast<U8>(StmtOp::Phi) || ir_arg_none(src_at)) continue;
            IrAtomId src_atom = ir_arg_atom(pe->src, src_at);
            IrAtomId out_atom{};
            if (ir_atom_live(pe->src, src_atom) && (ir_atom_op(pe->src, src_atom) == static_cast<U8>(AtomOp::Int) || ir_atom_op(pe->src, src_atom) == static_cast<U8>(AtomOp::Bool) || ir_atom_op(pe->src, src_atom) == static_cast<U8>(AtomOp::Float))) {
                out_atom = program_add_atom(pe->dst, static_cast<AtomOp>(ir_atom_op(pe->src, src_atom)), ir_atom_payload(pe->src, src_atom));
            } else if (ir_atom_live(pe->src, src_atom) && ir_atom_op(pe->src, src_atom) == static_cast<U8>(AtomOp::Local)) {
                AbsVal incoming = eval_src_atom(pe, src_atom);
                if (pe->status == Status::Ok && abs_static(incoming)) out_atom = residual_atom(pe, incoming);
                else {
                    pe->status = Status::Ok;
                    out_atom = program_add_local(pe->dst, dst_intern_src(pe, ir_atom_name(pe->src, src_atom)));
                }
            }
            if (!ir_atom_none(out_atom)) ir_set_arg_atom(pe->dst, at, out_atom);
        }
        pc = ir_stmt_next(pe->dst, pc);
    }
}

static Void pe_sprite_step(Pe* pe, IrStmtId pc) {
    if (ir_stmt_none(pc) || pe->status != Status::Ok) return;
    pe->pc = pc;
        U8 op = ir_stmt_op(pe->src, pc);
        if (op == static_cast<U8>(StmtOp::Label)) {
            if (pe->live_dynamic) {
                if (!ir_stmt_none(pe_mapped_stmt(pe->residual_label, pc)) && pe_label_dynamic_ctrl(pe, pc)) {
                    patch_residual_phi(pe, pc);
                    if (ir_stmt_none(pe->emit_head)) {
                        pe->emit_head = pe_mapped_stmt(pe->residual_label, pc);
                        pe->pc = IrStmtId{};
                        return;
                    }
                    IrStmtId st = program_add_stmt(pe->dst, StmtOp::Jmp);
                    ir_set_stmt_b_stmt(pe->dst, st, pe_mapped_stmt(pe->residual_label, pc));
                    chain_append(pe, st);
                    pe->pc = IrStmtId{};
                    return;
                }
                if (ir_stmt_none(pe_mapped_stmt(pe->residual_label, pc))) {
                    IrStmtId st = program_add_stmt(pe->dst, StmtOp::Label);
                    ir_set_stmt_dst(pe->dst, st, dst_intern_src(pe, ir_stmt_dst(pe->src, pc)));
                    chain_append(pe, st);
                    pe_map_stmt(pe->residual_label, pc, st);
                }
            }
            if (!pe->jumped) pe->pred_label = pe->cur_label;
            pe->jumped = 0;
            pe->cur_label = pc;
            pc = ir_stmt_next(pe->src, pc);
            pe->pc = pc;
            return;
        }
        if (op == static_cast<U8>(StmtOp::Jmp)) {
            pe->pred_label = pe->cur_label;
            pe->jumped = 1;
            IrStmtId target = ir_stmt_b_stmt(pe->src, pc);
            if (pe->live_dynamic && ir_stmt_live(pe->src, target) && !ir_stmt_none(pe_mapped_stmt(pe->residual_label, target)) && pe_label_dynamic_ctrl(pe, target)) {
                patch_residual_phi(pe, target);
                IrStmtId st = program_add_stmt(pe->dst, StmtOp::Jmp);
                ir_set_stmt_b_stmt(pe->dst, st, pe_mapped_stmt(pe->residual_label, target));
                chain_append(pe, st);
                pe->pc = IrStmtId{};
                return;
            }
            pc = target;
            pe->pc = pc;
            return;
        }
        if (op == static_cast<U8>(StmtOp::Phi)) {
            AbsVal chosen = abs_int(0);
            Bool found = false;
            for (IrArgId at = ir_stmt_arg_first(pe->src, pc); !ir_arg_none(at); at = ir_stmt_arg_next(pe->src, pc, at)) {
                if (ir_arg_pred(pe->src, at) == pe->pred_label) {
                    chosen = eval_src_atom(pe, ir_arg_atom(pe->src, at));
                    found = true;
                    break;
                }
            }
            if (!found) {
                pe->status = Status::Runtime;
                pe->pc = IrStmtId{};
                return;
            }
            if (!pe_safety_static(pe, pc, chosen)) {
                pe->pc = IrStmtId{};
                return;
            }
            local_set(pe, ir_stmt_dst(pe->src, pc), chosen);
            if (!div_static_stmt(pe, pc)) {
                IrStmtId st = program_add_stmt(pe->dst, StmtOp::Phi);
                SymId dst_name = dst_intern_src(pe, ir_stmt_dst(pe->src, pc));
                ir_set_stmt_dst(pe->dst, st, dst_name);
                ir_set_stmt_type(pe->dst, st, ir_stmt_type(pe->src, pc));
                for (IrArgId at = ir_stmt_arg_first(pe->src, pc); !ir_arg_none(at); at = ir_stmt_arg_next(pe->src, pc, at)) {
                    IrAtomId src_atom = ir_arg_atom(pe->src, at);
                    IrAtomId out_atom{};
                    if (ir_atom_live(pe->src, src_atom) && (ir_atom_op(pe->src, src_atom) == static_cast<U8>(AtomOp::Int) || ir_atom_op(pe->src, src_atom) == static_cast<U8>(AtomOp::Bool) || ir_atom_op(pe->src, src_atom) == static_cast<U8>(AtomOp::Float))) {
                        out_atom = program_add_atom(pe->dst, static_cast<AtomOp>(ir_atom_op(pe->src, src_atom)), ir_atom_payload(pe->src, src_atom));
                        program_set_atom_kind(pe->dst, out_atom, ir_atom_kind(pe->src, src_atom));
                    } else             if (ir_atom_live(pe->src, src_atom) && ir_atom_op(pe->src, src_atom) == static_cast<U8>(AtomOp::Slot)) {
                        out_atom = pe_slot_atom(pe, ir_atom_slot(pe->src, src_atom), ir_atom_frame(pe->src, src_atom));
                    } else if (ir_atom_live(pe->src, src_atom) && ir_atom_op(pe->src, src_atom) == static_cast<U8>(AtomOp::Local)) {
                        AbsVal incoming = eval_src_atom(pe, src_atom);
                        if (pe->status == Status::Ok && abs_static(incoming)) out_atom = residual_atom(pe, incoming);
                        else {
                            pe->status = Status::Ok;
                            out_atom = program_add_local(pe->dst, dst_intern_src(pe, ir_atom_name(pe->src, src_atom)));
                        }
                    }
                    if (ir_atom_none(out_atom)) {
                        pe->status = Status::Runtime;
                        pe->pc = IrStmtId{};
                        return;
                    }
                    IrStmtId pred = ir_arg_pred(pe->src, at);
                    SymId pred_name = ir_stmt_none(pred) ? dst_intern(pe->dst, "entry", 5) : dst_intern_src(pe, ir_stmt_dst(pe->src, pred));
                    program_add_phi_pred(pe->dst, out_atom, pred_name);
                }
                ir_set_stmt_arg_count(pe->dst, st, ir_stmt_arg_count(pe->src, pc));
                chain_append(pe, st);
                IrAtomId atom = program_add_local(pe->dst, dst_name);
                local_set(pe, ir_stmt_dst(pe->src, pc), abs_dyn(atom));
                pe->live_dynamic = 1;
            }
            pc = ir_stmt_next(pe->src, pc);
            pe->pc = pc;
            return;
        }
        if (op == static_cast<U8>(StmtOp::Br)) {
            AbsVal cond = eval_src_atom(pe, ir_stmt_a_atom(pe->src, pc));
            pe->pred_label = pe->cur_label;
            pe->jumped = 1;
            if (div_static_stmt(pe, pc) && !pe_safety_static(pe, pc, cond)) {
                pe->pc = IrStmtId{};
                return;
            }
            if (div_static_stmt(pe, pc) && abs_static(cond)) {
                pc = cond.payload != 0 ? ir_stmt_b_stmt(pe->src, pc) : ir_stmt_c_stmt(pe->src, pc);
                pe->pc = pc;
            return;
            }
            pe->live_dynamic = 1;
            pe_force_sprite_slots_dynamic(pe, pe->sprite);
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Br);
            ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, cond)));
            ir_set_stmt_b_stmt(pe->dst, st, IrStmtId{});
            ir_set_stmt_c_stmt(pe->dst, st, IrStmtId{});
            chain_append(pe, st);
            if (pe_enqueue_block(pe, ir_stmt_b_stmt(pe->src, pc), st, 0) != Status::Ok || pe_enqueue_block(pe, ir_stmt_c_stmt(pe->src, pc), st, 1) != Status::Ok) {
                pe->status = Status::Full;
                return;
            }
            pe->pc = IrStmtId{};
            return;
        }
        if (op == static_cast<U8>(StmtOp::If)) {
            AbsVal cond = eval_src_atom(pe, ir_stmt_a_atom(pe->src, pc));
            if (div_static_stmt(pe, pc) && !pe_safety_static(pe, pc, cond)) {
                pe->pc = IrStmtId{};
                return;
            }
            if (div_static_stmt(pe, pc) && abs_static(cond)) {
                pc = cond.payload != 0 ? ir_stmt_b_stmt(pe->src, pc) : ir_stmt_c_stmt(pe->src, pc);
                pe->pc = pc;
            return;
            }
            pe_force_sprite_slots_dynamic(pe, pe->sprite);
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::If);
            ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, cond)));
            ir_set_stmt_b_stmt(pe->dst, st, IrStmtId{});
            ir_set_stmt_c_stmt(pe->dst, st, IrStmtId{});
            chain_append(pe, st);
            if (pe_enqueue_block(pe, ir_stmt_b_stmt(pe->src, pc), st, 0) != Status::Ok || pe_enqueue_block(pe, ir_stmt_c_stmt(pe->src, pc), st, 1) != Status::Ok) {
                pe->status = Status::Full;
                return;
            }
            pe->pc = IrStmtId{};
            return;
        }
        if (op == static_cast<U8>(StmtOp::Frame)) {
            IrSpriteId sprite = ir_stmt_c_sprite(pe->src, pc);
            U32 argc = ir_sprite_param_count(pe->src, sprite);
            AbsVal* frame_extras = static_cast<AbsVal*>(arena_alloc(pe->arena, sizeof(AbsVal) * (argc + 1u), alignof(AbsVal)));
            if (frame_extras == nullptr) {
                pe->status = Status::Full;
                return;
            }
            U32 extra_i = 0;
            for (IrParamId param = ir_sprite_param_first(pe->src, sprite); !ir_param_none(param) && extra_i < argc; param = ir_sprite_param_next(pe->src, sprite, param)) {
                SymId pname = dst_intern_src(pe, ir_param_name(pe->src, param));
                frame_extras[extra_i] = abs_dyn(program_add_local(pe->dst, pname));
                extra_i += 1;
            }
            pe_force_sprite_slots_dynamic(pe, sprite);
            IrSpriteId residual = pe_reserve_sprite(pe, sprite, frame_extras, argc);
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Frame);
            ir_set_stmt_dst(pe->dst, st, dst_intern_src(pe, ir_stmt_dst(pe->src, pc)));
            ir_set_stmt_c_sprite(pe->dst, st, residual);
            ir_set_stmt_arg_count(pe->dst, st, 0);
            chain_append(pe, st);
            IrAtomId atom = program_add_local(pe->dst, ir_stmt_dst(pe->dst, st));
            local_set(pe, ir_stmt_dst(pe->src, pc), abs_dyn(atom));
            pe->pc = ir_stmt_next(pe->src, pc);
            return;
        }
        if (op == static_cast<U8>(StmtOp::TailFrame)) {
            AbsVal target = eval_src_atom(pe, ir_stmt_a_atom(pe->src, pc));
            U32 argc = ir_stmt_arg_count(pe->src, pc);
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::TailFrame);
            ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, target)));
            for (IrArgId at = ir_stmt_arg_first(pe->src, pc); !ir_arg_none(at); at = ir_stmt_arg_next(pe->src, pc, at)) {
                AbsVal arg = eval_src_atom(pe, ir_arg_atom(pe->src, at));
                program_add_arg(pe->dst, residual_atom(pe, force_dyn(pe, arg)));
            }
            ir_set_stmt_arg_count(pe->dst, st, argc);
            chain_append(pe, st);
            pe->pc = IrStmtId{};
            return;
        }
        if (op == static_cast<U8>(StmtOp::Tail)) {
            IrSpriteId sprite = ir_stmt_c_sprite(pe->src, pc);
            U32 argc = ir_stmt_arg_count(pe->src, pc);
            AbsVal* extras = static_cast<AbsVal*>(arena_alloc(pe->arena, sizeof(AbsVal) * (argc + 1u), alignof(AbsVal)));
            if (extras == nullptr) {
                pe->status = Status::Full;
                return;
            }
            U32 extra_i = 0;
            IrParamId param = ir_sprite_param_first(pe->src, sprite);
            for (IrArgId at = ir_stmt_arg_first(pe->src, pc); !ir_arg_none(at); at = ir_stmt_arg_next(pe->src, pc, at)) {
                extras[extra_i] = eval_src_atom(pe, ir_arg_atom(pe->src, at));
                if (!div_static_param(pe, param)) extras[extra_i] = force_dyn(pe, extras[extra_i]);
                param = ir_sprite_param_next(pe->src, sprite, param);
                extra_i += 1;
            }
            Bool static_tail = div_static_stmt(pe, pc);
            if (stmt_has_flag(ir_stmt_flags(pe->src, pc), FlagResidualCall) || stmt_has_flag(ir_stmt_flags(pe->src, pc), FlagGeneralize)) static_tail = false;
            for (U32 i = 1; i < argc; ++i) {
                if (!pe_value_static(extras[i])) static_tail = false;
            }
            Bool callee_slots = false;
            for (IrSlotId slot = ir_slot_first(pe->src); !ir_slot_none(slot); slot = ir_next_slot(pe->src, slot)) {
                if (ir_slot_sprite(pe->src, slot) == sprite) callee_slots = true;
            }
            if (static_tail && (pe->sprite == sprite || !callee_slots)) {
                if (argc != 0 && abs_frame_known(extras[0])) {
                    pe_enter_frame(pe, extras[0].addr);
                    if (pe->frame_class != ir_sprite_class(pe->src, sprite)) pe->status = Status::Type;
                }
                pe->sprite = sprite;
                if (pe_bind_sprite_slots(pe, sprite) != Status::Ok) {
                    pe->status = Status::Full;
                    return;
                }
                U32 param_i = 0;
                for (IrParamId param = ir_sprite_param_first(pe->src, sprite); !ir_param_none(param) && param_i < argc; param = ir_sprite_param_next(pe->src, sprite, param)) {
                    local_set(pe, ir_param_name(pe->src, param), extras[param_i]);
                    param_i += 1;
                }
                pe->pred_label = IrStmtId{};
                pe->cur_label = IrStmtId{};
                pe->jumped = 0;
                pe->pc = ir_sprite_entry(pe->src, sprite);
                return;
            }
            if (argc != 0 && abs_frame_known(extras[0])) {
                pe_enter_frame(pe, extras[0].addr);
                if (pe->frame_class != ir_sprite_class(pe->src, sprite)) pe->status = Status::Type;
            } else pe_force_all_slots_dynamic(pe);
            IrSpriteId residual = pe_reserve_sprite(pe, sprite, extras, argc);
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Tail);
            ir_set_stmt_c_sprite(pe->dst, st, residual);
            U32 dst_argc = 0;
            for (U32 i = 0; i < argc; ++i) {
                program_add_arg(pe->dst, residual_atom(pe, force_dyn(pe, extras[i])));
                ++dst_argc;
            }
            if (pe->sprite == sprite && ir_sprite_param_count(pe->dst, residual) > ir_sprite_param_count(pe->src, sprite)) {
                for (IrSlotId slot = ir_slot_first(pe->src); !ir_slot_none(slot); slot = ir_next_slot(pe->src, slot)) {
                    if (ir_slot_sprite(pe->src, slot) != sprite) continue;
                    program_add_arg(pe->dst, pe_slot_atom(pe, slot, ir_param_name(pe->src, ir_sprite_param_begin(pe->src, sprite))));
                    ++dst_argc;
                }
            }
            ir_set_stmt_arg_count(pe->dst, st, dst_argc);
            chain_append(pe, st);
            pe->pc = IrStmtId{};
            return;
        }
        if (op == static_cast<U8>(StmtOp::Halt)) {
            AbsVal v = eval_src_atom(pe, ir_stmt_a_atom(pe->src, pc));
            if (!pe_safety_static(pe, pc, v)) return;
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Halt);
            ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, v)));
            chain_append(pe, st);
            pe->pc = IrStmtId{};
            return;
        }
        if (op == static_cast<U8>(StmtOp::Return)) {
            AbsVal v = eval_src_atom(pe, ir_stmt_a_atom(pe->src, pc));
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Return);
            ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, v)));
            chain_append(pe, st);
            pe->pc = IrStmtId{};
            return;
        }
        specialize_linear_stmt(pe, pc);
        if (pe->pc == pc) pe->pc = ir_stmt_next(pe->src, pc);
}

static Void kont_sprite_finish(Pe* pe, const PeKont* k) noexcept {
    if (pe_map_ready(k->label_copy) && pe_map_ready(pe->residual_label)) {
        for (IrStmtId stmt = ir_stmt_first(pe->src); !ir_stmt_none(stmt); stmt = ir_next_stmt(pe->src, stmt)) pe_map_stmt(pe->residual_label, stmt, pe_mapped_stmt(k->label_copy, stmt));
    }
    if (ir_sprite_live(pe->dst, k->residual)) ir_set_sprite_entry(pe->dst, k->residual, pe->emit_head);
    pe->emit_head = k->saved_head;
    pe->emit_tail = k->saved_tail;
    pe_restore_point(pe, k->point);
    pe->sprite = k->saved_sprite;
    pe->local_count = k->saved_locals;
    pe->slot_map = k->saved_map;
    pe->residual_unit = k->saved_residual;
    pe->mode = 0;
    pe->pc = IrStmtId{};
}

static Void kont_routine_finish(Pe* pe, const PeKont* k) noexcept {
    if (pe->residualize) {
        program_rollback(pe->dst, k->saved_mark);
        pe->share_n = k->saved_share;
        pe->emit_head = k->saved_head;
        pe->emit_tail = k->saved_tail;
        if (!ir_stmt_none(k->saved_tail)) ir_set_stmt_next(pe->dst, k->saved_tail, IrStmtId{});
        pe_restore_point(pe, k->point);
        pe->local_count = k->saved_locals;
        pe->yielded = emit_residual_call(pe, k->routine, k->extras, k->extra_n);
    } else {
        pe_restore_point(pe, k->point);
        pe->local_count = k->saved_locals;
    }
    pe->pred_label = k->saved_pred;
    pe->cur_label = k->saved_cur;
    pe->jumped = k->saved_jumped;
    pe->mode = k->saved_mode;
    pe->residualize = k->saved_residualize != 0;
    if (pe->unfold_n != 0) --pe->unfold_n;
    pe->pc = IrStmtId{};
}

static Void kont_branch_else(Pe* pe, const PeKont* k) noexcept {
    if (pe->kont_n != 0 && pe->kont[pe->kont_n - 1u].op == static_cast<U8>(PeKontOp::BranchJoin)) {
        pe->kont[pe->kont_n - 1u].then_pc = pe->emit_head;
    }
    pe->local_count = k->saved_locals;
    pe_restore_point(pe, k->point);
    if (k->is_br) pe->pred_label = k->saved_pred;
    pe->emit_head = IrStmtId{};
    pe->emit_tail = IrStmtId{};
    pe->mode = 0;
    pe->pc = k->else_pc;
}

static Void kont_branch_join(Pe* pe, const PeKont* k) noexcept {
    IrStmtId else_pc = pe->emit_head;
    pe->emit_head = k->saved_head;
    pe->emit_tail = k->saved_tail;
    pe->local_count = k->saved_locals;
    pe_restore_point(pe, k->point);
    pe_force_sprite_slots_dynamic(pe, pe->sprite);
    IrStmtId st = program_add_stmt(pe->dst, k->is_br ? StmtOp::Br : StmtOp::If);
    ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, k->cond)));
    ir_set_stmt_b_stmt(pe->dst, st, k->then_pc);
    ir_set_stmt_c_stmt(pe->dst, st, else_pc);
    chain_append(pe, st);
    pe->mode = 0;
    pe->pc = IrStmtId{};
}

static Void kont_tail_emit(Pe* pe, const PeKont* k) noexcept {
    IrStmtId st = program_add_stmt(pe->dst, StmtOp::Tail);
    ir_set_stmt_c_sprite(pe->dst, st, k->residual);
    U32 dst_argc = 0;
    for (U32 i = 0; i < k->extra_n; ++i) {
        program_add_arg(pe->dst, residual_atom(pe, force_dyn(pe, k->extras[i])));
        ++dst_argc;
    }
    if (pe->sprite == k->sprite && ir_sprite_live(pe->dst, k->residual) && ir_sprite_param_count(pe->dst, k->residual) > ir_sprite_param_count(pe->src, k->sprite)) {
        for (IrSlotId slot = ir_slot_first(pe->src); !ir_slot_none(slot); slot = ir_next_slot(pe->src, slot)) {
            if (ir_slot_sprite(pe->src, slot) != k->sprite) continue;
            program_add_arg(pe->dst, pe_slot_atom(pe, slot, ir_param_name(pe->src, ir_sprite_param_begin(pe->src, k->sprite))));
            ++dst_argc;
        }
    }
    ir_set_stmt_arg_count(pe->dst, st, dst_argc);
    chain_append(pe, st);
    pe->mode = 0;
    pe->pc = IrStmtId{};
}

static Void kont_frame_emit(Pe* pe, const PeKont* k) noexcept {
    pe_restore_point(pe, k->point);
    IrStmtId st = program_add_stmt(pe->dst, StmtOp::Frame);
    ir_set_stmt_dst(pe->dst, st, dst_intern_src(pe, ir_stmt_dst(pe->src, k->frame_pc)));
    ir_set_stmt_c_sprite(pe->dst, st, k->residual);
    ir_set_stmt_arg_count(pe->dst, st, 0);
    chain_append(pe, st);
    IrAtomId atom = program_add_local(pe->dst, ir_stmt_dst(pe->dst, st));
    local_set(pe, ir_stmt_dst(pe->src, k->frame_pc), abs_dyn(atom));
    pe->mode = 0;
    pe->pc = k->next_pc;
}

static Void kont_call_finish(Pe* pe, const PeKont* k) noexcept {
    AbsVal result = pe->yielded;
    local_set(pe, k->dst_name, result);
    if (!abs_static(result)) {
        SymId dst_name = dst_intern_src(pe, k->dst_name);
        if (!ir_atom_none(result.atom) && ir_atom_op(pe->dst, result.atom) == static_cast<U8>(AtomOp::Local) && ir_atom_name(pe->dst, result.atom) != dst_name) {
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Let);
            ir_set_stmt_dst(pe->dst, st, dst_name);
            ir_set_stmt_type(pe->dst, st, k->call_type);
            ir_set_stmt_a_atom(pe->dst, st, result.atom);
            chain_append(pe, st);
            IrAtomId atom = program_add_local(pe->dst, dst_name);
            local_set(pe, k->dst_name, abs_dyn(atom));
        }
    }
    pe->mode = k->saved_mode;
    pe->pc = k->next_pc;
}

using KontKernel = Void (*)(Pe* pe, const PeKont* k) noexcept;

static Void kont_block_finish(Pe* pe, const PeKont* k) noexcept {
    if (ir_stmt_live(pe->dst, k->then_pc)) {
        if (k->is_br == 0) ir_set_stmt_b_stmt(pe->dst, k->then_pc, pe->emit_head);
        else ir_set_stmt_c_stmt(pe->dst, k->then_pc, pe->emit_head);
    }
    pe->emit_head = k->saved_head;
    pe->emit_tail = k->saved_tail;
    pe->local_count = k->saved_locals;
    pe_restore_point(pe, k->point);
    pe->pred_label = k->saved_pred;
    pe->cur_label = k->saved_cur;
    pe->jumped = k->saved_jumped;
    pe->mode = 0;
    pe->pc = IrStmtId{};
}

static Status pe_start_pending(Pe* pe) noexcept {
    if (pe->pending_block_head < pe->pending_block_n) {
        PePendingBlock item = pe->pending_block[pe->pending_block_head++];
        PeKont done{};
        done.op = static_cast<U8>(PeKontOp::BlockFinish);
        done.point = pe_save_point(pe);
        done.saved_head = pe->emit_head;
        done.saved_tail = pe->emit_tail;
        done.saved_locals = pe->local_count;
        done.saved_pred = pe->pred_label;
        done.saved_cur = pe->cur_label;
        done.saved_jumped = pe->jumped;
        done.then_pc = item.patch_stmt;
        done.is_br = item.patch_side;
        if (pe_push_kont(pe, done) != Status::Ok) return Status::Full;
        pe_restore_point(pe, item.point);
        pe->sprite = item.sprite;
        pe->residual_unit = item.residual;
        pe->slot_map = item.slot_map;
        pe->emit_head = IrStmtId{};
        pe->emit_tail = IrStmtId{};
        pe->pred_label = item.pred_label;
        pe->cur_label = item.cur_label;
        pe->local_count = item.local_count;
        pe->live_dynamic = item.live_dynamic;
        pe->jumped = item.jumped;
        pe->residual_label = item.residual_label;
        pe->mode = 0;
        pe->pc = item.pc;
        return Status::Ok;
    }
    if (pe->pending_unit_head < pe->pending_unit_n) {
        PePendingUnit item = pe->pending_unit[pe->pending_unit_head++];
        pe_restore_point(pe, item.point);
        for (IrSlotId slot = ir_slot_first(pe->src); !ir_slot_none(slot); slot = ir_next_slot(pe->src, slot)) pe_set_slot_val(pe, slot, pe_slot_val_from(item.slots, slot));
        pe->sprite = item.sprite;
        pe->residual_unit = item.residual;
        if (ir_sprite_live(pe->dst, item.residual) && !ir_stmt_none(ir_sprite_entry(pe->dst, item.residual))) return Status::Ok;
        IrSpriteId started = pe_begin_sprite(pe, item.sprite, item.extras, item.extra_n);
        if (ir_sprite_none(started)) return pe->status == Status::Ok ? Status::Runtime : pe->status;
        return pe->status;
    }
    return Status::Ok;
}

static Void pe_apply_kont(Pe* pe) noexcept {
    if (pe->kont_n == 0) return;
    PeKont k = pe->kont[--pe->kont_n];
    KontKernel kernels[8] = {
        kont_sprite_finish,
        kont_routine_finish,
        kont_branch_else,
        kont_branch_join,
        kont_tail_emit,
        kont_frame_emit,
        kont_call_finish,
        kont_block_finish,
    };
    if (k.op < 8) kernels[k.op](pe, &k);
    else pe->status = Status::Runtime;
}

static Status pe_step(Void* raw, Bool* done) noexcept {
    Pe* pe = static_cast<Pe*>(raw);
    if (pe->status != Status::Ok) {
        *done = true;
        return pe->status;
    }
    if (!ir_stmt_none(pe->pc)) {
        if (pe->trace != nullptr && pe->trace_n < pe->trace_cap) pe->trace[pe->trace_n++] = pe->pc;
        if (pe->mode == 1) pe_routine_step(pe);
        else pe_sprite_step(pe, pe->pc);
        *done = false;
        return pe->status;
    }
    if (pe->kont_n != 0) {
        U8 top = pe->kont[pe->kont_n - 1u].op;
        if (top == static_cast<U8>(PeKontOp::RoutineFinish) || top == static_cast<U8>(PeKontOp::CallFinish) || top == static_cast<U8>(PeKontOp::TailEmit) || top == static_cast<U8>(PeKontOp::FrameEmit)) {
            pe_apply_kont(pe);
            *done = false;
            return pe->status;
        }
    }
    if (pe->pending_block_head < pe->pending_block_n) {
        Status started = pe_start_pending(pe);
        *done = false;
        return started;
    }
    if (pe->kont_n != 0) {
        pe_apply_kont(pe);
        *done = false;
        return pe->status;
    }
    if (pe->pending_unit_head < pe->pending_unit_n) {
        Status started = pe_start_pending(pe);
        *done = false;
        return started;
    }
    *done = true;
    return Status::Ok;
}

static Status pe_drive(Pe* pe) noexcept {
    return step_drive(pe, pe_step, &pe->steps, max_pe_steps());
}

static IrAtomId pe_mapped_atom(const IdMap* table, IrAtomId id) noexcept {
    IrAtomId out{};
    if (pe_map_ready(table)) ir_atom_map_get(table, id, &out);
    return out;
}
static Void pe_map_atom(IdMap* table, IrAtomId id, IrAtomId value) noexcept {
    if (pe_map_ready(table)) ir_atom_map_set(table, id, &value);
}

static Void copy_atom_table(Pe* pe, IdMap* map) noexcept {
    for (IrAtomId atom = ir_atom_first(pe->src); !ir_atom_none(atom); atom = ir_next_atom(pe->src, atom)) {
        U8 op = ir_atom_op(pe->src, atom);
        I64 payload = ir_atom_payload(pe->src, atom);
        IrAtomId copied{};
        if (op == static_cast<U8>(AtomOp::Local)) {
            copied = program_add_local(pe->dst, dst_intern_src(pe, ir_atom_name(pe->src, atom)));
        } else {
            copied = program_add_atom(pe->dst, static_cast<AtomOp>(op), payload);
        }
        pe_map_atom(map, atom, copied);
        program_set_atom_kind(pe->dst, copied, ir_atom_kind(pe->src, atom));
        if (op == static_cast<U8>(AtomOp::Slot) && !sym_none(ir_atom_frame(pe->src, atom))) program_set_atom_frame(pe->dst, copied, dst_intern_src(pe, ir_atom_frame(pe->src, atom)));
    }
}

static Void copy_routine(Pe* pe, IrRoutineId routine) {
    SymId name = dst_intern_src(pe, ir_routine_name(pe->src, routine));
    IrRoutineId id = program_add_routine(pe->dst, name);
    ir_set_routine_result(pe->dst, id, ir_routine_result(pe->src, routine));
    for (IrParamId param = ir_routine_param_first(pe->src, routine); !ir_param_none(param); param = ir_routine_param_next(pe->src, routine, param)) {
        IrParamId added = program_add_param(pe->dst, dst_intern_src(pe, ir_param_name(pe->src, param)));
        ir_set_param_type(pe->dst, added, ir_param_type(pe->src, param));
        ir_set_routine_param_count(pe->dst, id, ir_routine_param_count(pe->dst, id) + 1u);
    }
    IdMap* map = id_map_alloc(pe->arena);
    IdMap* amap = id_map_alloc(pe->arena);
    if (pe_init_stmt_id_map(pe->src, map) != Status::Ok) {
        pe->status = Status::Full;
        return;
    }
    if (ir_atom_map_init(amap, pe->src, sizeof(IrAtomId)) != Status::Ok) {
        pe->status = Status::Full;
        return;
    }
    pe_fill_atom_none(pe->src, amap);
    copy_atom_table(pe, amap);
    IrStmtList* stack = ir_stmt_list_alloc(pe->arena);
    if (ir_stmt_list_init(stack, pe->src) != Status::Ok) {
        pe->status = Status::Full;
        return;
    }
    if (ir_stmt_list_push(stack, ir_routine_entry(pe->src, routine)) != Status::Ok) {
        pe->status = Status::Full;
        return;
    }
    while (!ir_stmt_list_empty(stack)) {
        IrStmtId pc = ir_stmt_list_pop(stack);
        if (!ir_stmt_live(pe->src, pc) || !ir_stmt_none(pe_mapped_stmt(map, pc))) continue;
        IrStmtId st = program_add_stmt(pe->dst, static_cast<StmtOp>(ir_stmt_op(pe->src, pc)));
        ir_set_stmt_type(pe->dst, st, ir_stmt_type(pe->src, pc));
        pe_map_stmt(map, pc, st);
        ir_set_stmt_dst(pe->dst, st, sym_none(ir_stmt_dst(pe->src, pc)) ? SymId{} : dst_intern_src(pe, ir_stmt_dst(pe->src, pc)));
        ir_set_stmt_sym(pe->dst, st, sym_none(ir_stmt_sym(pe->src, pc)) ? SymId{} : dst_intern_src(pe, ir_stmt_sym(pe->src, pc)));
        if (ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::Store)) ir_set_stmt_slot(pe->dst, st, ir_stmt_slot(pe->src, pc));
        if (ir_stmt_op(pe->src, pc) != static_cast<U8>(StmtOp::Jmp) && ir_stmt_op(pe->src, pc) != static_cast<U8>(StmtOp::Label) && ir_atom_live(pe->src, ir_stmt_a_atom(pe->src, pc))) ir_set_stmt_a_atom(pe->dst, st, pe_mapped_atom(amap, ir_stmt_a_atom(pe->src, pc)));
        if (!ir_atom_none(ir_stmt_b_atom(pe->src, pc)) && (stmt_is_bin(ir_stmt_op(pe->src, pc)) || stmt_is_comma(ir_stmt_op(pe->src, pc)) || ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::Select) || ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::Store))) {
            ir_set_stmt_b_atom(pe->dst, st, pe_mapped_atom(amap, ir_stmt_b_atom(pe->src, pc)));
        }
        if (ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::BufAlloc) || ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::BufFree) || ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::BufRealloc)) {
            ir_set_stmt_c_buf(pe->dst, st, ir_stmt_c_buf(pe->src, pc));
        }
        if (ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::Call)) {
            ir_set_stmt_c_routine(pe->dst, st, ir_stmt_c_routine(pe->src, pc));
            for (IrArgId arg = ir_stmt_arg_first(pe->src, pc); !ir_arg_none(arg); arg = ir_stmt_arg_next(pe->src, pc, arg)) program_add_arg(pe->dst, pe_mapped_atom(amap, ir_arg_atom(pe->src, arg)));
            ir_set_stmt_arg_count(pe->dst, st, ir_stmt_arg_count(pe->src, pc));
            if (ir_stmt_list_push(stack, ir_stmt_next(pe->src, pc)) != Status::Ok) {
                pe->status = Status::Full;
                return;
            }
        } else if (ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::If) || ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::Br)) {
            if (ir_stmt_list_push(stack, ir_stmt_b_stmt(pe->src, pc)) != Status::Ok || ir_stmt_list_push(stack, ir_stmt_c_stmt(pe->src, pc)) != Status::Ok) {
                pe->status = Status::Full;
                return;
            }
        } else if (ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::Jmp)) {
            if (ir_stmt_list_push(stack, ir_stmt_b_stmt(pe->src, pc)) != Status::Ok) {
                pe->status = Status::Full;
                return;
            }
        } else if (!ir_stmt_none(ir_stmt_next(pe->src, pc))) {
            if (ir_stmt_list_push(stack, ir_stmt_next(pe->src, pc)) != Status::Ok) {
                pe->status = Status::Full;
                return;
            }
        }
    }
    for (IrStmtId pc = ir_stmt_first(pe->src); !ir_stmt_none(pc); pc = ir_next_stmt(pe->src, pc)) {
        if (ir_stmt_none(pe_mapped_stmt(map, pc))) continue;
        IrStmtId st = pe_mapped_stmt(map, pc);
        if (!ir_stmt_none(ir_stmt_next(pe->src, pc))) ir_set_stmt_next(pe->dst, st, pe_mapped_stmt(map, ir_stmt_next(pe->src, pc)));
        if (ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::If) || ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::Br)) {
            ir_set_stmt_b_stmt(pe->dst, st, pe_mapped_stmt(map, ir_stmt_b_stmt(pe->src, pc)));
            ir_set_stmt_c_stmt(pe->dst, st, pe_mapped_stmt(map, ir_stmt_c_stmt(pe->src, pc)));
        }
        if (ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::Jmp)) ir_set_stmt_b_stmt(pe->dst, st, pe_mapped_stmt(map, ir_stmt_b_stmt(pe->src, pc)));
        if (ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::Select)) ir_set_stmt_c_atom(pe->dst, st, pe_mapped_atom(amap, ir_stmt_c_atom(pe->src, pc)));
        if (ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::Sizeof)) ir_set_stmt_c_size(pe->dst, st, ir_stmt_c_size(pe->src, pc));
        if (ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::Load)) ir_set_stmt_b_atom(pe->dst, st, pe_mapped_atom(amap, ir_stmt_b_atom(pe->src, pc)));
        if (ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::AddrStore)) {
            ir_set_stmt_b_atom(pe->dst, st, pe_mapped_atom(amap, ir_stmt_b_atom(pe->src, pc)));
            ir_set_stmt_c_atom(pe->dst, st, pe_mapped_atom(amap, ir_stmt_c_atom(pe->src, pc)));
        }
        if (ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::BufAlloc) || ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::BufRealloc) || ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::BufFree)) {
            ir_set_stmt_c_buf(pe->dst, st, ir_stmt_c_buf(pe->src, pc));
        }
        if (ir_stmt_op(pe->src, pc) == static_cast<U8>(StmtOp::Phi)) {
            for (IrArgId arg = ir_stmt_arg_first(pe->src, pc); !ir_arg_none(arg); arg = ir_stmt_arg_next(pe->src, pc, arg)) {
                IrStmtId pred = ir_arg_pred(pe->src, arg);
                SymId pred_name = ir_stmt_none(pred) ? dst_intern(pe->dst, "entry", 5) : dst_intern_src(pe, ir_stmt_dst(pe->src, pred));
                program_add_phi_pred(pe->dst, pe_mapped_atom(amap, ir_arg_atom(pe->src, arg)), pred_name);
            }
            ir_set_stmt_arg_count(pe->dst, st, ir_stmt_arg_count(pe->src, pc));
        }
    }
    ir_set_routine_entry(pe->dst, id, pe_mapped_stmt(map, ir_routine_entry(pe->src, routine)));
}

static U32 pe_pred_count(const IdMap* pred, IrStmtId id) noexcept {
    U32 n = 0;
    if (pe_map_ready(pred)) ir_stmt_map_get(pred, id, &n);
    return n;
}
static Void pe_pred_inc(IdMap* pred, IrStmtId id) noexcept {
    U32 n = pe_pred_count(pred, id) + 1u;
    if (pe_map_ready(pred)) ir_stmt_map_set(pred, id, &n);
}

static Status compress_residual(Program* program) noexcept {
    if (program == nullptr) return Status::BadArg;
    IrStmtList* stack = ir_stmt_list_alloc(program_arena(program));
    if (ir_stmt_list_init(stack, program) != Status::Ok) return Status::Full;
    for (IrRoutineId routine = ir_routine_first(program); !ir_routine_none(routine); routine = ir_next_routine(program, routine)) {
        IrStmtId entry = ir_routine_entry(program, routine);
        IdBitSet* seen = id_bitset_alloc(program_arena(program));
        IdBitSet* phi_named = id_bitset_alloc(program_arena(program));
        IdMap* pred = id_map_alloc(program_arena(program));
        if (ir_stmt_bits_init(seen, program) != Status::Ok) return Status::Full;
        if (ir_stmt_bits_init(phi_named, program) != Status::Ok) return Status::Full;
        if (ir_stmt_map_init(pred, program, sizeof(U32)) != Status::Ok) return Status::Full;
        if (!ir_stmt_none(entry) && ir_stmt_list_push(stack, entry) != Status::Ok) return Status::Full;
        while (!ir_stmt_list_empty(stack)) {
            IrStmtId pc = ir_stmt_list_pop(stack);
            if (!ir_stmt_live(program, pc) || ir_stmt_bits_marked(seen, pc)) continue;
            ir_stmt_bits_mark(seen, pc);
            U8 op = ir_stmt_op(program, pc);
            if (op == static_cast<U8>(StmtOp::Jmp) && ir_stmt_live(program, ir_stmt_b_stmt(program, pc))) {
                pe_pred_inc(pred, ir_stmt_b_stmt(program, pc));
                if (ir_stmt_list_push(stack, ir_stmt_b_stmt(program, pc)) != Status::Ok) return Status::Full;
            } else if (op == static_cast<U8>(StmtOp::Br) || op == static_cast<U8>(StmtOp::If)) {
                if (ir_stmt_live(program, ir_stmt_b_stmt(program, pc))) {
                    pe_pred_inc(pred, ir_stmt_b_stmt(program, pc));
                    if (ir_stmt_list_push(stack, ir_stmt_b_stmt(program, pc)) != Status::Ok) return Status::Full;
                }
                if (ir_stmt_live(program, ir_stmt_c_stmt(program, pc))) {
                    pe_pred_inc(pred, ir_stmt_c_stmt(program, pc));
                    if (ir_stmt_list_push(stack, ir_stmt_c_stmt(program, pc)) != Status::Ok) return Status::Full;
                }
            } else if (!ir_stmt_none(ir_stmt_next(program, pc))) {
                if (ir_stmt_list_push(stack, ir_stmt_next(program, pc)) != Status::Ok) return Status::Full;
            }
            if (op == static_cast<U8>(StmtOp::Phi)) {
                for (IrArgId arg = ir_stmt_arg_first(program, pc); !ir_arg_none(arg); arg = ir_stmt_arg_next(program, pc, arg)) {
                    SymId pred_name = ir_arg_pred_name(program, arg);
                    for (IrStmtId label = ir_stmt_first(program); !ir_stmt_none(label); label = ir_next_stmt(program, label)) {
                        if (ir_stmt_op(program, label) == static_cast<U8>(StmtOp::Label) && ir_stmt_dst(program, label) == pred_name) ir_stmt_bits_mark(phi_named, label);
                    }
                }
            }
        }
        for (IrStmtId pc = ir_stmt_first(program); !ir_stmt_none(pc); pc = ir_next_stmt(program, pc)) {
            if (!ir_stmt_bits_marked(seen, pc) || ir_stmt_op(program, pc) != static_cast<U8>(StmtOp::Jmp)) continue;
            IrStmtId target = ir_stmt_b_stmt(program, pc);
            if (!ir_stmt_live(program, target) || ir_stmt_op(program, target) != static_cast<U8>(StmtOp::Label)) continue;
            IrStmtId after = ir_stmt_next(program, target);
            Bool join = ir_stmt_live(program, after) && ir_stmt_op(program, after) == static_cast<U8>(StmtOp::Phi);
            if (target == entry || pe_pred_count(pred, target) != 1 || ir_stmt_bits_marked(phi_named, target) || join) continue;
            if (!ir_stmt_live(program, after) || ir_stmt_op(program, after) != static_cast<U8>(StmtOp::Label)) continue;
            ir_set_stmt_b_stmt(program, pc, after);
            ir_or_stmt_flags(program, pc, FlagCompress);
        }
        for (IrStmtId pc = ir_stmt_first(program); !ir_stmt_none(pc); pc = ir_next_stmt(program, pc)) {
            if (!ir_stmt_bits_marked(seen, pc) || ir_stmt_op(program, pc) != static_cast<U8>(StmtOp::Label)) continue;
            if (pc == entry || pe_pred_count(pred, pc) != 0 || ir_stmt_bits_marked(phi_named, pc)) continue;
            for (IrStmtId s = ir_stmt_first(program); !ir_stmt_none(s); s = ir_next_stmt(program, s)) {
                if (ir_stmt_next(program, s) == pc) ir_set_stmt_next(program, s, ir_stmt_next(program, pc));
            }
            if (ir_routine_entry(program, routine) == pc) ir_set_routine_entry(program, routine, ir_stmt_next(program, pc));
            ir_or_stmt_flags(program, pc, FlagCompress);
        }
        U32 dense = 0;
        for (IrStmtId pc = ir_stmt_first(program); !ir_stmt_none(pc); pc = ir_next_stmt(program, pc)) {
            if (!ir_stmt_bits_marked(seen, pc) || ir_stmt_op(program, pc) != static_cast<U8>(StmtOp::Label)) continue;
            if (pe_pred_count(pred, pc) == 0 && pc != entry && !ir_stmt_bits_marked(phi_named, pc)) continue;
            Char buf[16];
            buf[0] = 'L';
            U32 n = dense++;
            U32 t = 0;
            Char tmp[12];
            if (n == 0) tmp[t++] = '0';
            while (n != 0) {
                tmp[t++] = static_cast<Char>('0' + (n % 10u));
                n /= 10u;
            }
            U32 p = 1;
            while (t != 0) buf[p++] = tmp[--t];
            SymId old = ir_stmt_dst(program, pc);
            SymId renamed = dst_intern(program, buf, p);
            ir_set_stmt_dst(program, pc, renamed);
            for (IrStmtId s = ir_stmt_first(program); !ir_stmt_none(s); s = ir_next_stmt(program, s)) {
                if (!ir_stmt_bits_marked(seen, s) || ir_stmt_op(program, s) != static_cast<U8>(StmtOp::Phi)) continue;
                for (IrArgId arg = ir_stmt_arg_first(program, s); !ir_arg_none(arg); arg = ir_stmt_arg_next(program, s, arg)) {
                    if (ir_arg_pred_name(program, arg) == old) ir_set_arg_pred_name(program, arg, renamed);
                }
            }
        }
    }
    for (IrSpriteId sprite = ir_sprite_first(program); !ir_sprite_none(sprite); sprite = ir_next_sprite(program, sprite)) {
        IrStmtId entry = ir_sprite_entry(program, sprite);
        IdBitSet* seen = id_bitset_alloc(program_arena(program));
        IdBitSet* phi_named = id_bitset_alloc(program_arena(program));
        IdMap* pred = id_map_alloc(program_arena(program));
        if (ir_stmt_bits_init(seen, program) != Status::Ok) return Status::Full;
        if (ir_stmt_bits_init(phi_named, program) != Status::Ok) return Status::Full;
        if (ir_stmt_map_init(pred, program, sizeof(U32)) != Status::Ok) return Status::Full;
        if (!ir_stmt_none(entry) && ir_stmt_list_push(stack, entry) != Status::Ok) return Status::Full;
        while (!ir_stmt_list_empty(stack)) {
            IrStmtId pc = ir_stmt_list_pop(stack);
            if (!ir_stmt_live(program, pc) || ir_stmt_bits_marked(seen, pc)) continue;
            ir_stmt_bits_mark(seen, pc);
            U8 op = ir_stmt_op(program, pc);
            if (op == static_cast<U8>(StmtOp::Jmp) && ir_stmt_live(program, ir_stmt_b_stmt(program, pc))) {
                pe_pred_inc(pred, ir_stmt_b_stmt(program, pc));
                if (ir_stmt_list_push(stack, ir_stmt_b_stmt(program, pc)) != Status::Ok) return Status::Full;
            } else if (op == static_cast<U8>(StmtOp::Br) || op == static_cast<U8>(StmtOp::If)) {
                if (ir_stmt_live(program, ir_stmt_b_stmt(program, pc))) {
                    pe_pred_inc(pred, ir_stmt_b_stmt(program, pc));
                    if (ir_stmt_list_push(stack, ir_stmt_b_stmt(program, pc)) != Status::Ok) return Status::Full;
                }
                if (ir_stmt_live(program, ir_stmt_c_stmt(program, pc))) {
                    pe_pred_inc(pred, ir_stmt_c_stmt(program, pc));
                    if (ir_stmt_list_push(stack, ir_stmt_c_stmt(program, pc)) != Status::Ok) return Status::Full;
                }
            } else if (!ir_stmt_none(ir_stmt_next(program, pc))) {
                if (ir_stmt_list_push(stack, ir_stmt_next(program, pc)) != Status::Ok) return Status::Full;
            }
            if (op == static_cast<U8>(StmtOp::Phi)) {
                for (IrArgId arg = ir_stmt_arg_first(program, pc); !ir_arg_none(arg); arg = ir_stmt_arg_next(program, pc, arg)) {
                    SymId pred_name = ir_arg_pred_name(program, arg);
                    for (IrStmtId label = ir_stmt_first(program); !ir_stmt_none(label); label = ir_next_stmt(program, label)) {
                        if (ir_stmt_op(program, label) == static_cast<U8>(StmtOp::Label) && ir_stmt_dst(program, label) == pred_name) ir_stmt_bits_mark(phi_named, label);
                    }
                }
            }
        }
        for (IrStmtId pc = ir_stmt_first(program); !ir_stmt_none(pc); pc = ir_next_stmt(program, pc)) {
            if (!ir_stmt_bits_marked(seen, pc) || ir_stmt_op(program, pc) != static_cast<U8>(StmtOp::Jmp)) continue;
            IrStmtId target = ir_stmt_b_stmt(program, pc);
            if (!ir_stmt_live(program, target) || ir_stmt_op(program, target) != static_cast<U8>(StmtOp::Label)) continue;
            IrStmtId after = ir_stmt_next(program, target);
            Bool join = ir_stmt_live(program, after) && ir_stmt_op(program, after) == static_cast<U8>(StmtOp::Phi);
            if (target == entry || pe_pred_count(pred, target) != 1 || ir_stmt_bits_marked(phi_named, target) || join) continue;
            if (!ir_stmt_live(program, after) || ir_stmt_op(program, after) != static_cast<U8>(StmtOp::Label)) continue;
            ir_set_stmt_b_stmt(program, pc, after);
            ir_or_stmt_flags(program, pc, FlagCompress);
        }
        for (IrStmtId pc = ir_stmt_first(program); !ir_stmt_none(pc); pc = ir_next_stmt(program, pc)) {
            if (!ir_stmt_bits_marked(seen, pc) || ir_stmt_op(program, pc) != static_cast<U8>(StmtOp::Label)) continue;
            if (pc == entry || pe_pred_count(pred, pc) != 0 || ir_stmt_bits_marked(phi_named, pc)) continue;
            for (IrStmtId s = ir_stmt_first(program); !ir_stmt_none(s); s = ir_next_stmt(program, s)) {
                if (ir_stmt_next(program, s) == pc) ir_set_stmt_next(program, s, ir_stmt_next(program, pc));
            }
            if (ir_sprite_entry(program, sprite) == pc) ir_set_sprite_entry(program, sprite, ir_stmt_next(program, pc));
            ir_or_stmt_flags(program, pc, FlagCompress);
        }
        U32 dense = 0;
        for (IrStmtId pc = ir_stmt_first(program); !ir_stmt_none(pc); pc = ir_next_stmt(program, pc)) {
            if (!ir_stmt_bits_marked(seen, pc) || ir_stmt_op(program, pc) != static_cast<U8>(StmtOp::Label)) continue;
            if (pe_pred_count(pred, pc) == 0 && pc != entry && !ir_stmt_bits_marked(phi_named, pc)) continue;
            Char buf[16];
            buf[0] = 'L';
            U32 n = dense++;
            U32 t = 0;
            Char tmp[12];
            if (n == 0) tmp[t++] = '0';
            while (n != 0) {
                tmp[t++] = static_cast<Char>('0' + (n % 10u));
                n /= 10u;
            }
            U32 p = 1;
            while (t != 0) buf[p++] = tmp[--t];
            SymId old = ir_stmt_dst(program, pc);
            SymId renamed = dst_intern(program, buf, p);
            ir_set_stmt_dst(program, pc, renamed);
            for (IrStmtId s = ir_stmt_first(program); !ir_stmt_none(s); s = ir_next_stmt(program, s)) {
                if (!ir_stmt_bits_marked(seen, s) || ir_stmt_op(program, s) != static_cast<U8>(StmtOp::Phi)) continue;
                for (IrArgId arg = ir_stmt_arg_first(program, s); !ir_arg_none(arg); arg = ir_stmt_arg_next(program, s, arg)) {
                    if (ir_arg_pred_name(program, arg) == old) ir_set_arg_pred_name(program, arg, renamed);
                }
            }
        }
    }
    return Status::Ok;
}

static Status pe_specialize_with(ArcState* st, const Bind* binds, U32 bind_count, const AbsVal* main_args, U32 main_argc, IrStmtId* trace, U32 cap, U32* n) noexcept {
    if (st == nullptr) return Status::BadArg;
    Program* program = arc_program(st);
    Arena* arena = arc_arena(st);
    SymTab* residual_syms = arc_residual_syms(st);
    Program* residual = arc_residual(st);
    if (program == nullptr || arena == nullptr || residual == nullptr || residual_syms == nullptr) return Status::BadArg;
    if (sym_init(residual_syms, arena) != Status::Ok) return Status::Full;
    Status inited = program_init(residual, arena, residual_syms);
    if (inited != Status::Ok) return inited;
    Pe pe{};
    pe.src = program;
    pe.dst = residual;
    pe.arena = arena;
    pe.status = Status::Ok;
    pe.emit_head = IrStmtId{};
    pe.emit_tail = IrStmtId{};
    pe.trace = trace;
    pe.trace_cap = cap;
    pe.trace_n = 0;
    pe.slots = id_map_alloc(arena);
    pe.slot_map = id_map_alloc(arena);
    pe.slot_boot = id_map_alloc(arena);
    pe.slot_boot_kind = id_map_alloc(arena);
    pe.buf_desc = id_map_alloc(arena);
    pe.residual_label = id_map_alloc(arena);
    pe.param_div = id_map_alloc(arena);
    pe.slot_div = id_map_alloc(arena);
    pe.stmt_div = id_map_alloc(arena);
    if (pe.slots == nullptr || pe.slot_map == nullptr || pe.slot_boot == nullptr || pe.slot_boot_kind == nullptr || pe.buf_desc == nullptr || pe.residual_label == nullptr || pe.param_div == nullptr || pe.slot_div == nullptr || pe.stmt_div == nullptr) return Status::Full;
    if (ir_slot_map_init(pe.slots, program, sizeof(AbsVal)) != Status::Ok) return Status::Full;
    pe.env = env_alloc(arena);
    pe.store = piece_alloc(arena);
    if (pe.env == nullptr || pe.store == nullptr) return Status::Full;
    if (env_init(pe.env, arena) != Status::Ok || piece_init(pe.store, arena) != Status::Ok) return Status::Full;
    pe.env_root = env_root_none();
    pe.piece_root = PieceRoot{};
    pe.frame_local_root = env_root_none();
    pe.frame_base = PieceAddr{};
    pe.sprite = ir_main_sprite(program);
    for (IrClassId cls = ir_class_first(program); !ir_class_none(cls); cls = ir_next_class(program, cls)) {
        if (ir_class_none(program_add_class(residual, dst_intern_src(&pe, ir_class_name(program, cls))))) return Status::Full;
    }
    for (IrBufId buf = ir_buf_first(program); !ir_buf_none(buf); buf = ir_next_buf(program, buf)) {
        IrBufId id = program_add_buf(residual, dst_intern_src(&pe, ir_buf_name(program, buf)));
        if (ir_buf_none(id)) return Status::Full;
        ir_set_buf_bt(residual, id, ir_buf_bt(program, buf));
        ir_set_buf_kind(residual, id, ir_buf_kind(program, buf));
        ir_set_buf_size(residual, id, ir_buf_size(program, buf));
    }
    PieceAddr main_frame{};
    if (pe_alloc_frame(&pe, ir_sprite_class(program, ir_main_sprite(program)), &main_frame) != Status::Ok) return Status::Full;
    if (pe_init_buffers(&pe) != Status::Ok) return Status::Full;
    pe.frame_base = main_frame;
    pe.frame_class = ir_sprite_class(program, ir_main_sprite(program));
    pe_refresh_slots(&pe);
    if (ir_slot_map_init(pe.slot_boot, program, sizeof(I64)) != Status::Ok) return Status::Full;
    if (ir_slot_map_init(pe.slot_boot_kind, program, 1) != Status::Ok) return Status::Full;
    for (IrSlotId slot = ir_slot_first(program); !ir_slot_none(slot); slot = ir_next_slot(program, slot)) {
        I64 boot = ir_slot_init_data(program, slot);
        U8 boot_kind = ir_slot_init_kind(program, slot);
        ir_slot_map_set(pe.slot_boot, slot, &boot);
        ir_slot_map_set(pe.slot_boot_kind, slot, &boot_kind);
    }
    for (U32 i = 0; i < bind_count; ++i) {
        if (!ir_slot_live(program, binds[i].slot)) return Status::BadArg;
        AbsVal bound = binds[i].is_static ? (binds[i].kind == static_cast<U8>(ValKind::Bool) ? abs_bool(binds[i].value) : abs_int(binds[i].value)) : abs_dyn(IrAtomId{});
        pe_store_addr(&pe, piece_addr_add(pe.frame_base, ir_slot_offset(program, binds[i].slot)), bound);
        pe_set_slot_val(&pe, binds[i].slot, bound);
    }
    pe_refresh_slots(&pe);
    for (IrRoutineId routine = ir_routine_first(program); !ir_routine_none(routine); routine = ir_next_routine(program, routine)) copy_routine(&pe, routine);

    program_mark_slots_indexed(residual);
    pe.slot_map = id_map_alloc(arena);
    pe.residual_unit = IrSpriteId{};
    if (pe_init_stmt_id_map(program, pe.residual_label) != Status::Ok) return Status::Full;
    pe.pred_label = IrStmtId{};
    pe.cur_label = IrStmtId{};
    pe.live_dynamic = 0;
    if (ir_param_map_init(pe.param_div, program, 1) != Status::Ok || ir_slot_map_init(pe.slot_div, program, 1) != Status::Ok || ir_stmt_map_init(pe.stmt_div, program, 1) != Status::Ok) return Status::Full;

    IrSpriteId sprite = ir_main_sprite(program);
    if (ir_sprite_param_count(program, sprite) == 0 || main_argc != program_sprite_value_argc(program, sprite)) return Status::BadArg;
    U8* main_div = static_cast<U8*>(arena_alloc(arena, main_argc + 1u, 1));
    if (main_div == nullptr) return Status::Full;
    U32 extra_n = ir_sprite_param_count(program, sprite);
    AbsVal* extras = static_cast<AbsVal*>(arena_alloc(arena, sizeof(AbsVal) * (extra_n + 1u), alignof(AbsVal)));
    if (extras == nullptr) return Status::Full;
    extras[0] = abs_frame(pe.frame_base, IrAtomId{});
    U32 value_i = 0;
    U32 p = 0;
    for (IrParamId at = ir_sprite_param_first(program, sprite); !ir_param_none(at); at = ir_sprite_param_next(program, sprite, at)) {
        if (p == 0) { p += 1; continue; }
        if (ir_param_type(program, at) == static_cast<U8>(Type::Frame)) {
            PieceAddr extra_frame{};
            if (!ir_class_live(program, ir_param_class(program, at))) return Status::BadArg;
            if (pe_alloc_frame(&pe, ir_param_class(program, at), &extra_frame) != Status::Ok) return Status::Full;
            extras[p] = abs_frame(extra_frame, IrAtomId{});
            p += 1;
            continue;
        }
        if (value_i >= main_argc || main_args == nullptr) return Status::BadArg;
        extras[p] = main_args[value_i];
        if (ir_param_bt(program, at) == static_cast<U8>(BindTime::Static) && !abs_static(main_args[value_i])) return Status::BadArg;
        if (ir_param_bt(program, at) == static_cast<U8>(BindTime::Dynamic) || !abs_static(main_args[value_i])) main_div[value_i] = static_cast<U8>(BindTime::Dynamic);
        else main_div[value_i] = static_cast<U8>(BindTime::Static);
        if (main_div[value_i] == static_cast<U8>(BindTime::Dynamic)) {
            extras[p] = abs_dyn(main_args[value_i].atom);
            pe.live_dynamic = 1;
        }
        ++value_i;
        p += 1;
    }
    if (value_i != main_argc) return Status::BadArg;
    Status divided = program_division(st, main_div, main_argc, pe.param_div, pe.slot_div, pe.stmt_div);
    if (divided != Status::Ok) return divided;
    for (IrStmtId stmt = ir_stmt_first(program); !ir_stmt_none(stmt); stmt = ir_next_stmt(program, stmt)) {
        U8 stmt_bt = 0;
        ir_stmt_map_get(pe.stmt_div, stmt, &stmt_bt);
        if (stmt_bt == static_cast<U8>(BindTime::Dynamic)) pe.live_dynamic = 1;
    }
    for (IrSlotId slot = ir_slot_first(program); !ir_slot_none(slot); slot = ir_next_slot(program, slot)) {
        if (ir_slot_sprite(program, slot) != sprite) continue;
        if (ir_slot_bt(program, slot) != static_cast<U8>(BindTime::Static)) continue;
        Bool bound_static = false;
        for (U32 b = 0; b < bind_count; ++b) {
            if (!binds[b].is_static) continue;
            if (binds[b].slot == slot) bound_static = true;
        }
        if (!bound_static) {
            // A static slot may keep its constant initializer.
        }
    }
    pe.pc = IrStmtId{};
    pe.mode = 0;
    pe.kont_n = 0;
    pe_reserve_sprite(&pe, sprite, extras, extra_n);
    Status driven = pe_drive(&pe);
    if (driven != Status::Ok && pe.status == Status::Ok) pe.status = driven;
    ir_set_main_sprite(residual, program_find_sprite(residual, dst_find(residual, "main", 4)));
    program_mark_slots_indexed(residual);
    if (pe.status != Status::Ok) return pe.status;
    Status laid = residual_layout_classes(st);
    if (laid != Status::Ok) return laid;
    Status compressed = compress_residual(residual);
    if (compressed != Status::Ok) return compressed;
    Status labels = residual_resolve_labels(st, nullptr);
    if (labels != Status::Ok) return labels;
#if defined(PE_DEBUG)
    Status checked = residual_typecheck(st, nullptr);
    if (checked != Status::Ok) return checked;
#endif
    if (n != nullptr) *n = pe.trace_n;
    return residual_validate(st);
}

Status pe_specialize_trace(ArcState* st, const Bind* binds, U32 bind_count, const AbsVal* main_args, U32 main_argc, IrStmtId* trace, U32 cap, U32* n) noexcept {
    if (st == nullptr) return Status::BadArg;
    return pe_specialize_with(st, binds, bind_count, main_args, main_argc, trace, cap, n);
}

Status pe_specialize(ArcState* st, const Bind* binds, U32 bind_count, const AbsVal* main_args, U32 main_argc) noexcept {
    return pe_specialize_trace(st, binds, bind_count, main_args, main_argc, nullptr, 0, nullptr);
}

} // namespace pe
