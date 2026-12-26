#include "pe/api.hpp"
#include "pe/env.hpp"
#include "pe/bta.hpp"
#include "pe/num.hpp"
#include "pe/parse.hpp"
#include "pe/peval.hpp"
#include "pe/piece.hpp"
#include "pe/ir_gen.hpp"
#include "pe/sym.hpp"
#include "pe/step.hpp"

namespace pe {

struct AbsLocal {
    SymId name;
    AbsVal val;
};

struct PePoint {
    EnvRoot env_root;
    U32 piece_root;
    U32 frame_base;
    U32 frame_class;
    EnvRoot frame_local_root;
};

struct Pe {
    const Program* src;
    Program* dst;
    Arena* arena;
    Env env;
    PieceTable store;
    EnvRoot env_root;
    U32 piece_root;
    U32 frame_base;
    EnvRoot frame_local_root;
    U32* frame_bases;
    U32* frame_classes;
    U32 frame_count;
    U32 frame_cap;
    U32 frame_class;
    U32 sprite;
    U32 residual_unit;
    U32* slot_map;
    I64* slot_boot;
    U8* slot_boot_kind;
    AbsVal* slots;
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
    U32 unfold_routine[32];
    U32 unfold_n;
    U32 pred_label;
    U32 cur_label;
    U8 live_dynamic;
    U8 jumped;
    U8 mem_dirty;
    U8 buf_dirty;
    U32* buf_desc;
    U32 buf_desc_n;
    IrAtomId* store_atom;
    U32 store_atom_n;
    U32* residual_label;
    U8* param_div;
    U8* slot_div;
    U8* stmt_div;
    Status status;
    U32 pc;
    U8 mode;
    U32* trace;
    U32 trace_n;
    U32 trace_cap;
    struct PeKont* kont;
    U32 kont_n;
    U32 kont_cap;
    AbsVal yielded;
    U32 yield_dst;
    U32 yield_next;
    Bool residualize;
    U32 routine_saved_locals;
    U32 routine_saved_head;
    U32 routine_saved_tail;
    U32 routine_saved_stmt;
    U32 routine_saved_arg;
    U32 routine_saved_atom;
    U32 routine_saved_pred;
    U32 routine_saved_cur;
    U8 routine_saved_jumped;
    PePoint routine_saved_point;
    U32 active_routine;
    struct PePendingUnit* pending_unit;
    U32 pending_unit_n;
    U32 pending_unit_cap;
    U32 pending_unit_head;
    struct PePendingBlock* pending_block;
    U32 pending_block_n;
    U32 pending_block_cap;
    U32 pending_block_head;
    U8* marked_unit;
    U32* share_routine;
    U32* share_hash;
    U32* share_atom;
    U32 share_n;
    U32 share_cap;
};

enum class PeKontOp : U8 { SpriteFinish = 0, RoutineFinish = 1, BranchElse = 2, BranchJoin = 3, TailEmit = 4, FrameEmit = 5, CallFinish = 6, BlockFinish = 7 };

enum class PePendingKind : U8 { Unit = 0, Block = 1 };

struct PePendingUnit {
    U32 sprite;
    U32 residual;
    AbsVal* extras;
    U32 extra_n;
    AbsVal* slots;
    PePoint point;
    U32 frame_count;
};

struct PePendingBlock {
    U32 sprite;
    U32 residual;
    U32 pc;
    U32 patch_stmt;
    U8 patch_side;
    PePoint point;
    U32* slot_map;
    IrStmtId emit_head;
    IrStmtId emit_tail;
    U32 pred_label;
    U32 cur_label;
    U32 local_count;
    U8 live_dynamic;
    U8 jumped;
    U32* residual_label;
};

struct PeKont {
    U8 op;
    U8 is_br;
    PePoint point;
    U32 sprite;
    U32 residual;
    U32 saved_sprite;
    U32 saved_locals;
    U32 saved_residual;
    U32* saved_map;
    U32* label_copy;
    U32 saved_head;
    U32 saved_tail;
    U32 saved_pred;
    U32 then_pc;
    U32 else_pc;
    AbsVal cond;
    AbsVal* extras;
    U32 extra_n;
    SymId dst_name;
    U32 next_pc;
    U32 frame_pc;
    U32 saved_stmt;
    U32 saved_arg;
    U32 saved_atom;
    U32 saved_share;
    U32 saved_cur;
    U8 saved_jumped;
    U8 saved_mode;
    U8 saved_residualize;
    U8 call_type;
    U32 routine;
};

static Bool div_static_stmt(const Pe* pe, U32 pc) noexcept {
    if (pe->src != nullptr && pc < pe->src->stmt_count && stmt_has_flag(pe->src->stmt_flags[pc], FlagGeneralize)) return false;
    if (pe->src != nullptr && pc < pe->src->stmt_count && stmt_has_flag(pe->src->stmt_flags[pc], FlagStatic)) return true;
    return pe->stmt_div != nullptr && pc < pe->src->stmt_count && pe->stmt_div[pc] == static_cast<U8>(BindTime::Static);
}

static Bool pe_label_dynamic_ctrl(Pe* pe, U32 label) noexcept {
    U8* seen = static_cast<U8*>(arena_alloc(pe->arena, pe->src->stmt_count + 1u, 1));
    if (seen == nullptr) return true;
    mem_set(seen, 0, pe->src->stmt_count);
    U32 pc = label;
    if (pc < pe->src->stmt_count && pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::Label)) pc = pe->src->stmt_next[pc];
    while (pc < pe->src->stmt_count && !seen[pc]) {
        seen[pc] = 1;
        U8 op = pe->src->stmt_op[pc];
        if (op == static_cast<U8>(StmtOp::Phi) && !stmt_has_flag(pe->src->stmt_flags[pc], FlagGeneralize) && !div_static_stmt(pe, pc)) return true;
        if (op == static_cast<U8>(StmtOp::If) || op == static_cast<U8>(StmtOp::Br)) return !div_static_stmt(pe, pc);
        if (op == static_cast<U8>(StmtOp::Halt) || op == static_cast<U8>(StmtOp::Return) || op == static_cast<U8>(StmtOp::Tail) || op == static_cast<U8>(StmtOp::TailFrame)) return false;
        if (op == static_cast<U8>(StmtOp::Jmp)) {
            pc = pe->src->stmt_b[pc];
            if (pc < pe->src->stmt_count && pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::Label)) pc = pe->src->stmt_next[pc];
            continue;
        }
        pc = pe->src->stmt_next[pc];
    }
    return false;
}

static Bool div_static_param(const Pe* pe, U32 at) noexcept {
    return pe->param_div != nullptr && at < pe->src->param_count && pe->param_div[at] == static_cast<U8>(BindTime::Static);
}

static Bool div_static_slot(const Pe* pe, U32 slot) noexcept {
    return pe->slot_div != nullptr && slot < pe->src->slot_count && pe->slot_div[slot] == static_cast<U8>(BindTime::Static);
}

static U32 hash_mix(U32 h, U32 v) noexcept {
    h ^= v + 0x9e3779b9u + (h << 6) + (h >> 2);
    return h;
}

static Bool abs_static(AbsVal v) noexcept { return v.op == static_cast<U8>(AbsOp::StaticInt) || v.op == static_cast<U8>(AbsOp::StaticBool); }

static Bool pe_value_static(AbsVal v) noexcept {
    return abs_static(v) || v.op == static_cast<U8>(AbsOp::Frame);
}

static Bool pe_safety_static(Pe* pe, U32 pc, AbsVal v) noexcept {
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

static AbsVal abs_frame(U32 instance, IrAtomId atom) noexcept {
    AbsVal v{};
    v.op = static_cast<U8>(AbsOp::Frame);
    v.atom = atom;
    v.payload = static_cast<I64>(instance);
    return v;
}

static Bool abs_frame_known(AbsVal v) noexcept { return v.op == static_cast<U8>(AbsOp::Frame) && v.payload >= 0; }

static SymId dst_intern(Program* dst, const Char* text, U32 len) noexcept {
    if (dst == nullptr || dst->syms == nullptr || text == nullptr) return SymId{0xffffffffu};
    return sym_intern(dst->syms, text, len);
}

static SymId dst_find(const Program* dst, const Char* text, U32 len) noexcept {
    if (dst == nullptr || dst->syms == nullptr || text == nullptr) return SymId{0xffffffffu};
    return sym_find(dst->syms, text, len);
}

static SymId dst_intern_src(Pe* pe, SymId src_name) noexcept {
    const Program* src = pe->src;
    if (src == nullptr || src->syms == nullptr || sym_none(src_name)) return SymId{0xffffffffu};
    if (sym_index(src->syms, src_name) == id_none()) return SymId{0xffffffffu};
    return dst_intern(pe->dst, sym_text(src->syms, src_name), sym_len(src->syms, src_name));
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

static U32 pe_slot_key(U32 slot) noexcept { return 0x40000000u + slot; }

static Cell abs_cell(AbsVal v) noexcept;
static AbsVal cell_abs(Cell cell) noexcept;
static Void pe_note_atom(Pe* pe, U32 addr, IrAtomId atom) noexcept;
static IrAtomId pe_atom_at(const Pe* pe, U32 addr) noexcept;
static AbsVal pe_load_slot(Pe* pe, U32 slot, SymId frame_name) noexcept;
static Void pe_store_addr(Pe* pe, U32 slot, AbsVal v) noexcept;
static Void pe_refresh_slots(Pe* pe) noexcept;
static PePoint pe_save_point(Pe* pe) noexcept;
static Void pe_restore_point(Pe* pe, PePoint point) noexcept;
static IrAtomId pe_slot_atom(Pe* pe, U32 src_slot, SymId frame_name) noexcept;
static IrAtomId pe_dst_frame_atom(Pe* pe) noexcept;

static AbsVal local_get(Pe* pe, SymId name) noexcept {
    StoreAddr found = env_find(&pe->env, pe->env_root, env_key(name_key(name)));
    U32 addr = found.idx;
    if (store_addr_none(found)) {
        pe->status = Status::Runtime;
        return abs_int(0);
    }
    Cell cell{};
    if (piece_get(&pe->store, pe->piece_root, addr, &cell) != Status::Ok) {
        pe->status = Status::Runtime;
        return abs_int(0);
    }
    AbsVal v = cell_abs(cell);
    if (!abs_static(v)) v.atom = pe_atom_at(pe, addr);
    StoreAddr inst = env_find(&pe->env, pe->frame_local_root, env_key(name_key(name)));
    if (!store_addr_none(inst)) return abs_frame(inst.idx, v.atom);
    return v;
}

static Void local_set(Pe* pe, SymId name, AbsVal val) noexcept {
    U32 addr = 0;
    EnvRoot next = EnvRoot{0xffffffffu};
    AbsVal stored = val;
    if (val.op == static_cast<U8>(AbsOp::Frame)) {
        if (ir_atom_none(stored.atom)) stored.atom = program_add_local(pe->dst, dst_intern_src(pe, name));
        stored.op = static_cast<U8>(AbsOp::Dynamic);
        if (env_insert(&pe->env, pe->frame_local_root, env_key(name_key(name)), store_addr(static_cast<U32>(val.payload < 0 ? 0 : val.payload)), &next) != Status::Ok) {
            pe->status = Status::Full;
            return;
        }
        pe->frame_local_root = next;
    }
    U32 piece_next = id_none();
    if (piece_push(&pe->store, pe->piece_root, abs_cell(stored), &piece_next, &addr) != Status::Ok) {
        pe->status = Status::Full;
        return;
    }
    pe->piece_root = piece_next;
    pe_note_atom(pe, addr, stored.atom);
    if (env_insert(&pe->env, pe->env_root, env_key(name_key(name)), store_addr(addr), &next) != Status::Ok) {
        pe->status = Status::Full;
        return;
    }
    pe->env_root = next;
    pe->local_count += 1;
}

static Status pe_bind_sprite_slots(Pe* pe, U32 sprite) noexcept {
    for (U32 i = 0; i < pe->src->slot_count; ++i) {
        if (pe->src->slot_sprite[i] != sprite) continue;
        EnvRoot next = EnvRoot{0xffffffffu};
        if (env_insert(&pe->env, pe->env_root, env_key(pe_slot_key(i)), store_addr(pe->frame_base + pe->src->slot_offset[i]), &next) != Status::Ok) return Status::Full;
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

static AbsVal eval_src_atom(Pe* pe, U32 atom) noexcept {
    const Program* src = pe->src;
    if (atom >= src->atom_count) {
        pe->status = Status::Runtime;
        return abs_int(0);
    }
    U8 op = src->atom_op[atom];
    I64 payload = src->atom_payload[atom];
    if (op == static_cast<U8>(AtomOp::Int) || op == static_cast<U8>(AtomOp::Float)) return abs_scalar(payload, src->atom_kind[atom]);
    if (op == static_cast<U8>(AtomOp::Bool)) return abs_bool(payload);
    if (op == static_cast<U8>(AtomOp::Local)) return local_get(pe, src->atom_name[atom]);
    if (op == static_cast<U8>(AtomOp::Slot)) {
        U32 slot = static_cast<U32>(payload);
        if (slot >= src->slot_count) {
            pe->status = Status::Runtime;
            return abs_int(0);
        }
        if (src->slot_sprite[slot] != pe->sprite) {
            pe->status = Status::Runtime;
            return abs_int(0);
        }
        return pe_load_slot(pe, slot, src->atom_frame[atom]);
    }
    pe->status = Status::Runtime;
    return abs_int(0);
}

static Bool pe_buf_atom(Pe* pe, U32 atom, U32* id) noexcept {
    if (atom >= pe->src->atom_count || pe->src->atom_op[atom] != static_cast<U8>(AtomOp::Buf)) return false;
    U32 buf = static_cast<U32>(pe->src->atom_payload[atom]);
    if (buf >= pe->src->buf_count) return false;
    *id = buf;
    return true;
}

static Status pe_buf_read_desc(Pe* pe, U32 buf, I64* base, I64* len) noexcept {
    if (buf >= pe->buf_desc_n) return Status::Runtime;
    Cell b{};
    Cell n{};
    if (piece_get(&pe->store, pe->piece_root, pe->buf_desc[buf], &b) != Status::Ok) return Status::Runtime;
    if (piece_get(&pe->store, pe->piece_root, pe->buf_desc[buf] + 1u, &n) != Status::Ok) return Status::Runtime;
    *base = b.data;
    *len = n.data;
    return Status::Ok;
}

static Status pe_buf_write_desc(Pe* pe, U32 buf, I64 base, I64 len) noexcept {
    if (buf >= pe->buf_desc_n) return Status::Runtime;
    U32 next = id_none();
    Cell b{base, static_cast<U8>(AbsOp::StaticInt)};
    Cell n{len, static_cast<U8>(AbsOp::StaticInt)};
    if (piece_set(&pe->store, pe->piece_root, pe->buf_desc[buf], b, &next) != Status::Ok) return Status::Full;
    pe->piece_root = next;
    if (piece_set(&pe->store, pe->piece_root, pe->buf_desc[buf] + 1u, n, &next) != Status::Ok) return Status::Full;
    pe->piece_root = next;
    return Status::Ok;
}

static Status pe_buf_read_born(Pe* pe, U32 buf, I64* born) noexcept {
    if (buf >= pe->buf_desc_n) return Status::Runtime;
    Cell v{};
    if (piece_get(&pe->store, pe->piece_root, pe->buf_desc[buf] + 2u, &v) != Status::Ok) return Status::Runtime;
    *born = v.data;
    return Status::Ok;
}

static Status pe_buf_write_born(Pe* pe, U32 buf, I64 born) noexcept {
    if (buf >= pe->buf_desc_n) return Status::Runtime;
    U32 next = id_none();
    Cell v{born, static_cast<U8>(AbsOp::StaticInt)};
    if (piece_set(&pe->store, pe->piece_root, pe->buf_desc[buf] + 2u, v, &next) != Status::Ok) return Status::Full;
    pe->piece_root = next;
    return Status::Ok;
}

static Status pe_buf_push_zeros(Pe* pe, U32 n, U32* base) noexcept {
    U32 start = piece_length(&pe->store, pe->piece_root);
    for (U32 i = 0; i < n; ++i) {
        U32 addr = 0;
        U32 next = id_none();
        Cell zero{0, static_cast<U8>(AbsOp::StaticInt)};
        if (piece_push(&pe->store, pe->piece_root, zero, &next, &addr) != Status::Ok || addr != start + i) return Status::Full;
        pe->piece_root = next;
    }
    *base = start;
    return Status::Ok;
}

static Status pe_buf_lazy_init(Pe* pe, U32 buf) noexcept {
    if (buf >= pe->src->buf_count || pe->src->buf_kind[buf] != static_cast<U8>(BufKind::Lazy)) return Status::Runtime;
    I64 born = 0;
    I64 base = -1;
    I64 len = 0;
    if (pe_buf_read_born(pe, buf, &born) != Status::Ok || pe_buf_read_desc(pe, buf, &base, &len) != Status::Ok) return Status::Runtime;
    if (base >= 0) return Status::Ok;
    if (born != 0) return Status::Runtime;
    U32 neu = 0;
    U32 size = pe->src->buf_size[buf];
    if (pe_buf_push_zeros(pe, size, &neu) != Status::Ok) return Status::Full;
    if (pe_buf_write_desc(pe, buf, static_cast<I64>(neu), static_cast<I64>(size)) != Status::Ok) return Status::Runtime;
    if (pe_buf_write_born(pe, buf, 1) != Status::Ok) return Status::Runtime;
    return Status::Ok;
}

static Status pe_buf_touch(Pe* pe, U32 buf) noexcept {
    I64 base = -1;
    I64 len = 0;
    if (pe_buf_read_desc(pe, buf, &base, &len) != Status::Ok) return Status::Runtime;
    if (base >= 0) return Status::Ok;
    return pe_buf_lazy_init(pe, buf);
}

static Status pe_init_buffers(Pe* pe) noexcept {
    pe->buf_desc_n = pe->src->buf_count;
    pe->buf_desc = static_cast<U32*>(arena_alloc(pe->arena, sizeof(U32) * (pe->buf_desc_n + 1u), 4));
    if (pe->buf_desc == nullptr) return Status::Full;
    for (U32 i = 0; i < pe->buf_desc_n; ++i) {
        U32 desc = piece_length(&pe->store, pe->piece_root);
        U32 addr = 0;
        U32 next = id_none();
        Cell unalloc{-1, static_cast<U8>(AbsOp::StaticInt)};
        Cell zero{0, static_cast<U8>(AbsOp::StaticInt)};
        if (piece_push(&pe->store, pe->piece_root, unalloc, &next, &addr) != Status::Ok || addr != desc) return Status::Full;
        pe->piece_root = next;
        if (piece_push(&pe->store, pe->piece_root, zero, &next, &addr) != Status::Ok || addr != desc + 1u) return Status::Full;
        pe->piece_root = next;
        if (piece_push(&pe->store, pe->piece_root, zero, &next, &addr) != Status::Ok || addr != desc + 2u) return Status::Full;
        pe->piece_root = next;
        pe->buf_desc[i] = desc;
        if (pe->src->buf_kind[i] != static_cast<U8>(BufKind::Fixed)) continue;
        U32 neu = 0;
        U32 size = pe->src->buf_size[i];
        if (pe_buf_push_zeros(pe, size, &neu) != Status::Ok) return Status::Full;
        if (pe_buf_write_desc(pe, i, static_cast<I64>(neu), static_cast<I64>(size)) != Status::Ok) return Status::Runtime;
        if (pe_buf_write_born(pe, i, 1) != Status::Ok) return Status::Runtime;
    }
    return Status::Ok;
}

static Bool pe_buf_index(Pe* pe, U32 buf, AbsVal off, U32* at) noexcept {
    I64 base = -1;
    I64 len = 0;
    if (!abs_static(off) || off.payload < 0) return false;
    if (pe_buf_touch(pe, buf) != Status::Ok) return false;
    if (pe_buf_read_desc(pe, buf, &base, &len) != Status::Ok) return false;
    if (base < 0 || off.payload >= len) return false;
    *at = static_cast<U32>(base) + static_cast<U32>(off.payload);
    return true;
}

static Cell abs_cell(AbsVal v) noexcept {
    Cell cell{};
    cell.kind = v.op;
    if (v.op == static_cast<U8>(AbsOp::StaticInt) && v.pad[0] != static_cast<U8>(ValKind::Int)) cell.kind = static_cast<U8>(64u + v.pad[0]);
    cell.data = abs_static(v) ? v.payload : 0;
    return cell;
}

static Void pe_note_atom(Pe* pe, U32 addr, IrAtomId atom) noexcept {
    if (pe == nullptr) return;
    if (addr >= pe->store_atom_n) {
        U32 cap = pe->store_atom_n == 0 ? 8u : pe->store_atom_n;
        while (cap <= addr) cap *= 2u;
        IrAtomId* next = static_cast<IrAtomId*>(arena_alloc(pe->arena, sizeof(IrAtomId) * cap, 4));
        if (next == nullptr) { pe->status = Status::Full; return; }
        for (U32 i = 0; i < pe->store_atom_n; ++i) next[i] = pe->store_atom[i];
        for (U32 i = pe->store_atom_n; i < cap; ++i) next[i] = IrAtomId{};
        pe->store_atom = next;
        pe->store_atom_n = cap;
    }
    pe->store_atom[addr] = atom;
}

static IrAtomId pe_atom_at(const Pe* pe, U32 addr) noexcept {
    if (pe == nullptr || pe->store_atom == nullptr || addr >= pe->store_atom_n) return IrAtomId{};
    return pe->store_atom[addr];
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
    return v;
}

static Bool pe_slot_addr_on_frame(Pe* pe, U32 slot, SymId frame_name, U32* addr) noexcept {
    if (slot >= pe->src->slot_count || pe->src->slot_sprite[slot] != pe->sprite || sym_none(frame_name)) return false;
    AbsVal frame = local_get(pe, frame_name);
    if (pe->status != Status::Ok || !abs_frame_known(frame)) return false;
    U32 inst = static_cast<U32>(frame.payload);
    if (inst >= pe->frame_count || pe->frame_classes[inst] != pe->src->slot_class[slot]) return false;
    *addr = pe->frame_bases[inst] + pe->src->slot_offset[slot];
    return true;
}

static Bool pe_frame_instance_known(Pe* pe, SymId frame_name) noexcept {
    if (sym_none(frame_name)) return false;
    AbsVal frame = local_get(pe, frame_name);
    return pe->status == Status::Ok && abs_frame_known(frame);
}

static AbsVal pe_load_slot(Pe* pe, U32 slot, SymId frame_name) noexcept {
    if (slot >= pe->src->slot_count || pe->src->slot_sprite[slot] != pe->sprite || sym_none(frame_name)) {
        pe->status = Status::Runtime;
        return abs_int(0);
    }
    if (!pe_frame_instance_known(pe, frame_name)) {
        if (pe->status != Status::Ok) return abs_int(0);
        return abs_dyn(pe_slot_atom(pe, slot, frame_name));
    }
    U32 addr = id_none();
    if (!pe_slot_addr_on_frame(pe, slot, frame_name, &addr)) {
        pe->status = Status::Runtime;
        return abs_int(0);
    }
    Cell cell{};
    if (piece_get(&pe->store, pe->piece_root, addr, &cell) != Status::Ok) {
        pe->status = Status::Runtime;
        return abs_int(0);
    }
    AbsVal v = cell_abs(cell);
    if (!abs_static(v)) v.atom = pe_atom_at(pe, addr);
    if (!abs_static(v) && ir_atom_none(v.atom)) v.atom = pe_slot_atom(pe, slot, frame_name);
    return v;
}

static Void pe_store_addr(Pe* pe, U32 slot, AbsVal v) noexcept {
    U32 next = id_none();
    if (piece_set(&pe->store, pe->piece_root, slot, abs_cell(v), &next) != Status::Ok) {
        pe->status = Status::Full;
        return;
    }
    pe->piece_root = next;
    pe_note_atom(pe, slot, v.atom);
}

static Void pe_store_slot(Pe* pe, U32 slot, SymId frame_name, AbsVal v) noexcept {
    if (slot >= pe->src->slot_count || pe->src->slot_sprite[slot] != pe->sprite || sym_none(frame_name)) {
        pe->status = Status::Runtime;
        return;
    }
    if (!pe_frame_instance_known(pe, frame_name)) {
        if (pe->status == Status::Ok) pe->mem_dirty = 1;
        return;
    }
    U32 addr = id_none();
    if (!pe_slot_addr_on_frame(pe, slot, frame_name, &addr)) {
        pe->status = Status::Runtime;
        return;
    }
    pe_store_addr(pe, addr, v);
    if (addr == pe->frame_base + pe->src->slot_offset[slot]) pe->slots[slot] = v;
}

static U32 pe_slot_addr(Pe* pe, U32 slot) noexcept { return pe->frame_base + pe->src->slot_offset[slot]; }

static Bool pe_addr_of(Pe* pe, AbsVal addr, U32* out) noexcept {
    if (abs_frame_known(addr)) {
        U32 inst = static_cast<U32>(addr.payload);
        if (inst >= pe->frame_count) return false;
        *out = pe->frame_bases[inst];
        return true;
    }
    if (addr.op == static_cast<U8>(AbsOp::StaticInt) && addr.payload >= 0) {
        *out = static_cast<U32>(addr.payload);
        return true;
    }
    return false;
}

static Status pe_load_addr(Pe* pe, U32 addr, AbsVal* out) noexcept {
    Cell cell{};
    Status st = piece_get(&pe->store, pe->piece_root, addr, &cell);
    if (st != Status::Ok) return st;
    *out = cell_abs(cell);
    if (!abs_static(*out)) out->atom = pe_atom_at(pe, addr);
    return Status::Ok;
}

static Void pe_refresh_slots(Pe* pe) noexcept {
    for (U32 i = 0; i < pe->src->slot_count; ++i) {
        if (pe->src->slot_class[i] != pe->frame_class) {
            pe->slots[i] = abs_dyn(IrAtomId{});
            continue;
        }
        Cell cell{};
        if (piece_get(&pe->store, pe->piece_root, pe_slot_addr(pe, i), &cell) != Status::Ok) {
            pe->status = Status::Runtime;
            return;
        }
        pe->slots[i] = cell_abs(cell);
        if (!abs_static(pe->slots[i])) pe->slots[i].atom = pe_atom_at(pe, pe_slot_addr(pe, i));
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
    U32* next = static_cast<U32*>(arena_alloc(pe->arena, sizeof(U32) * cap, 4));
    U32* next_class = static_cast<U32*>(arena_alloc(pe->arena, sizeof(U32) * cap, 4));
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

static Status pe_alloc_frame(Pe* pe, U32 cls, U32* instance) noexcept {
    if (cls >= pe->src->class_count) return Status::BadArg;
    if (pe_grow_frames(pe, pe->frame_count + 1u) != Status::Ok) return Status::Full;
    U32 base = piece_length(&pe->store, pe->piece_root);
    U32 addr = 0;
    U32 next = id_none();
    if (piece_push(&pe->store, pe->piece_root, abs_cell(abs_frame(0, IrAtomId{})), &next, &addr) != Status::Ok || addr != base) return Status::Full;
    pe->piece_root = next;
    U32 field = 0;
    for (U32 i = 0; i < pe->src->slot_count; ++i) {
        if (pe->src->slot_class[i] != cls) continue;
        AbsVal init = abs_int(0);
        if (pe->src->slot_init_data != nullptr && pe->src->slot_init_kind[i] == static_cast<U8>(ValKind::Bool)) init = abs_bool(pe->src->slot_init_data[i]);
        else if (pe->src->slot_init_data != nullptr) init = abs_scalar(pe->src->slot_init_data[i], type_kind(pe->src->slot_type[i]));
        if (piece_push(&pe->store, pe->piece_root, abs_cell(init), &next, &addr) != Status::Ok || addr != base + 1u + field) return Status::Full;
        pe->piece_root = next;
        ++field;
    }
    U32 id = pe->frame_count++;
    pe->frame_bases[id] = base;
    pe->frame_classes[id] = cls;
    *instance = id;
    return Status::Ok;
}

static Void pe_enter_frame(Pe* pe, U32 instance) noexcept {
    if (instance >= pe->frame_count) {
        pe->status = Status::Runtime;
        return;
    }
    pe->frame_base = pe->frame_bases[instance];
    pe->frame_class = pe->frame_classes[instance];
    pe_refresh_slots(pe);
}

static Void pe_force_all_slots_dynamic(Pe* pe) noexcept {
    for (U32 i = 0; i < pe->src->slot_count; ++i) {
        if (pe->src->slot_class[i] != pe->frame_class) continue;
        pe_store_addr(pe, pe_slot_addr(pe, i), abs_dyn(IrAtomId{}));
        pe->slots[i] = abs_dyn(IrAtomId{});
    }
}

static Void pe_force_sprite_slots_dynamic(Pe* pe, U32 sprite) noexcept {
    for (U32 i = 0; i < pe->src->slot_count; ++i) {
        if (pe->src->slot_sprite[i] != sprite) continue;
        pe_store_addr(pe, pe_slot_addr(pe, i), abs_dyn(IrAtomId{}));
        pe->slots[i] = abs_dyn(IrAtomId{});
    }
}

static U32 pe_dst_slot(Pe* pe, U32 src_slot) noexcept {
    if (pe->slot_map == nullptr || src_slot >= pe->src->slot_count) return src_slot;
    return pe->slot_map[src_slot];
}

static IrAtomId pe_dst_frame_atom(Pe* pe) noexcept {
    if (pe->residual_unit >= pe->dst->sprite_count || pe->dst->sprite_param_count[pe->residual_unit] == 0) {
        pe->status = Status::Runtime;
        return program_add_atom(pe->dst, AtomOp::Int, 0);
    }
    SymId name = pe->dst->param_name[pe->dst->sprite_param_begin[pe->residual_unit]];
    return program_add_local(pe->dst, name);
}

static IrAtomId pe_slot_atom(Pe* pe, U32 src_slot, SymId frame_name) noexcept {
    U32 slot = pe_dst_slot(pe, src_slot);
    if (slot == id_none()) {
        pe->status = Status::Runtime;
        return program_add_atom(pe->dst, AtomOp::Int, 0);
    }
    IrAtomId atom = program_add_atom(pe->dst, AtomOp::Slot, static_cast<I64>(slot));
    program_set_atom_frame(pe->dst, atom, dst_intern_src(pe, frame_name));
    return atom;
}

static AbsVal force_dyn(Pe* pe, AbsVal v) noexcept {
    if (!abs_static(v)) return v;
    IrAtomId atom = residual_atom(pe, v);
    if (pe->pc < pe->src->stmt_count && stmt_has_flag(pe->src->stmt_flags[pe->pc], FlagLift)) {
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

static Void pe_sprite_step(Pe* pe, U32 pc);
static Void specialize_linear_stmt(Pe* pe, U32 pc) noexcept;
static Status pe_drive(Pe* pe) noexcept;
static U32 pe_begin_sprite(Pe* pe, U32 sprite, const AbsVal* extras, U32 extra_n);
static U32 pe_reserve_sprite(Pe* pe, U32 sprite, const AbsVal* extras, U32 extra_n);
static Status pe_start_pending(Pe* pe) noexcept;
static Void pe_begin_routine(Pe* pe, U32 routine, const AbsVal* args, U32 argc);
static Void pe_routine_step(Pe* pe) noexcept;
static Void pe_apply_kont(Pe* pe) noexcept;
static Status pe_enqueue_block(Pe* pe, U32 pc, U32 patch_stmt, U8 patch_side) noexcept;

static U32 key_hash(const Program* src, U32 sprite, const AbsVal* slots, const AbsVal* extras, U32 extra_n) noexcept {
    U32 h = hash_mix(2166136261u, sprite);
    for (U32 i = 0; i < src->slot_count; ++i) {
        h = hash_mix(h, slots[i].op);
        if (abs_static(slots[i])) {
            h = hash_mix(h, static_cast<U32>(slots[i].payload));
            h = hash_mix(h, static_cast<U32>(slots[i].payload >> 32));
        }
    }
    for (U32 i = 0; i < extra_n; ++i) {
        h = hash_mix(h, extras[i].op);
        if (pe_value_static(extras[i])) h = hash_mix(h, static_cast<U32>(extras[i].payload));
    }
    return h;
}

static Bool key_eq(Pe* pe, const SpecKey* key, U32 sprite, const AbsVal* extras, U32 extra_n) noexcept {
    if (key->sprite != sprite || key->extra_count != extra_n) return false;
    for (U32 i = 0; i < pe->src->slot_count; ++i) {
        Bool now_static = abs_static(pe->slots[i]);
        Bool was_static = key->static_mask[i] != 0;
        if (now_static != was_static) return false;
        if (now_static && (key->static_slot[i] != pe->slots[i].payload || key->static_slot_kind[i] != pe->slots[i].op)) return false;
    }
    for (U32 i = 0; i < extra_n; ++i) {
        Bool now_static = pe_value_static(extras[i]);
        Bool was_static = key->extra_static[i] != 0;
        if (now_static != was_static) return false;
        if (now_static && key->extra_value[i] != extras[i].payload) return false;
    }
    return true;
}

static U32 find_key(Pe* pe, U32 sprite, const AbsVal* extras, U32 extra_n) noexcept {
    U32 h = key_hash(pe->src, sprite, pe->slots, extras, extra_n);
    for (U32 i = 0; i < pe->key_count; ++i) {
        if (pe->keys[i].hash == h && key_eq(pe, &pe->keys[i], sprite, extras, extra_n)) return i;
    }
    return id_none();
}

static Status add_key(Pe* pe, U32 sprite, const AbsVal* extras, U32 extra_n, U32 residual_sprite) noexcept {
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
    key->slot_mask_words = pe->src->slot_count;
    key->static_mask = static_cast<U32*>(arena_alloc(pe->arena, sizeof(U32) * (pe->src->slot_count + 1u), 4));
    key->static_slot = static_cast<I64*>(arena_alloc(pe->arena, sizeof(I64) * (pe->src->slot_count + 1u), 8));
    key->static_slot_kind = static_cast<U8*>(arena_alloc(pe->arena, pe->src->slot_count + 1u, 1));
    key->extra_count = extra_n;
    key->extra_static = static_cast<U8*>(arena_alloc(pe->arena, extra_n + 1u, 1));
    key->extra_value = static_cast<I64*>(arena_alloc(pe->arena, sizeof(I64) * (extra_n + 1u), 8));
    key->extra_kind = static_cast<U8*>(arena_alloc(pe->arena, extra_n + 1u, 1));
    if (key->static_mask == nullptr || key->extra_static == nullptr) return Status::Full;
    for (U32 i = 0; i < pe->src->slot_count; ++i) {
        key->static_mask[i] = abs_static(pe->slots[i]) ? 1u : 0u;
        key->static_slot[i] = pe->slots[i].payload;
        key->static_slot_kind[i] = pe->slots[i].op;
    }
    for (U32 i = 0; i < extra_n; ++i) {
        key->extra_static[i] = pe_value_static(extras[i]) ? 1 : 0;
        key->extra_value[i] = extras[i].payload;
        key->extra_kind[i] = extras[i].op;
    }
    key->residual_sprite = residual_sprite;
    return Status::Ok;
}

static SymId sprite_name_for(Pe* pe, U32 src_sprite, U32 index) noexcept {
    if (index == 0 && src_sprite == pe->src->main_sprite) return dst_intern(pe->dst, "main", 4);
    Char buf[64];
    SymId src_name = pe->src->sprite_name[src_sprite];
    const Char* base = pe->src->syms == nullptr ? "" : sym_text(pe->src->syms, src_name);
    U32 src_len = pe->src->syms == nullptr ? 0 : sym_len(pe->src->syms, src_name);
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
    for (U32 i = 0; i < pe->src->slot_count; ++i) {
        if (pe->src->slot_sprite[i] != pe->sprite) continue;
        if (!abs_static(pe->slots[i])) continue;
        IrStmtId st = program_add_stmt(pe->dst, StmtOp::Store);
        U32 dst_slot = pe_dst_slot(pe, i);
        if (dst_slot == id_none()) continue;
        ir_set_stmt_slot(pe->dst, st, ir_last_slot(pe->dst));
        ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, pe->slots[i]));
        ir_set_stmt_b_atom(pe->dst, st, pe_dst_frame_atom(pe));
        chain_append(pe, st);
    }
}

static Void copy_slots_to_residual(Pe* pe) noexcept {
    pe->dst->slots_indexed = 1;
    for (U32 s = 0; s < pe->src->sprite_count; ++s) {
        // slots are global; residual uses the same slot indices.
    }
    for (U32 i = 0; i < pe->src->slot_count; ++i) {
        SymId sprite_name = dst_intern_src(pe, pe->src->sprite_name[pe->src->slot_sprite[i]]);
        SymId var_name = dst_intern_src(pe, pe->src->slot_name[i]);
        IrSpriteId sprite = program_find_sprite(pe->dst, sprite_name);
        if (ir_sprite_none(sprite)) {
            // Residual sprites are renamed; keep original owner sprite as a dummy owner for printing.
            sprite = ir_sprite_first(pe->dst);
        }
        program_add_slot(pe->dst, sprite, var_name);
        (void)sprite_name;
    }
}

static Void copy_routine(Pe* pe, U32 routine);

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

static Status pe_enqueue_unit(Pe* pe, U32 sprite, U32 residual, const AbsVal* extras, U32 extra_n) noexcept {
    if (pe_grow_pending_unit(pe) != Status::Ok) return Status::Full;
    PePendingUnit* item = &pe->pending_unit[pe->pending_unit_n++];
    item->sprite = sprite;
    item->residual = residual;
    item->extras = pe_copy_abs(pe, extras, extra_n);
    item->slots = pe_copy_abs(pe, pe->slots, pe->src->slot_count);
    item->extra_n = extra_n;
    item->point = pe_save_point(pe);
    item->frame_count = pe->frame_count;
    if (item->extras == nullptr || item->slots == nullptr) return Status::Full;
    return Status::Ok;
}

static Status pe_enqueue_block(Pe* pe, U32 pc, U32 patch_stmt, U8 patch_side) noexcept {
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

static U32 pe_reserve_sprite(Pe* pe, U32 sprite, const AbsVal* extras, U32 extra_n) {
    U32 found = find_key(pe, sprite, extras, extra_n);
    if (found != id_none()) return pe->keys[found].residual_sprite;
    U32 index = 0;
    for (U32 i = 0; i < pe->key_count; ++i) {
        if (pe->keys[i].sprite == sprite) ++index;
    }
    SymId original = dst_intern_src(pe, pe->src->sprite_name[sprite]);
    SymId name = original;
    if (pe->dst->sprite_count == 0) name = dst_intern(pe->dst, "main", 4);
    else if (!ir_sprite_none(program_find_sprite(pe->dst, original)) || !ir_routine_none(program_find_routine(pe->dst, original))) {
        U32 suffix = index;
        do {
            name = sprite_name_for(pe, sprite, suffix++);
        } while (!ir_sprite_none(program_find_sprite(pe->dst, name)) || !ir_routine_none(program_find_routine(pe->dst, name)));
    }
    IrSpriteId residual = program_add_sprite(pe->dst, name);
    ir_set_sprite_origin(pe->dst, residual, ir_sprite_first(pe->dst));
    ir_set_sprite_class(pe->dst, residual, program_find_class(pe->dst, dst_intern_src(pe, pe->src->class_name[pe->src->sprite_class[sprite]])));
    SymId owner_name = ir_sprite_name(pe->dst, residual);
    U32* slot_map = static_cast<U32*>(arena_alloc(pe->arena, sizeof(U32) * (pe->src->slot_count + 1u), 4));
    if (slot_map == nullptr) {
        pe->status = Status::Full;
        return id_none();
    }
    for (U32 i = 0; i < pe->src->slot_count; ++i) slot_map[i] = id_none();
    for (U32 i = 0; i < pe->src->slot_count; ++i) {
        if (pe->src->slot_sprite[i] != sprite) continue;
        if (program_add_slot(pe->dst, residual, dst_intern_src(pe, pe->src->slot_name[i])) != Status::Ok) {
            pe->status = Status::Full;
            return id_none();
        }
        IrSlotId dst_slot = ir_last_slot(pe->dst);
        ir_set_slot_owner_name(pe->dst, dst_slot, owner_name);
        ir_set_slot_init_data(pe->dst, dst_slot, pe->slot_boot[i]);
        ir_set_slot_init_kind(pe->dst, dst_slot, pe->slot_boot_kind[i]);
        ir_set_slot_type(pe->dst, dst_slot, pe->src->slot_type[i]);
        slot_map[i] = i;
    }
    for (U32 i = 0; i < extra_n; ++i) {
        SymId pname = dst_intern_src(pe, pe->src->param_name[pe->src->sprite_param_begin[sprite] + i]);
        program_add_param(pe->dst, pname);
        ir_set_param_type(pe->dst, ir_last_param(pe->dst), pe->src->param_type[pe->src->sprite_param_begin[sprite] + i]);
        if (pe->src->param_type[pe->src->sprite_param_begin[sprite] + i] == static_cast<U8>(Type::Frame)) {
            ir_set_param_class(pe->dst, ir_last_param(pe->dst), program_find_class(pe->dst, dst_intern_src(pe, pe->src->class_name[pe->src->param_class[pe->src->sprite_param_begin[sprite] + i]])));
        }
        ir_set_sprite_param_count(pe->dst, residual, ir_sprite_param_count(pe->dst, residual) + 1u);
    }
    if (residual != ir_sprite_first(pe->dst) && pe->sprite == sprite) {
        for (U32 i = 0; i < pe->src->slot_count; ++i) {
            if (pe->src->slot_sprite[i] != sprite) continue;
            Char buf[16];
            buf[0] = '$';
            buf[1] = 'v';
            U32 n = i;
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
            program_add_param(pe->dst, pname);
            ir_set_param_type(pe->dst, ir_last_param(pe->dst), pe->src->slot_type[i]);
            ir_set_sprite_param_count(pe->dst, residual, ir_sprite_param_count(pe->dst, residual) + 1u);
        }
    }
    if (add_key(pe, sprite, extras, extra_n, residual) != Status::Ok) {
        pe->status = Status::Full;
        return id_none();
    }
    if (pe_enqueue_unit(pe, sprite, residual, extras, extra_n) != Status::Ok) {
        pe->status = Status::Full;
        return id_none();
    }
    (void)slot_map;
    return residual;
}

static U32 pe_begin_sprite(Pe* pe, U32 sprite, const AbsVal* extras, U32 extra_n) {
    U32 found = find_key(pe, sprite, extras, extra_n);
    U32 residual = found != id_none() ? pe->keys[found].residual_sprite : pe_reserve_sprite(pe, sprite, extras, extra_n);
    if (residual == id_none() || pe->status != Status::Ok) return id_none();
    if (found == id_none()) {
        // Newly reserved units start from the pending queue.
        return residual;
    }
    if (pe->dst->sprite_entry[residual] != id_none()) return residual;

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
    pe->env_root = EnvRoot{0xffffffffu};
    pe->frame_local_root = EnvRoot{0xffffffffu};
    pe->local_count = 0;
    U32* saved_map = pe->slot_map;
    U32 saved_residual = pe->residual_unit;
    pe->slot_map = static_cast<U32*>(arena_alloc(pe->arena, sizeof(U32) * (pe->src->slot_count + 1u), 4));
    if (pe->slot_map == nullptr) {
        pe->status = Status::Full;
        pe_restore_point(pe, finish.point);
        pe->sprite = finish.saved_sprite;
        pe->local_count = finish.saved_locals;
        return id_none();
    }
    for (U32 i = 0; i < pe->src->slot_count; ++i) pe->slot_map[i] = id_none();
    if (pe_bind_sprite_slots(pe, sprite) != Status::Ok) {
        pe->status = Status::Full;
        pe_restore_point(pe, finish.point);
        pe->sprite = finish.saved_sprite;
        pe->local_count = finish.saved_locals;
        return id_none();
    }

    Bool initial_main = residual == 0 && sprite == pe->src->main_sprite;
    pe->residual_unit = residual;
    for (U32 i = 0; i < pe->src->slot_count; ++i) {
        if (pe->src->slot_sprite[i] != sprite) continue;
        SymId var_name = dst_intern_src(pe, pe->src->slot_name[i]);
        for (U32 d = 0; d < pe->dst->slot_count; ++d) {
            if (pe->dst->slot_sprite[d] == residual && pe->dst->slot_name[d] == var_name) {
                pe->slot_map[i] = d;
                break;
            }
        }
    }
    for (U32 i = 0; i < extra_n; ++i) {
        SymId pname = dst_intern_src(pe, pe->src->param_name[pe->src->sprite_param_begin[sprite] + i]);
        U32 pat = pe->src->sprite_param_begin[sprite] + i;
        if (extras[i].op == static_cast<U8>(AbsOp::Frame)) {
            IrAtomId atom = program_add_local(pe->dst, pname);
            local_set(pe, pe->src->param_name[pat], abs_frame(static_cast<U32>(extras[i].payload < 0 ? 0 : extras[i].payload), atom));
        } else if (div_static_param(pe, pat) && abs_static(extras[i])) local_set(pe, pe->src->param_name[pat], extras[i]);
        else {
            IrAtomId atom = program_add_local(pe->dst, pname);
            local_set(pe, pe->src->param_name[pat], abs_dyn(atom));
        }
    }
    Bool pass_slots = !initial_main && pe->dst->sprite_param_count[residual] > extra_n;
    if (pass_slots) {
        for (U32 i = 0; i < pe->src->slot_count; ++i) {
            if (pe->src->slot_sprite[i] != sprite) continue;
            Char buf[16];
            buf[0] = '$';
            buf[1] = 'v';
            U32 n = i;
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
        for (U32 i = 0; i < pe->src->slot_count; ++i) {
            if (pe->src->slot_sprite[i] != sprite) continue;
            Char buf[16];
            buf[0] = '$';
            buf[1] = 'v';
            U32 n = i;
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
            SymId frame_name = pe->src->param_name[pe->src->sprite_param_begin[sprite]];
            pe_store_slot(pe, i, frame_name, local_get(pe, pname));
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Store);
            ir_set_stmt_slot(pe->dst, st, pe->slot_map[i]);
            ir_set_stmt_a_atom(pe->dst, st, program_add_local(pe->dst, pname));
            ir_set_stmt_b_atom(pe->dst, st, pe_dst_frame_atom(pe));
            chain_append(pe, st);
        }
    }
    emit_store_static_slots(pe);
    pe->pred_label = id_none();
    pe->cur_label = id_none();
    pe->jumped = 0;
    U32* saved_labels = pe->residual_label;
    U32* label_copy = static_cast<U32*>(arena_alloc(pe->arena, sizeof(U32) * (pe->src->stmt_count + 1u), 4));
    if (label_copy == nullptr) {
        pe->status = Status::Full;
        return id_none();
    }
    if (saved_labels != nullptr) {
        for (U32 i = 0; i < pe->src->stmt_count; ++i) label_copy[i] = saved_labels[i];
    }
    for (U32 i = 0; i < extra_n; ++i) {
        if (!abs_static(extras[i]) && extras[i].op != static_cast<U8>(AbsOp::Frame)) pe->live_dynamic = 1;
    }
    if (pe->residual_label != nullptr) {
        for (U32 i = 0; i < pe->src->stmt_count; ++i) pe->residual_label[i] = id_none();
    }
    finish.residual = residual;
    finish.sprite = sprite;
    finish.label_copy = label_copy;
    if (pe_push_kont(pe, finish) != Status::Ok) {
        pe->status = Status::Full;
        return id_none();
    }
    pe->mode = 0;
    pe->pc = pe->src->sprite_entry[sprite];
    return residual;
}

static AbsVal emit_residual_call(Pe* pe, U32 routine, const AbsVal* args, U32 argc) noexcept {
    IrAtomId* atoms = static_cast<IrAtomId*>(arena_alloc(pe->arena, sizeof(IrAtomId) * (argc + 1u), 4));
    if (atoms == nullptr) {
        pe->status = Status::Full;
        return abs_dyn(IrAtomId{});
    }
    U32 hash = hash_mix(2166136261u, routine);
    for (U32 a = 0; a < argc; ++a) {
        atoms[a] = residual_atom(pe, force_dyn(pe, args[a]));
        hash = hash_mix(hash, args[a].op);
        hash = hash_mix(hash, static_cast<U32>(args[a].payload));
        hash = hash_mix(hash, args[a].atom);
        hash = hash_mix(hash, atoms[a]);
    }
    Bool touches_mem = false;
    U8* seen = static_cast<U8*>(arena_alloc(pe->arena, pe->src->stmt_count + 1u, 1));
    U32* stack = static_cast<U32*>(arena_alloc(pe->arena, sizeof(U32) * (pe->src->stmt_count + 1u), 4));
    if (seen == nullptr || stack == nullptr) {
        pe->status = Status::Full;
        return abs_dyn(IrAtomId{});
    }
    mem_set(seen, 0, pe->src->stmt_count);
    U32 sp = 0;
    if (routine < pe->src->routine_count) stack[sp++] = pe->src->routine_entry[routine];
    while (sp != 0) {
        U32 pc = stack[--sp];
        if (pc == id_none() || pc >= pe->src->stmt_count || seen[pc]) continue;
        seen[pc] = 1;
        U8 op = pe->src->stmt_op[pc];
        if (op == static_cast<U8>(StmtOp::Load) || op == static_cast<U8>(StmtOp::Store) || op == static_cast<U8>(StmtOp::AddrStore) || op == static_cast<U8>(StmtOp::Alloc) || op == static_cast<U8>(StmtOp::Frame) || op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufFree) || op == static_cast<U8>(StmtOp::BufRealloc) || op == static_cast<U8>(StmtOp::Call)) touches_mem = true;
        if (op == static_cast<U8>(StmtOp::Jmp) && pe->src->stmt_b[pc] < pe->src->stmt_count) stack[sp++] = pe->src->stmt_b[pc];
        else if (op == static_cast<U8>(StmtOp::Br) || op == static_cast<U8>(StmtOp::If)) {
            if (pe->src->stmt_b[pc] < pe->src->stmt_count) stack[sp++] = pe->src->stmt_b[pc];
            if (pe->src->stmt_c[pc] < pe->src->stmt_count) stack[sp++] = pe->src->stmt_c[pc];
        } else if (pe->src->stmt_next[pc] != id_none()) stack[sp++] = pe->src->stmt_next[pc];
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
    ir_set_stmt_c_atom(pe->dst, st, routine);
    ir_set_stmt_type(pe->dst, st, pe->src->routine_result[routine]);
    ir_set_stmt_arg_begin(pe->dst, st, ir_arg_cursor(pe->dst));
    for (U32 a = 0; a < argc; ++a) program_add_arg(pe->dst, atoms[a]);
    ir_set_stmt_arg_count(pe->dst, st, argc);
    chain_append(pe, st);
    IrAtomId atom = program_add_local(pe->dst, tmp);
    if (pe->share_n == pe->share_cap) {
        U32 cap = pe->share_cap == 0 ? 8u : pe->share_cap * 2u;
        U32* routines = static_cast<U32*>(arena_alloc(pe->arena, sizeof(U32) * cap, 4));
        U32* hashes = static_cast<U32*>(arena_alloc(pe->arena, sizeof(U32) * cap, 4));
        U32* shared = static_cast<U32*>(arena_alloc(pe->arena, sizeof(U32) * cap, 4));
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

static Void pe_begin_routine(Pe* pe, U32 routine, const AbsVal* args, U32 argc) {
    if (pe->pc < pe->src->stmt_count && stmt_has_flag(pe->src->stmt_flags[pe->pc], FlagResidualCall)) {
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
    finish.saved_stmt = pe->dst->stmt_count;
    finish.saved_arg = pe->dst->arg_count;
    finish.saved_atom = pe->dst->atom_count;
    finish.saved_share = pe->share_n;
    finish.saved_pred = pe->pred_label;
    finish.saved_cur = pe->cur_label;
    finish.saved_jumped = pe->jumped;
    finish.saved_mode = pe->mode;
    finish.saved_residualize = pe->residualize ? 1 : 0;
    finish.routine = routine;
    finish.extras = const_cast<AbsVal*>(args);
    finish.extra_n = argc;
    pe->env_root = EnvRoot{0xffffffffu};
    pe->local_count = 0;
    pe->pred_label = id_none();
    pe->cur_label = id_none();
    pe->jumped = 0;
    pe->residualize = false;
    pe->active_routine = routine;
    for (U32 a = 0; a < argc; ++a) local_set(pe, pe->src->param_name[pe->src->routine_param_begin[routine] + a], args[a]);
    if (pe_push_kont(pe, finish) != Status::Ok) {
        pe->status = Status::Full;
        return;
    }
    pe->mode = 1;
    pe->pc = pe->src->routine_entry[routine];
}

static Void pe_routine_step(Pe* pe) noexcept {
    U32 pc = pe->pc;
    if (pc == id_none() || pe->status != Status::Ok) return;
    U8 op = pe->src->stmt_op[pc];
    if (op == static_cast<U8>(StmtOp::Return)) {
        pe->yielded = eval_src_atom(pe, pe->src->stmt_a[pc]);
        if (!pe_safety_static(pe, pc, pe->yielded)) {
            pe->pc = id_none();
            return;
        }
        pe->pc = id_none();
        return;
    }
    if (op == static_cast<U8>(StmtOp::Label)) {
        if (!pe->jumped) pe->pred_label = pe->cur_label;
        pe->jumped = 0;
        pe->cur_label = pc;
        pe->pc = pe->src->stmt_next[pc];
        return;
    }
    if (op == static_cast<U8>(StmtOp::Jmp)) {
        pe->pred_label = pe->cur_label;
        pe->jumped = 1;
        pe->pc = pe->src->stmt_b[pc];
        return;
    }
    if (op == static_cast<U8>(StmtOp::Br)) {
        AbsVal cond = eval_src_atom(pe, pe->src->stmt_a[pc]);
        if (div_static_stmt(pe, pc) && !pe_safety_static(pe, pc, cond)) {
            pe->pc = id_none();
            return;
        }
        if (div_static_stmt(pe, pc) && abs_static(cond)) {
            pe->pred_label = pe->cur_label;
            pe->jumped = 1;
            pe->pc = cond.payload != 0 ? pe->src->stmt_b[pc] : pe->src->stmt_c[pc];
            return;
        }
        pe->residualize = true;
        pe->pc = id_none();
        return;
    }
    if (op == static_cast<U8>(StmtOp::Phi)) {
        AbsVal chosen = abs_int(0);
        Bool found = false;
        for (U32 a = 0; a < pe->src->stmt_arg_count[pc]; ++a) {
            U32 at = pe->src->stmt_arg_begin[pc] + a;
            if (pe->src->arg_pred[at] == pe->pred_label) {
                chosen = eval_src_atom(pe, pe->src->arg_atom[at]);
                found = true;
                break;
            }
        }
        if (!found) {
            pe->status = Status::Runtime;
            pe->pc = id_none();
            return;
        }
        if (!pe_safety_static(pe, pc, chosen)) {
            pe->pc = id_none();
            return;
        }
        local_set(pe, pe->src->stmt_dst[pc], chosen);
        if (!div_static_stmt(pe, pc)) {
            pe->residualize = true;
            pe->pc = id_none();
            return;
        }
        pe->pc = pe->src->stmt_next[pc];
        return;
    }
    if (op == static_cast<U8>(StmtOp::If)) {
        AbsVal cond = eval_src_atom(pe, pe->src->stmt_a[pc]);
        if (div_static_stmt(pe, pc) && !pe_safety_static(pe, pc, cond)) {
            pe->pc = id_none();
            return;
        }
        if (div_static_stmt(pe, pc) && abs_static(cond)) {
            pe->pc = cond.payload != 0 ? pe->src->stmt_b[pc] : pe->src->stmt_c[pc];
            return;
        }
        pe->residualize = true;
        pe->pc = id_none();
        return;
    }
    specialize_linear_stmt(pe, pc);
    if (pe->pc == pc) pe->pc = pe->src->stmt_next[pc];
}

static Void specialize_linear_stmt(Pe* pe, U32 pc) noexcept {
    U8 op = pe->src->stmt_op[pc];
    if (op == static_cast<U8>(StmtOp::Let)) {
        AbsVal v = eval_src_atom(pe, pe->src->stmt_a[pc]);
        if (!pe_safety_static(pe, pc, v)) return;
        local_set(pe, pe->src->stmt_dst[pc], v);
        if (!div_static_stmt(pe, pc)) {
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Let);
            ir_set_stmt_dst(pe->dst, st, dst_intern_src(pe, pe->src->stmt_dst[pc]));
            ir_set_stmt_type(pe->dst, st, pe->src->stmt_type[pc]);
            if (pe->src->stmt_type[pc] == static_cast<U8>(Type::Frame)) ir_set_stmt_c_atom(pe->dst, st, program_find_class(pe->dst, dst_intern_src(pe, pe->src->class_name[pe->src->stmt_c[pc]])));
            ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, v));
            chain_append(pe, st);
        }
        return;
    }
    if (stmt_is_cast(op)) {
        AbsVal a = eval_src_atom(pe, pe->src->stmt_a[pc]);
        if (div_static_stmt(pe, pc)) {
            if (!abs_static(a)) { pe->status = Status::BadArg; return; }
            Value av{a.payload, a.pad[0]};
            Value rv{};
            if (!num_convert(av, pe->src->stmt_type[pc], &rv)) { pe->status = Status::Type; return; }
            local_set(pe, pe->src->stmt_dst[pc], rv.kind == static_cast<U8>(ValKind::Bool) ? abs_bool(rv.data) : abs_scalar(rv.data, rv.kind));
            return;
        }
        IrStmtId st = program_add_stmt(pe->dst, StmtOp::Cast);
        SymId dst_name = dst_intern_src(pe, pe->src->stmt_dst[pc]);
        ir_set_stmt_dst(pe->dst, st, dst_name);
        ir_set_stmt_type(pe->dst, st, pe->src->stmt_type[pc]);
        ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, a)));
        chain_append(pe, st);
        local_set(pe, pe->src->stmt_dst[pc], abs_dyn(program_add_local(pe->dst, dst_name)));
        return;
    }
    if (stmt_is_sizeof(op)) {
        I64 size = static_cast<I64>(pe->src->stmt_c[pc]);
        if (pe->src->stmt_a[pc] != id_none()) {
            AbsVal a = eval_src_atom(pe, pe->src->stmt_a[pc]);
            size = static_cast<I64>(type_size(a.pad[0]));
            if (!div_static_stmt(pe, pc) && !abs_static(a)) {
                IrStmtId st = program_add_stmt(pe->dst, StmtOp::Sizeof);
                SymId dst_name = dst_intern_src(pe, pe->src->stmt_dst[pc]);
                ir_set_stmt_dst(pe->dst, st, dst_name);
                ir_set_stmt_type(pe->dst, st, static_cast<U8>(Type::Int));
                ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, a)));
                ir_set_stmt_c_atom(pe->dst, st, pe->src->stmt_c[pc]);
                chain_append(pe, st);
                local_set(pe, pe->src->stmt_dst[pc], abs_dyn(program_add_local(pe->dst, dst_name)));
                return;
            }
        }
        local_set(pe, pe->src->stmt_dst[pc], abs_int(size));
        if (!div_static_stmt(pe, pc)) {
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Let);
            ir_set_stmt_dst(pe->dst, st, dst_intern_src(pe, pe->src->stmt_dst[pc]));
            ir_set_stmt_type(pe->dst, st, static_cast<U8>(Type::Int));
            ir_set_stmt_a_atom(pe->dst, st, program_add_atom(pe->dst, AtomOp::Int, size));
            chain_append(pe, st);
        }
        return;
    }
    if (stmt_is_comma(op)) {
        AbsVal a = eval_src_atom(pe, pe->src->stmt_a[pc]);
        AbsVal b = eval_src_atom(pe, pe->src->stmt_b[pc]);
        if (div_static_stmt(pe, pc)) {
            local_set(pe, pe->src->stmt_dst[pc], b);
            return;
        }
        IrStmtId st = program_add_stmt(pe->dst, StmtOp::Comma);
        SymId dst_name = dst_intern_src(pe, pe->src->stmt_dst[pc]);
        ir_set_stmt_dst(pe->dst, st, dst_name);
        ir_set_stmt_type(pe->dst, st, pe->src->stmt_type[pc]);
        ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, a)));
        ir_set_stmt_b_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, b)));
        chain_append(pe, st);
        local_set(pe, pe->src->stmt_dst[pc], abs_dyn(program_add_local(pe->dst, dst_name)));
        return;
    }
    if (stmt_is_unary(op)) {
        AbsVal a = eval_src_atom(pe, pe->src->stmt_a[pc]);
        if (div_static_stmt(pe, pc)) {
            if (!abs_static(a)) { pe->status = Status::BadArg; return; }
            Value av{a.payload, a.pad[0]};
            Value rv = num_unary(av, op);
            local_set(pe, pe->src->stmt_dst[pc], rv.kind == static_cast<U8>(ValKind::Bool) ? abs_bool(rv.data) : abs_scalar(rv.data, rv.kind));
            return;
        }
        IrStmtId st = program_add_stmt(pe->dst, static_cast<StmtOp>(op));
        SymId dst_name = dst_intern_src(pe, pe->src->stmt_dst[pc]);
        ir_set_stmt_dst(pe->dst, st, dst_name);
        ir_set_stmt_type(pe->dst, st, pe->src->stmt_type[pc]);
        ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, a)));
        chain_append(pe, st);
        local_set(pe, pe->src->stmt_dst[pc], abs_dyn(program_add_local(pe->dst, dst_name)));
        return;
    }
    if (op == static_cast<U8>(StmtOp::Select)) {
        AbsVal cond = eval_src_atom(pe, pe->src->stmt_a[pc]);
        AbsVal yes = eval_src_atom(pe, pe->src->stmt_b[pc]);
        AbsVal no = eval_src_atom(pe, pe->src->stmt_c[pc]);
        if (div_static_stmt(pe, pc) && abs_static(cond)) {
            local_set(pe, pe->src->stmt_dst[pc], cond.payload != 0 ? yes : no);
            return;
        }
        IrStmtId st = program_add_stmt(pe->dst, StmtOp::Select);
        SymId dst_name = dst_intern_src(pe, pe->src->stmt_dst[pc]);
        ir_set_stmt_dst(pe->dst, st, dst_name);
        ir_set_stmt_type(pe->dst, st, pe->src->stmt_type[pc]);
        ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, cond)));
        ir_set_stmt_b_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, yes)));
        ir_set_stmt_c_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, no)));
        chain_append(pe, st);
        local_set(pe, pe->src->stmt_dst[pc], abs_dyn(program_add_local(pe->dst, dst_name)));
        return;
    }
    if (stmt_is_bin(op)) {
        AbsVal a = eval_src_atom(pe, pe->src->stmt_a[pc]);
        AbsVal b = eval_src_atom(pe, pe->src->stmt_b[pc]);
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
            local_set(pe, pe->src->stmt_dst[pc], r);
            return;
        }
        IrStmtId st = program_add_stmt(pe->dst, static_cast<StmtOp>(op));
        SymId dst_name = dst_intern_src(pe, pe->src->stmt_dst[pc]);
        ir_set_stmt_dst(pe->dst, st, dst_name);
        ir_set_stmt_type(pe->dst, st, pe->src->stmt_type[pc]);
        ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, a)));
        ir_set_stmt_b_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, b)));
        chain_append(pe, st);
        IrAtomId atom = program_add_local(pe->dst, dst_name);
        local_set(pe, pe->src->stmt_dst[pc], abs_dyn(atom));
        return;
    }
    if (op == static_cast<U8>(StmtOp::Store)) {
        AbsVal v = eval_src_atom(pe, pe->src->stmt_a[pc]);
        U32 slot = pe->src->stmt_slot[pc];
        if (pe->src->slot_sprite[slot] != pe->sprite) {
            pe->status = Status::Runtime;
            return;
        }
        SymId frame_name = SymId{0xffffffffu};
        if (pe->src->stmt_b[pc] < pe->src->atom_count && pe->src->atom_op[pe->src->stmt_b[pc]] == static_cast<U8>(AtomOp::Local)) {
            frame_name = pe->src->atom_name[pe->src->stmt_b[pc]];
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
        U32 instance = 0;
        if (pe_alloc_frame(pe, pe->src->stmt_c[pc], &instance) != Status::Ok) {
            pe->status = Status::Full;
            return;
        }
        IrStmtId st = program_add_stmt(pe->dst, StmtOp::Alloc);
        SymId dst_name = dst_intern_src(pe, pe->src->stmt_dst[pc]);
        ir_set_stmt_dst(pe->dst, st, dst_name);
        ir_set_stmt_type(pe->dst, st, static_cast<U8>(Type::Frame));
        ir_set_stmt_c_atom(pe->dst, st, program_find_class(pe->dst, dst_intern_src(pe, pe->src->class_name[pe->src->stmt_c[pc]])));
        chain_append(pe, st);
        IrAtomId atom = program_add_local(pe->dst, dst_name);
        local_set(pe, pe->src->stmt_dst[pc], abs_frame(instance, atom));
        return;
    }
    if (op == static_cast<U8>(StmtOp::BufAlloc) || op == static_cast<U8>(StmtOp::BufRealloc)) {
        AbsVal size = eval_src_atom(pe, pe->src->stmt_a[pc]);
        U32 buf = pe->src->stmt_c[pc];
        I64 base = -1;
        I64 len = 0;
        Bool sized = abs_static(size) && size.payload >= 0;
        if (op == static_cast<U8>(StmtOp::BufRealloc)) pe_buf_touch(pe, buf);
        if (sized && pe_buf_read_desc(pe, buf, &base, &len) == Status::Ok) {
            Bool realloc_op = op == static_cast<U8>(StmtOp::BufRealloc);
            if ((!realloc_op && base < 0) || (realloc_op && base >= 0)) {
                U32 neu = 0;
                if (pe_buf_push_zeros(pe, static_cast<U32>(size.payload), &neu) != Status::Ok) {
                    pe->status = Status::Full;
                    return;
                }
                if (realloc_op) {
                    U32 keep = static_cast<U32>(len) < static_cast<U32>(size.payload) ? static_cast<U32>(len) : static_cast<U32>(size.payload);
                    for (U32 c = 0; c < keep; ++c) {
                        AbsVal cell{};
                        if (pe_load_addr(pe, static_cast<U32>(base) + c, &cell) != Status::Ok) {
                            pe->status = Status::Runtime;
                            return;
                        }
                        pe_store_addr(pe, neu + c, cell);
                    }
                }
                if (pe_buf_write_desc(pe, buf, static_cast<I64>(neu), size.payload) != Status::Ok || pe_buf_write_born(pe, buf, 1) != Status::Ok) {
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
        ir_set_stmt_c_atom(pe->dst, st, buf);
        ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, size)));
        chain_append(pe, st);
        pe->live_dynamic = 1;
        return;
    }
    if (op == static_cast<U8>(StmtOp::BufFree)) {
        U32 buf = pe->src->stmt_c[pc];
        I64 base = -1;
        I64 len = 0;
        pe_buf_touch(pe, buf);
        if (pe_buf_read_desc(pe, buf, &base, &len) == Status::Ok && base >= 0) {
            if (pe_buf_write_desc(pe, buf, -1, 0) != Status::Ok) {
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
        ir_set_stmt_c_atom(pe->dst, st, buf);
        chain_append(pe, st);
        pe->live_dynamic = 1;
        return;
    }
    if (op == static_cast<U8>(StmtOp::Load)) {
        U32 buf = id_none();
        AbsVal off = eval_src_atom(pe, pe->src->stmt_b[pc]);
        if (pe_buf_atom(pe, pe->src->stmt_a[pc], &buf)) {
            U32 at = 0;
            if (div_static_stmt(pe, pc) && !pe->buf_dirty) {
                if (!pe_buf_index(pe, buf, off, &at)) {
                    pe->status = Status::Runtime;
                    return;
                }
                AbsVal loaded{};
                if (pe_load_addr(pe, at, &loaded) == Status::Ok && abs_static(loaded)) {
                    Value in{loaded.payload, loaded.pad[0]};
                    Value typed{};
                    if (!num_cast(in, pe->src->stmt_type[pc], &typed)) {
                        pe->status = Status::Type;
                        return;
                    }
                    local_set(pe, pe->src->stmt_dst[pc], abs_scalar(typed.data, typed.kind));
                    return;
                }
            }
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Load);
            SymId dst_name = dst_intern_src(pe, pe->src->stmt_dst[pc]);
            ir_set_stmt_dst(pe->dst, st, dst_name);
            ir_set_stmt_type(pe->dst, st, pe->src->stmt_type[pc]);
            ir_set_stmt_a_atom(pe->dst, st, program_add_atom(pe->dst, AtomOp::Buf, static_cast<I64>(buf)));
            ir_set_stmt_b_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, off)));
            chain_append(pe, st);
            IrAtomId atom = program_add_local(pe->dst, dst_name);
            local_set(pe, pe->src->stmt_dst[pc], abs_dyn(atom));
            pe->live_dynamic = 1;
            return;
        }
        AbsVal addr = eval_src_atom(pe, pe->src->stmt_a[pc]);
        U32 base = 0;
        if (div_static_stmt(pe, pc) && !pe->mem_dirty && pe_addr_of(pe, addr, &base) && abs_static(off) && off.payload >= 0) {
            if (static_cast<U64>(base) + static_cast<U64>(off.payload) > 0xffffffffull) {
                pe->status = Status::Runtime;
                return;
            }
            AbsVal loaded{};
            if (pe_load_addr(pe, base + static_cast<U32>(off.payload), &loaded) == Status::Ok && abs_static(loaded)) {
                Value in{loaded.payload, loaded.pad[0]};
                Value typed{};
                if (!num_cast(in, pe->src->stmt_type[pc], &typed)) {
                    pe->status = Status::Type;
                    return;
                }
                local_set(pe, pe->src->stmt_dst[pc], abs_scalar(typed.data, typed.kind));
                return;
            }
        }
        IrStmtId st = program_add_stmt(pe->dst, StmtOp::Load);
        SymId dst_name = dst_intern_src(pe, pe->src->stmt_dst[pc]);
        ir_set_stmt_dst(pe->dst, st, dst_name);
        ir_set_stmt_type(pe->dst, st, pe->src->stmt_type[pc]);
        ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, addr)));
        ir_set_stmt_b_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, off)));
        chain_append(pe, st);
        IrAtomId atom = program_add_local(pe->dst, dst_name);
        local_set(pe, pe->src->stmt_dst[pc], abs_dyn(atom));
        pe->live_dynamic = 1;
        return;
    }
    if (op == static_cast<U8>(StmtOp::AddrStore)) {
        U32 buf = id_none();
        AbsVal off = eval_src_atom(pe, pe->src->stmt_b[pc]);
        AbsVal v = eval_src_atom(pe, pe->src->stmt_c[pc]);
        if (pe_buf_atom(pe, pe->src->stmt_a[pc], &buf)) {
            U32 at = 0;
            Bool known = pe_buf_index(pe, buf, off, &at);
            if (div_static_stmt(pe, pc) && !known) {
                pe->status = Status::Runtime;
                return;
            }
            if (known) pe_store_addr(pe, at, v);
            if (div_static_stmt(pe, pc) && known && abs_static(v)) return;
            pe->buf_dirty = 1;
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::AddrStore);
            ir_set_stmt_a_atom(pe->dst, st, program_add_atom(pe->dst, AtomOp::Buf, static_cast<I64>(buf)));
            ir_set_stmt_b_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, off)));
            ir_set_stmt_c_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, v)));
            chain_append(pe, st);
            pe->live_dynamic = 1;
            return;
        }
        AbsVal addr = eval_src_atom(pe, pe->src->stmt_a[pc]);
        U32 base = 0;
        Bool known = pe_addr_of(pe, addr, &base) && abs_static(off) && off.payload >= 0;
        if (known && static_cast<U64>(base) + static_cast<U64>(off.payload) > 0xffffffffull) {
            pe->status = Status::Runtime;
            return;
        }
        if (known) pe_store_addr(pe, base + static_cast<U32>(off.payload), v);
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
        U32 routine = pe->src->stmt_c[pc];
        U32 argc = pe->src->stmt_arg_count[pc];
        AbsVal* args = static_cast<AbsVal*>(arena_alloc(pe->arena, sizeof(AbsVal) * (argc + 1u), alignof(AbsVal)));
        if (args == nullptr) {
            pe->status = Status::Full;
            return;
        }
        for (U32 i = 0; i < argc; ++i) {
            args[i] = eval_src_atom(pe, pe->src->arg_atom[pe->src->stmt_arg_begin[pc] + i]);
            if (div_static_stmt(pe, pc) && !pe_safety_static(pe, pc, args[i])) return;
        }
        if (!div_static_stmt(pe, pc) || stmt_has_flag(pe->src->stmt_flags[pc], FlagResidualCall)) {
            AbsVal result = emit_residual_call(pe, routine, args, argc);
            pe->buf_dirty = 1;
            pe->mem_dirty = 1;
            local_set(pe, pe->src->stmt_dst[pc], result);
            SymId dst_name = dst_intern_src(pe, pe->src->stmt_dst[pc]);
            if (!ir_atom_none(result.atom) && pe->dst->atom_op[result.atom] == static_cast<U8>(AtomOp::Local) && pe->dst->atom_name[result.atom] != dst_name) {
                IrStmtId st = program_add_stmt(pe->dst, StmtOp::Let);
                ir_set_stmt_dst(pe->dst, st, dst_name);
                ir_set_stmt_type(pe->dst, st, pe->src->stmt_type[pc]);
                ir_set_stmt_a_atom(pe->dst, st, result.atom);
                chain_append(pe, st);
                IrAtomId atom = program_add_local(pe->dst, dst_name);
                local_set(pe, pe->src->stmt_dst[pc], abs_dyn(atom));
            }
            return;
        }
        U8 caller_mode = pe->mode;
        PeKont done{};
        done.op = static_cast<U8>(PeKontOp::CallFinish);
        done.dst_name = pe->src->stmt_dst[pc];
        done.next_pc = pe->src->stmt_next[pc];
        done.saved_mode = caller_mode;
        done.call_type = pe->src->stmt_type[pc];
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
        local_set(pe, pe->src->stmt_dst[pc], result);
        if (abs_static(result)) return;
        SymId dst_name = dst_intern_src(pe, pe->src->stmt_dst[pc]);
        if (!ir_atom_none(result.atom) && pe->dst->atom_op[result.atom] == static_cast<U8>(AtomOp::Local) && pe->dst->atom_name[result.atom] != dst_name) {
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Let);
            ir_set_stmt_dst(pe->dst, st, dst_name);
            ir_set_stmt_type(pe->dst, st, pe->src->stmt_type[pc]);
            ir_set_stmt_a_atom(pe->dst, st, result.atom);
            chain_append(pe, st);
            IrAtomId atom = program_add_local(pe->dst, dst_name);
            local_set(pe, pe->src->stmt_dst[pc], abs_dyn(atom));
        }
        return;
    }
}

static Void patch_residual_phi(Pe* pe, U32 src_label) noexcept {
    if (src_label >= pe->src->stmt_count || pe->residual_label[src_label] == id_none()) return;
    SymId pred_name = pe->pred_label == id_none() ? dst_intern(pe->dst, "entry", 5) : dst_intern_src(pe, pe->src->stmt_dst[pe->pred_label]);
    U32 pc = pe->dst->stmt_next[pe->residual_label[src_label]];
    while (pc != id_none() && pc < pe->dst->stmt_count && pe->dst->stmt_op[pc] == static_cast<U8>(StmtOp::Phi)) {
        for (U32 a = 0; a < pe->dst->stmt_arg_count[pc]; ++a) {
            U32 at = pe->dst->stmt_arg_begin[pc] + a;
            if (pe->dst->arg_pred_name[at] != pred_name) continue;
            U32 walk = pe->src->stmt_next[src_label];
            while (walk != id_none() && walk < pe->src->stmt_count && pe->src->stmt_op[walk] != static_cast<U8>(StmtOp::Phi)) walk = pe->src->stmt_next[walk];
            while (walk != id_none() && walk < pe->src->stmt_count && pe->src->stmt_op[walk] == static_cast<U8>(StmtOp::Phi)) {
                if (dst_intern_src(pe, pe->src->stmt_dst[walk]) == pe->dst->stmt_dst[pc]) break;
                walk = pe->src->stmt_next[walk];
            }
            if (walk >= pe->src->stmt_count || pe->src->stmt_op[walk] != static_cast<U8>(StmtOp::Phi) || a >= pe->src->stmt_arg_count[walk]) continue;
            U32 src_atom = pe->src->arg_atom[pe->src->stmt_arg_begin[walk] + a];
            IrAtomId out_atom = id_none();
            if (src_atom < pe->src->atom_count && (pe->src->atom_op[src_atom] == static_cast<U8>(AtomOp::Int) || pe->src->atom_op[src_atom] == static_cast<U8>(AtomOp::Bool) || pe->src->atom_op[src_atom] == static_cast<U8>(AtomOp::Float))) {
                out_atom = program_add_atom(pe->dst, static_cast<AtomOp>(pe->src->atom_op[src_atom]), pe->src->atom_payload[src_atom]);
            } else if (src_atom < pe->src->atom_count && pe->src->atom_op[src_atom] == static_cast<U8>(AtomOp::Local)) {
                AbsVal incoming = eval_src_atom(pe, src_atom);
                if (pe->status == Status::Ok && abs_static(incoming)) out_atom = residual_atom(pe, incoming);
                else {
                    pe->status = Status::Ok;
                    out_atom = program_add_local(pe->dst, dst_intern_src(pe, pe->src->atom_name[src_atom]));
                }
            }
            if (out_atom != id_none()) pe->dst->arg_atom[at] = out_atom;
        }
        pc = pe->dst->stmt_next[pc];
    }
}

static Void pe_sprite_step(Pe* pe, U32 pc) {
    if (pc == id_none() || pe->status != Status::Ok) return;
    pe->pc = pc;
        U8 op = pe->src->stmt_op[pc];
        if (op == static_cast<U8>(StmtOp::Label)) {
            if (pe->live_dynamic) {
                if (pe->residual_label[pc] != id_none() && pe_label_dynamic_ctrl(pe, pc)) {
                    patch_residual_phi(pe, pc);
                    if (pe->emit_head == id_none()) {
                        pe->emit_head = pe->residual_label[pc];
                        pe->pc = id_none();
                        return;
                    }
                    IrStmtId st = program_add_stmt(pe->dst, StmtOp::Jmp);
                    ir_set_stmt_b_atom(pe->dst, st, pe->residual_label[pc]);
                    chain_append(pe, st);
                    pe->pc = id_none();
                    return;
                }
                if (pe->residual_label[pc] == id_none()) {
                    IrStmtId st = program_add_stmt(pe->dst, StmtOp::Label);
                    ir_set_stmt_dst(pe->dst, st, dst_intern_src(pe, pe->src->stmt_dst[pc]));
                    chain_append(pe, st);
                    pe->residual_label[pc] = st;
                }
            }
            if (!pe->jumped) pe->pred_label = pe->cur_label;
            pe->jumped = 0;
            pe->cur_label = pc;
            pc = pe->src->stmt_next[pc];
            pe->pc = pc;
            return;
        }
        if (op == static_cast<U8>(StmtOp::Jmp)) {
            pe->pred_label = pe->cur_label;
            pe->jumped = 1;
            U32 target = pe->src->stmt_b[pc];
            if (pe->live_dynamic && target < pe->src->stmt_count && pe->residual_label[target] != id_none() && pe_label_dynamic_ctrl(pe, target)) {
                patch_residual_phi(pe, target);
                IrStmtId st = program_add_stmt(pe->dst, StmtOp::Jmp);
                ir_set_stmt_b_atom(pe->dst, st, pe->residual_label[target]);
                chain_append(pe, st);
                pe->pc = id_none();
                return;
            }
            pc = target;
            pe->pc = pc;
            return;
        }
        if (op == static_cast<U8>(StmtOp::Phi)) {
            AbsVal chosen = abs_int(0);
            Bool found = false;
            for (U32 a = 0; a < pe->src->stmt_arg_count[pc]; ++a) {
                U32 at = pe->src->stmt_arg_begin[pc] + a;
                if (pe->src->arg_pred[at] == pe->pred_label) {
                    chosen = eval_src_atom(pe, pe->src->arg_atom[at]);
                    found = true;
                    break;
                }
            }
            if (!found) {
                pe->status = Status::Runtime;
                pe->pc = id_none();
                return;
            }
            if (!pe_safety_static(pe, pc, chosen)) {
                pe->pc = id_none();
                return;
            }
            local_set(pe, pe->src->stmt_dst[pc], chosen);
            if (!div_static_stmt(pe, pc)) {
                IrStmtId st = program_add_stmt(pe->dst, StmtOp::Phi);
                SymId dst_name = dst_intern_src(pe, pe->src->stmt_dst[pc]);
                ir_set_stmt_dst(pe->dst, st, dst_name);
                ir_set_stmt_type(pe->dst, st, pe->src->stmt_type[pc]);
                ir_set_stmt_arg_begin(pe->dst, st, ir_arg_cursor(pe->dst));
                for (U32 a = 0; a < pe->src->stmt_arg_count[pc]; ++a) {
                    U32 at = pe->src->stmt_arg_begin[pc] + a;
                    U32 src_atom = pe->src->arg_atom[at];
                    IrAtomId out_atom = id_none();
                    if (src_atom < pe->src->atom_count && (pe->src->atom_op[src_atom] == static_cast<U8>(AtomOp::Int) || pe->src->atom_op[src_atom] == static_cast<U8>(AtomOp::Bool) || pe->src->atom_op[src_atom] == static_cast<U8>(AtomOp::Float))) {
                        out_atom = program_add_atom(pe->dst, static_cast<AtomOp>(pe->src->atom_op[src_atom]), pe->src->atom_payload[src_atom]);
                        program_set_atom_kind(pe->dst, out_atom, pe->src->atom_kind[src_atom]);
                    } else if (src_atom < pe->src->atom_count && pe->src->atom_op[src_atom] == static_cast<U8>(AtomOp::Slot)) {
                        out_atom = pe_slot_atom(pe, static_cast<U32>(pe->src->atom_payload[src_atom]), pe->src->atom_frame[src_atom]);
                    } else if (src_atom < pe->src->atom_count && pe->src->atom_op[src_atom] == static_cast<U8>(AtomOp::Local)) {
                        AbsVal incoming = eval_src_atom(pe, src_atom);
                        if (pe->status == Status::Ok && abs_static(incoming)) out_atom = residual_atom(pe, incoming);
                        else {
                            pe->status = Status::Ok;
                            out_atom = program_add_local(pe->dst, dst_intern_src(pe, pe->src->atom_name[src_atom]));
                        }
                    }
                    if (out_atom == id_none()) {
                        pe->status = Status::Runtime;
                        pe->pc = id_none();
                        return;
                    }
                    U32 pred = pe->src->arg_pred[at];
                    SymId pred_name = pred == id_none() ? dst_intern(pe->dst, "entry", 5) : dst_intern_src(pe, pe->src->stmt_dst[pred]);
                    program_add_phi_pred(pe->dst, out_atom, pred_name);
                }
                ir_set_stmt_arg_count(pe->dst, st, pe->src->stmt_arg_count[pc]);
                chain_append(pe, st);
                IrAtomId atom = program_add_local(pe->dst, dst_name);
                local_set(pe, pe->src->stmt_dst[pc], abs_dyn(atom));
                pe->live_dynamic = 1;
            }
            pc = pe->src->stmt_next[pc];
            pe->pc = pc;
            return;
        }
        if (op == static_cast<U8>(StmtOp::Br)) {
            AbsVal cond = eval_src_atom(pe, pe->src->stmt_a[pc]);
            pe->pred_label = pe->cur_label;
            pe->jumped = 1;
            if (div_static_stmt(pe, pc) && !pe_safety_static(pe, pc, cond)) {
                pe->pc = id_none();
                return;
            }
            if (div_static_stmt(pe, pc) && abs_static(cond)) {
                pc = cond.payload != 0 ? pe->src->stmt_b[pc] : pe->src->stmt_c[pc];
                pe->pc = pc;
            return;
            }
            pe->live_dynamic = 1;
            pe_force_sprite_slots_dynamic(pe, pe->sprite);
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Br);
            ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, cond)));
            ir_set_stmt_b_atom(pe->dst, st, id_none());
            ir_set_stmt_c_atom(pe->dst, st, id_none());
            chain_append(pe, st);
            if (pe_enqueue_block(pe, pe->src->stmt_b[pc], st, 0) != Status::Ok || pe_enqueue_block(pe, pe->src->stmt_c[pc], st, 1) != Status::Ok) {
                pe->status = Status::Full;
                return;
            }
            pe->pc = id_none();
            return;
        }
        if (op == static_cast<U8>(StmtOp::If)) {
            AbsVal cond = eval_src_atom(pe, pe->src->stmt_a[pc]);
            if (div_static_stmt(pe, pc) && !pe_safety_static(pe, pc, cond)) {
                pe->pc = id_none();
                return;
            }
            if (div_static_stmt(pe, pc) && abs_static(cond)) {
                pc = cond.payload != 0 ? pe->src->stmt_b[pc] : pe->src->stmt_c[pc];
                pe->pc = pc;
            return;
            }
            pe_force_sprite_slots_dynamic(pe, pe->sprite);
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::If);
            ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, cond)));
            ir_set_stmt_b_atom(pe->dst, st, id_none());
            ir_set_stmt_c_atom(pe->dst, st, id_none());
            chain_append(pe, st);
            if (pe_enqueue_block(pe, pe->src->stmt_b[pc], st, 0) != Status::Ok || pe_enqueue_block(pe, pe->src->stmt_c[pc], st, 1) != Status::Ok) {
                pe->status = Status::Full;
                return;
            }
            pe->pc = id_none();
            return;
        }
        if (op == static_cast<U8>(StmtOp::Frame)) {
            U32 sprite = pe->src->stmt_c[pc];
            U32 argc = pe->src->sprite_param_count[sprite];
            AbsVal* frame_extras = static_cast<AbsVal*>(arena_alloc(pe->arena, sizeof(AbsVal) * (argc + 1u), alignof(AbsVal)));
            if (frame_extras == nullptr) {
                pe->status = Status::Full;
                return;
            }
            for (U32 i = 0; i < argc; ++i) {
                SymId pname = dst_intern_src(pe, pe->src->param_name[pe->src->sprite_param_begin[sprite] + i]);
                frame_extras[i] = abs_dyn(program_add_local(pe->dst, pname));
            }
            pe_force_sprite_slots_dynamic(pe, sprite);
            U32 residual = pe_reserve_sprite(pe, sprite, frame_extras, argc);
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Frame);
            ir_set_stmt_dst(pe->dst, st, dst_intern_src(pe, pe->src->stmt_dst[pc]));
            ir_set_stmt_c_atom(pe->dst, st, residual);
            ir_set_stmt_arg_begin(pe->dst, st, ir_arg_cursor(pe->dst));
            ir_set_stmt_arg_count(pe->dst, st, 0);
            chain_append(pe, st);
            IrAtomId atom = program_add_local(pe->dst, pe->dst->stmt_dst[st]);
            local_set(pe, pe->src->stmt_dst[pc], abs_dyn(atom));
            pe->pc = pe->src->stmt_next[pc];
            return;
        }
        if (op == static_cast<U8>(StmtOp::TailFrame)) {
            AbsVal target = eval_src_atom(pe, pe->src->stmt_a[pc]);
            U32 argc = pe->src->stmt_arg_count[pc];
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::TailFrame);
            ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, target)));
            ir_set_stmt_arg_begin(pe->dst, st, ir_arg_cursor(pe->dst));
            for (U32 i = 0; i < argc; ++i) {
                AbsVal arg = eval_src_atom(pe, pe->src->arg_atom[pe->src->stmt_arg_begin[pc] + i]);
                program_add_arg(pe->dst, residual_atom(pe, force_dyn(pe, arg)));
            }
            ir_set_stmt_arg_count(pe->dst, st, argc);
            chain_append(pe, st);
            pe->pc = id_none();
            return;
        }
        if (op == static_cast<U8>(StmtOp::Tail)) {
            U32 sprite = pe->src->stmt_c[pc];
            U32 argc = pe->src->stmt_arg_count[pc];
            AbsVal* extras = static_cast<AbsVal*>(arena_alloc(pe->arena, sizeof(AbsVal) * (argc + 1u), alignof(AbsVal)));
            if (extras == nullptr) {
                pe->status = Status::Full;
                return;
            }
            for (U32 i = 0; i < argc; ++i) {
                extras[i] = eval_src_atom(pe, pe->src->arg_atom[pe->src->stmt_arg_begin[pc] + i]);
                U32 at = pe->src->sprite_param_begin[sprite] + i;
                if (!div_static_param(pe, at)) extras[i] = force_dyn(pe, extras[i]);
            }
            Bool static_tail = div_static_stmt(pe, pc);
            if (stmt_has_flag(pe->src->stmt_flags[pc], FlagResidualCall) || stmt_has_flag(pe->src->stmt_flags[pc], FlagGeneralize)) static_tail = false;
            for (U32 i = 1; i < argc; ++i) {
                if (!pe_value_static(extras[i])) static_tail = false;
            }
            Bool callee_slots = false;
            for (U32 s = 0; s < pe->src->slot_count; ++s) {
                if (pe->src->slot_sprite[s] == sprite) callee_slots = true;
            }
            if (static_tail && (pe->sprite == sprite || !callee_slots)) {
                if (argc != 0 && abs_frame_known(extras[0])) {
                    pe_enter_frame(pe, static_cast<U32>(extras[0].payload));
                    if (pe->frame_class != pe->src->sprite_class[sprite]) pe->status = Status::Type;
                }
                pe->sprite = sprite;
                if (pe_bind_sprite_slots(pe, sprite) != Status::Ok) {
                    pe->status = Status::Full;
                    return;
                }
                for (U32 i = 0; i < argc; ++i) {
                    U32 pat = pe->src->sprite_param_begin[sprite] + i;
                    local_set(pe, pe->src->param_name[pat], extras[i]);
                }
                pe->pred_label = id_none();
                pe->cur_label = id_none();
                pe->jumped = 0;
                pe->pc = pe->src->sprite_entry[sprite];
                return;
            }
            if (argc != 0 && abs_frame_known(extras[0])) {
                pe_enter_frame(pe, static_cast<U32>(extras[0].payload));
                if (pe->frame_class != pe->src->sprite_class[sprite]) pe->status = Status::Type;
            } else pe_force_all_slots_dynamic(pe);
            U32 residual = pe_reserve_sprite(pe, sprite, extras, argc);
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Tail);
            ir_set_stmt_c_atom(pe->dst, st, residual);
            ir_set_stmt_arg_begin(pe->dst, st, ir_arg_cursor(pe->dst));
            U32 dst_argc = 0;
            for (U32 i = 0; i < argc; ++i) {
                program_add_arg(pe->dst, residual_atom(pe, force_dyn(pe, extras[i])));
                ++dst_argc;
            }
            if (pe->sprite == sprite && pe->dst->sprite_param_count[residual] > pe->src->sprite_param_count[sprite]) {
                for (U32 i = 0; i < pe->src->slot_count; ++i) {
                    if (pe->src->slot_sprite[i] != sprite) continue;
                    program_add_arg(pe->dst, pe_slot_atom(pe, i, pe->src->param_name[pe->src->sprite_param_begin[sprite]]));
                    ++dst_argc;
                }
            }
            ir_set_stmt_arg_count(pe->dst, st, dst_argc);
            chain_append(pe, st);
            pe->pc = id_none();
            return;
        }
        if (op == static_cast<U8>(StmtOp::Halt)) {
            AbsVal v = eval_src_atom(pe, pe->src->stmt_a[pc]);
            if (!pe_safety_static(pe, pc, v)) return;
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Halt);
            ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, v)));
            chain_append(pe, st);
            pe->pc = id_none();
            return;
        }
        if (op == static_cast<U8>(StmtOp::Return)) {
            AbsVal v = eval_src_atom(pe, pe->src->stmt_a[pc]);
            IrStmtId st = program_add_stmt(pe->dst, StmtOp::Return);
            ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, v)));
            chain_append(pe, st);
            pe->pc = id_none();
            return;
        }
        specialize_linear_stmt(pe, pc);
        if (pe->pc == pc) pe->pc = pe->src->stmt_next[pc];
}

static Void kont_sprite_finish(Pe* pe, const PeKont* k) noexcept {
    if (k->label_copy != nullptr && pe->residual_label != nullptr) {
        for (U32 i = 0; i < pe->src->stmt_count; ++i) pe->residual_label[i] = k->label_copy[i];
    }
    if (k->residual < pe->dst->sprite_count) pe->dst->sprite_entry[k->residual] = pe->emit_head;
    pe->emit_head = k->saved_head;
    pe->emit_tail = k->saved_tail;
    pe_restore_point(pe, k->point);
    pe->sprite = k->saved_sprite;
    pe->local_count = k->saved_locals;
    pe->slot_map = k->saved_map;
    pe->residual_unit = k->saved_residual;
    pe->mode = 0;
    pe->pc = id_none();
}

static Void kont_routine_finish(Pe* pe, const PeKont* k) noexcept {
    if (pe->residualize) {
        pe->dst->stmt_count = k->saved_stmt;
        pe->dst->arg_count = k->saved_arg;
        pe->dst->atom_count = k->saved_atom;
        pe->share_n = k->saved_share;
        pe->emit_head = k->saved_head;
        pe->emit_tail = k->saved_tail;
        if (k->saved_tail != id_none()) pe->dst->stmt_next[k->saved_tail] = id_none();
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
    pe->pc = id_none();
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
    U32 else_pc = pe->emit_head;
    pe->emit_head = k->saved_head;
    pe->emit_tail = k->saved_tail;
    pe->local_count = k->saved_locals;
    pe_restore_point(pe, k->point);
    pe_force_sprite_slots_dynamic(pe, pe->sprite);
    IrStmtId st = program_add_stmt(pe->dst, k->is_br ? StmtOp::Br : StmtOp::If);
    ir_set_stmt_a_atom(pe->dst, st, residual_atom(pe, force_dyn(pe, k->cond)));
    ir_set_stmt_b_atom(pe->dst, st, k->then_pc);
    ir_set_stmt_c_atom(pe->dst, st, else_pc);
    chain_append(pe, st);
    pe->mode = 0;
    pe->pc = id_none();
}

static Void kont_tail_emit(Pe* pe, const PeKont* k) noexcept {
    IrStmtId st = program_add_stmt(pe->dst, StmtOp::Tail);
    ir_set_stmt_c_atom(pe->dst, st, k->residual);
    ir_set_stmt_arg_begin(pe->dst, st, ir_arg_cursor(pe->dst));
    U32 dst_argc = 0;
    for (U32 i = 0; i < k->extra_n; ++i) {
        program_add_arg(pe->dst, residual_atom(pe, force_dyn(pe, k->extras[i])));
        ++dst_argc;
    }
    if (pe->sprite == k->sprite && k->residual < pe->dst->sprite_count && pe->dst->sprite_param_count[k->residual] > pe->src->sprite_param_count[k->sprite]) {
        for (U32 i = 0; i < pe->src->slot_count; ++i) {
            if (pe->src->slot_sprite[i] != k->sprite) continue;
            program_add_arg(pe->dst, pe_slot_atom(pe, i, pe->src->param_name[pe->src->sprite_param_begin[k->sprite]]));
            ++dst_argc;
        }
    }
    ir_set_stmt_arg_count(pe->dst, st, dst_argc);
    chain_append(pe, st);
    pe->mode = 0;
    pe->pc = id_none();
}

static Void kont_frame_emit(Pe* pe, const PeKont* k) noexcept {
    pe_restore_point(pe, k->point);
    IrStmtId st = program_add_stmt(pe->dst, StmtOp::Frame);
    ir_set_stmt_dst(pe->dst, st, dst_intern_src(pe, pe->src->stmt_dst[k->frame_pc]));
    ir_set_stmt_c_atom(pe->dst, st, k->residual);
    ir_set_stmt_arg_begin(pe->dst, st, ir_arg_cursor(pe->dst));
    ir_set_stmt_arg_count(pe->dst, st, 0);
    chain_append(pe, st);
    IrAtomId atom = program_add_local(pe->dst, pe->dst->stmt_dst[st]);
    local_set(pe, pe->src->stmt_dst[k->frame_pc], abs_dyn(atom));
    pe->mode = 0;
    pe->pc = k->next_pc;
}

static Void kont_call_finish(Pe* pe, const PeKont* k) noexcept {
    AbsVal result = pe->yielded;
    local_set(pe, k->dst_name, result);
    if (!abs_static(result)) {
        SymId dst_name = dst_intern_src(pe, k->dst_name);
        if (!ir_atom_none(result.atom) && pe->dst->atom_op[result.atom] == static_cast<U8>(AtomOp::Local) && pe->dst->atom_name[result.atom] != dst_name) {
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
    if (k->then_pc < pe->dst->stmt_count) {
        if (k->is_br == 0) pe->dst->stmt_b[k->then_pc] = pe->emit_head;
        else pe->dst->stmt_c[k->then_pc] = pe->emit_head;
    }
    pe->emit_head = k->saved_head;
    pe->emit_tail = k->saved_tail;
    pe->local_count = k->saved_locals;
    pe_restore_point(pe, k->point);
    pe->pred_label = k->saved_pred;
    pe->cur_label = k->saved_cur;
    pe->jumped = k->saved_jumped;
    pe->mode = 0;
    pe->pc = id_none();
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
        for (U32 i = 0; i < pe->src->slot_count; ++i) pe->slots[i] = item.slots[i];
        pe->sprite = item.sprite;
        pe->residual_unit = item.residual;
        if (item.residual < pe->dst->sprite_count && pe->dst->sprite_entry[item.residual] != id_none()) return Status::Ok;
        U32 started = pe_begin_sprite(pe, item.sprite, item.extras, item.extra_n);
        if (started == id_none()) return pe->status == Status::Ok ? Status::Runtime : pe->status;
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
    if (pe->pc != id_none()) {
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

static Void copy_atom_table(Pe* pe, IrAtomId* map) noexcept {
    for (U32 i = 0; i < pe->src->atom_count; ++i) {
        U8 op = pe->src->atom_op[i];
        I64 payload = pe->src->atom_payload[i];
        if (op == static_cast<U8>(AtomOp::Local)) {
            map[i] = program_add_local(pe->dst, dst_intern_src(pe, pe->src->atom_name[i]));
        } else {
            map[i] = program_add_atom(pe->dst, static_cast<AtomOp>(op), payload);
        }
        program_set_atom_kind(pe->dst, map[i], pe->src->atom_kind[i]);
        if (op == static_cast<U8>(AtomOp::Slot) && !sym_none(pe->src->atom_frame[i])) program_set_atom_frame(pe->dst, map[i], dst_intern_src(pe, pe->src->atom_frame[i]));
    }
}

static Void copy_routine(Pe* pe, U32 routine) {
    SymId name = dst_intern_src(pe, pe->src->routine_name[routine]);
    IrRoutineId id = program_add_routine(pe->dst, name);
    pe->dst->routine_result[id] = pe->src->routine_result[routine];
    for (U32 i = 0; i < pe->src->routine_param_count[routine]; ++i) {
        program_add_param(pe->dst, dst_intern_src(pe, pe->src->param_name[pe->src->routine_param_begin[routine] + i]));
        pe->dst->param_type[pe->dst->param_count - 1u] = pe->src->param_type[pe->src->routine_param_begin[routine] + i];
        pe->dst->routine_param_count[id] += 1;
    }
    IrStmtId* map = static_cast<IrStmtId*>(arena_alloc(pe->arena, sizeof(IrStmtId) * (pe->src->stmt_count + 1u), 4));
    IrAtomId* amap = static_cast<IrAtomId*>(arena_alloc(pe->arena, sizeof(IrAtomId) * (pe->src->atom_count + 1u), 4));
    for (U32 i = 0; i < pe->src->stmt_count; ++i) map[i] = id_none();
    copy_atom_table(pe, amap);
    U32* stack = static_cast<U32*>(arena_alloc(pe->arena, sizeof(U32) * (pe->src->stmt_count + 1u), 4));
    U32 sp = 0;
    stack[sp++] = pe->src->routine_entry[routine];
    while (sp != 0) {
        U32 pc = stack[--sp];
        if (pc == id_none() || pc >= pe->src->stmt_count || map[pc] != id_none()) continue;
        IrStmtId st = program_add_stmt(pe->dst, static_cast<StmtOp>(pe->src->stmt_op[pc]));
        ir_set_stmt_type(pe->dst, st, pe->src->stmt_type[pc]);
        map[pc] = st;
        ir_set_stmt_dst(pe->dst, st, sym_none(pe->src->stmt_dst[pc]) ? SymId{0xffffffffu} : dst_intern_src(pe, pe->src->stmt_dst[pc]));
        pe->dst->stmt_sym[st] = sym_none(pe->src->stmt_sym[pc]) ? SymId{0xffffffffu} : dst_intern_src(pe, pe->src->stmt_sym[pc]);
        if (pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::Store)) ir_set_stmt_slot(pe->dst, st, pe->src->stmt_slot[pc]);
        if (pe->src->stmt_op[pc] != static_cast<U8>(StmtOp::Jmp) && pe->src->stmt_op[pc] != static_cast<U8>(StmtOp::Label) && pe->src->stmt_a[pc] != id_none() && pe->src->stmt_a[pc] < pe->src->atom_count) ir_set_stmt_a_atom(pe->dst, st, amap[pe->src->stmt_a[pc]]);
        if (pe->src->stmt_b[pc] != id_none() && (stmt_is_bin(pe->src->stmt_op[pc]) || stmt_is_comma(pe->src->stmt_op[pc]) || pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::Select) || pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::Store))) {
            ir_set_stmt_b_atom(pe->dst, st, amap[pe->src->stmt_b[pc]]);
        }
        if (pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::BufAlloc) || pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::BufFree) || pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::BufRealloc)) {
            ir_set_stmt_c_atom(pe->dst, st, pe->src->stmt_c[pc]);
        }
        if (pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::Call)) {
            ir_set_stmt_c_atom(pe->dst, st, pe->src->stmt_c[pc]);
            ir_set_stmt_arg_begin(pe->dst, st, ir_arg_cursor(pe->dst));
            for (U32 a = 0; a < pe->src->stmt_arg_count[pc]; ++a) program_add_arg(pe->dst, amap[pe->src->arg_atom[pe->src->stmt_arg_begin[pc] + a]]);
            ir_set_stmt_arg_count(pe->dst, st, pe->src->stmt_arg_count[pc]);
            stack[sp++] = pe->src->stmt_next[pc];
        } else if (pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::If) || pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::Br)) {
            stack[sp++] = pe->src->stmt_b[pc];
            stack[sp++] = pe->src->stmt_c[pc];
        } else if (pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::Jmp)) {
            stack[sp++] = pe->src->stmt_b[pc];
        } else if (pe->src->stmt_next[pc] != id_none()) {
            stack[sp++] = pe->src->stmt_next[pc];
        }
    }
    for (U32 pc = 0; pc < pe->src->stmt_count; ++pc) {
        if (map[pc] == id_none()) continue;
        IrStmtId st = map[pc];
        if (pe->src->stmt_next[pc] != id_none()) pe->dst->stmt_next[st] = map[pe->src->stmt_next[pc]];
        if (pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::If) || pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::Br)) {
            ir_set_stmt_b_atom(pe->dst, st, map[pe->src->stmt_b[pc]]);
            ir_set_stmt_c_atom(pe->dst, st, map[pe->src->stmt_c[pc]]);
        }
        if (pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::Jmp)) ir_set_stmt_b_atom(pe->dst, st, map[pe->src->stmt_b[pc]]);
        if (pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::Select)) ir_set_stmt_c_atom(pe->dst, st, amap[pe->src->stmt_c[pc]]);
        if (pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::Sizeof)) ir_set_stmt_c_atom(pe->dst, st, pe->src->stmt_c[pc]);
        if (pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::Load)) ir_set_stmt_b_atom(pe->dst, st, amap[pe->src->stmt_b[pc]]);
        if (pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::AddrStore)) {
            ir_set_stmt_b_atom(pe->dst, st, amap[pe->src->stmt_b[pc]]);
            ir_set_stmt_c_atom(pe->dst, st, amap[pe->src->stmt_c[pc]]);
        }
        if (pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::BufAlloc) || pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::BufRealloc) || pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::BufFree)) {
            ir_set_stmt_c_atom(pe->dst, st, pe->src->stmt_c[pc]);
        }
        if (pe->src->stmt_op[pc] == static_cast<U8>(StmtOp::Phi)) {
            ir_set_stmt_arg_begin(pe->dst, st, ir_arg_cursor(pe->dst));
            for (U32 a = 0; a < pe->src->stmt_arg_count[pc]; ++a) {
                U32 at = pe->src->stmt_arg_begin[pc] + a;
                U32 pred = pe->src->arg_pred[at];
                SymId pred_name = pred == id_none() ? dst_intern(pe->dst, "entry", 5) : dst_intern_src(pe, pe->src->stmt_dst[pred]);
                program_add_phi_pred(pe->dst, amap[pe->src->arg_atom[at]], pred_name);
            }
            ir_set_stmt_arg_count(pe->dst, st, pe->src->stmt_arg_count[pc]);
        }
    }
    pe->dst->routine_entry[id] = map[pe->src->routine_entry[routine]];
}

static Status compress_residual(Program* program) noexcept {
    if (program == nullptr) return Status::BadArg;
    U8* seen = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    U32* stack = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    U32* pred = static_cast<U32*>(arena_alloc(program->arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    U8* phi_named = static_cast<U8*>(arena_alloc(program->arena, program->stmt_count + 1u, 1));
    if (seen == nullptr || stack == nullptr || pred == nullptr || phi_named == nullptr) return Status::Full;
    U32 unit_n = program->routine_count + program->sprite_count;
    for (U32 u = 0; u < unit_n; ++u) {
        U32 entry = u < program->routine_count ? program->routine_entry[u] : program->sprite_entry[u - program->routine_count];
        mem_set(seen, 0, program->stmt_count);
        mem_set(pred, 0, sizeof(U32) * program->stmt_count);
        mem_set(phi_named, 0, program->stmt_count);
        U32 sp = 0;
        if (entry != id_none()) stack[sp++] = entry;
        while (sp != 0) {
            U32 pc = stack[--sp];
            if (pc == id_none() || pc >= program->stmt_count || seen[pc]) continue;
            seen[pc] = 1;
            U8 op = program->stmt_op[pc];
            if (op == static_cast<U8>(StmtOp::Jmp) && program->stmt_b[pc] < program->stmt_count) {
                pred[program->stmt_b[pc]] += 1;
                stack[sp++] = program->stmt_b[pc];
            } else if (op == static_cast<U8>(StmtOp::Br) || op == static_cast<U8>(StmtOp::If)) {
                if (program->stmt_b[pc] < program->stmt_count) {
                    pred[program->stmt_b[pc]] += 1;
                    stack[sp++] = program->stmt_b[pc];
                }
                if (program->stmt_c[pc] < program->stmt_count) {
                    pred[program->stmt_c[pc]] += 1;
                    stack[sp++] = program->stmt_c[pc];
                }
            } else if (program->stmt_next[pc] != id_none()) {
                stack[sp++] = program->stmt_next[pc];
            }
            if (op == static_cast<U8>(StmtOp::Phi)) {
                for (U32 a = 0; a < program->stmt_arg_count[pc]; ++a) {
                    SymId pred_name = program->arg_pred_name[program->stmt_arg_begin[pc] + a];
                    for (U32 L = 0; L < program->stmt_count; ++L) {
                        if (program->stmt_op[L] == static_cast<U8>(StmtOp::Label) && program->stmt_dst[L] == pred_name) phi_named[L] = 1;
                    }
                }
            }
        }
        for (U32 pc = 0; pc < program->stmt_count; ++pc) {
            if (!seen[pc] || program->stmt_op[pc] != static_cast<U8>(StmtOp::Jmp)) continue;
            U32 target = program->stmt_b[pc];
            if (target >= program->stmt_count || program->stmt_op[target] != static_cast<U8>(StmtOp::Label)) continue;
            U32 after = program->stmt_next[target];
            Bool join = after < program->stmt_count && program->stmt_op[after] == static_cast<U8>(StmtOp::Phi);
            if (target == entry || pred[target] != 1 || phi_named[target] || join) continue;
            if (after >= program->stmt_count || program->stmt_op[after] != static_cast<U8>(StmtOp::Label)) continue;
            program->stmt_b[pc] = after;
            program->stmt_flags[pc] |= FlagCompress;
        }
        for (U32 pc = 0; pc < program->stmt_count; ++pc) {
            if (!seen[pc] || program->stmt_op[pc] != static_cast<U8>(StmtOp::Label)) continue;
            if (pc == entry || pred[pc] != 0 || phi_named[pc]) continue;
            for (U32 s = 0; s < program->stmt_count; ++s) {
                if (program->stmt_next[s] == pc) program->stmt_next[s] = program->stmt_next[pc];
            }
            if (u < program->routine_count && program->routine_entry[u] == pc) program->routine_entry[u] = program->stmt_next[pc];
            if (u >= program->routine_count && program->sprite_entry[u - program->routine_count] == pc) program->sprite_entry[u - program->routine_count] = program->stmt_next[pc];
            program->stmt_flags[pc] |= FlagCompress;
        }
        U32 dense = 0;
        for (U32 pc = 0; pc < program->stmt_count; ++pc) {
            if (!seen[pc] || program->stmt_op[pc] != static_cast<U8>(StmtOp::Label)) continue;
            if (pred[pc] == 0 && pc != entry && !phi_named[pc]) continue;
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
            SymId old = program->stmt_dst[pc];
            SymId renamed = dst_intern(program, buf, p);
            program->stmt_dst[pc] = renamed;
            for (U32 s = 0; s < program->stmt_count; ++s) {
                if (!seen[s] || program->stmt_op[s] != static_cast<U8>(StmtOp::Phi)) continue;
                for (U32 a = 0; a < program->stmt_arg_count[s]; ++a) {
                    U32 at = program->stmt_arg_begin[s] + a;
                    if (program->arg_pred_name[at] == old) {
                        program->arg_pred_name[at] = renamed;
                        program->arg_pred[at] = renamed.off;
                    }
                }
            }
        }
    }
    return Status::Ok;
}

static Status pe_specialize_with(Program* program, Arena* arena, SymTab* residual_syms, const Bind* binds, U32 bind_count, const AbsVal* main_args, U32 main_argc, Program* residual, U32* trace, U32 cap, U32* n) noexcept {
    if (program == nullptr || arena == nullptr || residual == nullptr || residual_syms == nullptr) return Status::BadArg;
    if (sym_init(residual_syms, arena) != Status::Ok) return Status::Full;
    Status st = program_init(residual, arena, residual_syms);
    if (st != Status::Ok) return st;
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
    pe.slots = static_cast<AbsVal*>(arena_alloc(arena, sizeof(AbsVal) * (program->slot_count + 1u), alignof(AbsVal)));
    if (pe.slots == nullptr) return Status::Full;
    if (env_init(&pe.env, arena) != Status::Ok || piece_init(&pe.store, arena) != Status::Ok) return Status::Full;
    pe.env_root = EnvRoot{0xffffffffu};
    pe.piece_root = id_none();
    pe.frame_local_root = EnvRoot{0xffffffffu};
    pe.frame_base = 0;
    pe.sprite = program->main_sprite;
    for (U32 c = 0; c < program->class_count; ++c) {
        if (ir_class_none(program_add_class(residual, dst_intern_src(&pe, program->class_name[c])))) return Status::Full;
    }
    for (U32 b = 0; b < program->buf_count; ++b) {
        IrBufId id = program_add_buf(residual, dst_intern_src(&pe, program->buf_name[b]));
        if (id == id_none()) return Status::Full;
        residual->buf_bt[id] = program->buf_bt[b];
        residual->buf_kind[id] = program->buf_kind[b];
        residual->buf_size[id] = program->buf_size[b];
    }
    U32 main_frame = 0;
    if (pe_alloc_frame(&pe, program->sprite_class[program->main_sprite], &main_frame) != Status::Ok) return Status::Full;
    if (pe_init_buffers(&pe) != Status::Ok) return Status::Full;
    pe.frame_base = pe.frame_bases[main_frame];
    pe.frame_class = pe.frame_classes[main_frame];
    pe_refresh_slots(&pe);
    pe.slot_boot = static_cast<I64*>(arena_alloc(arena, sizeof(I64) * (program->slot_count + 1u), 8));
    pe.slot_boot_kind = static_cast<U8*>(arena_alloc(arena, program->slot_count + 1u, 1));
    if (pe.slot_boot == nullptr || pe.slot_boot_kind == nullptr) return Status::Full;
    for (U32 i = 0; i < program->slot_count; ++i) {
        pe.slot_boot[i] = program->slot_init_data != nullptr ? program->slot_init_data[i] : 0;
        pe.slot_boot_kind[i] = program->slot_init_kind != nullptr ? program->slot_init_kind[i] : static_cast<U8>(ValKind::Int);
    }
    for (U32 i = 0; i < bind_count; ++i) {
        if (!ir_slot_live(program, binds[i].slot)) return Status::BadArg;
        AbsVal bound = binds[i].is_static ? (binds[i].kind == static_cast<U8>(ValKind::Bool) ? abs_bool(binds[i].value) : abs_int(binds[i].value)) : abs_dyn(IrAtomId{});
        pe_store_addr(&pe, pe.frame_base + ir_slot_offset(program, binds[i].slot), bound);
        U32 slot_i = 0;
        for (IrSlotId cur = ir_slot_first(program); !ir_slot_none(cur); cur = ir_next_slot(program, cur)) {
            if (cur == binds[i].slot) { pe.slots[slot_i] = bound; break; }
            slot_i += 1;
        }
    }
    pe_refresh_slots(&pe);
    for (U32 r = 0; r < program->routine_count; ++r) copy_routine(&pe, r);

    residual->slots_indexed = 1;
    pe.slot_map = nullptr;
    pe.residual_unit = id_none();
    pe.residual_label = static_cast<U32*>(arena_alloc(arena, sizeof(U32) * (program->stmt_count + 1u), 4));
    if (pe.residual_label == nullptr) return Status::Full;
    for (U32 i = 0; i < program->stmt_count; ++i) pe.residual_label[i] = id_none();
    pe.pred_label = id_none();
    pe.cur_label = id_none();
    pe.live_dynamic = 0;
    pe.param_div = static_cast<U8*>(arena_alloc(arena, program->param_count + 1u, 1));
    pe.slot_div = static_cast<U8*>(arena_alloc(arena, program->slot_count + 1u, 1));
    pe.stmt_div = static_cast<U8*>(arena_alloc(arena, program->stmt_count + 1u, 1));
    if (pe.param_div == nullptr || pe.slot_div == nullptr || pe.stmt_div == nullptr) return Status::Full;

    U32 sprite = program->main_sprite;
    if (program->sprite_param_count[sprite] == 0 || main_argc != program_sprite_value_argc(program, sprite))) return Status::BadArg;
    U8* main_div = static_cast<U8*>(arena_alloc(arena, main_argc + 1u, 1));
    if (main_div == nullptr) return Status::Full;
    U32 extra_n = program->sprite_param_count[sprite];
    AbsVal* extras = static_cast<AbsVal*>(arena_alloc(arena, sizeof(AbsVal) * (extra_n + 1u), alignof(AbsVal)));
    if (extras == nullptr) return Status::Full;
    extras[0] = abs_frame(0, IrAtomId{});
    U32 value_i = 0;
    for (U32 p = 1; p < extra_n; ++p) {
        U32 at = program->sprite_param_begin[sprite] + p;
        if (program->param_type[at] == static_cast<U8>(Type::Frame)) {
            U32 extra_frame = 0;
            if (program->param_class[at] >= program->class_count) return Status::BadArg;
            if (pe_alloc_frame(&pe, program->param_class[at], &extra_frame) != Status::Ok) return Status::Full;
            extras[p] = abs_frame(extra_frame, id_none());
            continue;
        }
        if (value_i >= main_argc || main_args == nullptr) return Status::BadArg;
        extras[p] = main_args[value_i];
        if (program->param_bt[at] == static_cast<U8>(BindTime::Static) && !abs_static(main_args[value_i])) return Status::BadArg;
        if (program->param_bt[at] == static_cast<U8>(BindTime::Dynamic) || !abs_static(main_args[value_i])) main_div[value_i] = static_cast<U8>(BindTime::Dynamic);
        else main_div[value_i] = static_cast<U8>(BindTime::Static);
        if (main_div[value_i] == static_cast<U8>(BindTime::Dynamic)) {
            extras[p] = abs_dyn(main_args[value_i].atom);
            pe.live_dynamic = 1;
        }
        ++value_i;
    }
    if (value_i != main_argc) return Status::BadArg;
    Status divided = program_division(program, main_div, main_argc, pe.param_div, pe.slot_div, pe.stmt_div);
    if (divided != Status::Ok) return divided;
    for (U32 i = 0; i < program->stmt_count; ++i) {
        if (pe.stmt_div[i] == static_cast<U8>(BindTime::Dynamic)) pe.live_dynamic = 1;
    }
    for (U32 i = 0; i < program->slot_count; ++i) {
        if (program->slot_sprite[i] != sprite) continue;
        if (program->slot_bt[i] != static_cast<U8>(BindTime::Static)) continue;
        Bool bound_static = false;
        for (U32 b = 0; b < bind_count; ++b) {
            if (!binds[b].is_static) continue;
            U32 slot_i = 0;
            for (IrSlotId cur = ir_slot_first(program); !ir_slot_none(cur); cur = ir_next_slot(program, cur)) {
                if (cur == binds[b].slot && slot_i == i) bound_static = true;
                slot_i += 1;
            }
        }
        if (!bound_static && program->slot_init_data == nullptr) return Status::BadArg;
        if (!bound_static) {
            // A static slot may keep its constant initializer.
        }
    }
    for (U32 i = 0; i < program->stmt_count; ++i) {
        if (program->stmt_op[i] == static_cast<U8>(StmtOp::Label)) pe.live_dynamic = pe.live_dynamic;
    }
    pe.pc = id_none();
    pe.mode = 0;
    pe.kont_n = 0;
    pe_reserve_sprite(&pe, sprite, extras, extra_n);
    Status driven = pe_drive(&pe);
    if (driven != Status::Ok && pe.status == Status::Ok) pe.status = driven;
    residual->main_sprite = program_find_sprite(residual, dst_find(residual, "main", 4));
    residual->slots_indexed = 1;
    if (pe.status != Status::Ok) return pe.status;
    Status laid = program_layout_classes(residual);
    if (laid != Status::Ok) return laid;
    Status compressed = compress_residual(residual);
    if (compressed != Status::Ok) return compressed;
    Status labels = program_resolve_labels(residual, nullptr);
    if (labels != Status::Ok) return labels;
#if defined(PE_DEBUG)
    Status checked = ir_typecheck(residual, nullptr);
    if (checked != Status::Ok) return checked;
#endif
    if (n != nullptr) *n = pe.trace_n;
    return program_validate(residual);
}

Status pe_specialize_trace(Program* program, Arena* arena, const Bind* binds, U32 bind_count, const AbsVal* main_args, U32 main_argc, Program* residual, U32* trace, U32 cap, U32* n) noexcept {
    if (program == nullptr || arena == nullptr || residual == nullptr) return Status::BadArg;
    SymTab* residual_syms = static_cast<SymTab*>(arena_alloc(arena, sizeof(SymTab), alignof(SymTab)));
    if (residual_syms == nullptr) return Status::Full;
    return pe_specialize_with(program, arena, residual_syms, binds, bind_count, main_args, main_argc, residual, trace, cap, n);
}

Status pe_specialize(Program* program, Arena* arena, const Bind* binds, U32 bind_count, const AbsVal* main_args, U32 main_argc, Program* residual) noexcept {
    return pe_specialize_trace(program, arena, binds, bind_count, main_args, main_argc, residual, nullptr, 0, nullptr);
}

Status pe_specialize_trace(ArcState* st, const Bind* binds, U32 bind_count, const AbsVal* main_args, U32 main_argc, Program* residual, U32* trace, U32 cap, U32* n) noexcept {
    if (st == nullptr || residual == nullptr) return Status::BadArg;
    return pe_specialize_with(&st->program, &st->arena, &st->residual_syms, binds, bind_count, main_args, main_argc, residual, trace, cap, n);
}

Status pe_specialize(ArcState* st, const Bind* binds, U32 bind_count, const AbsVal* main_args, U32 main_argc, Program* residual) noexcept {
    return pe_specialize_trace(st, binds, bind_count, main_args, main_argc, residual, nullptr, 0, nullptr);
}

} // namespace pe
