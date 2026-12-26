#include "pe/api.hpp"
#include "pe/env.hpp"
#include "env_store.hpp"
#include "pe/cesk.hpp"
#include "cesk_store.hpp"
#include "pe/sym.hpp"
#include "pe/num.hpp"
#include "pe/piece.hpp"
#include "pe/step.hpp"

namespace pe {

static_assert(sizeof(Cesk) == sizeof(CeskLayout));
static_assert(alignof(Cesk) == alignof(CeskLayout));

using Kernel = Void (*)(Cesk* machine, const IrStmtId* jobs, U32 count) noexcept;

struct JobLists {
    IrStmtId* ids[static_cast<U32>(StmtOp::Count)];
    U32 count[static_cast<U32>(StmtOp::Count)];
};

struct AtomJobs {
    U32 count[static_cast<U32>(AtomOp::Count)];
    Value value;
};

static Status grow_u32(Arena* arena, U32** ptr, U32 old_cap, U32 new_cap) noexcept {
    U32* next = static_cast<U32*>(arena_alloc(arena, sizeof(U32) * new_cap, 4));
    if (next == nullptr) return Status::Full;
    for (U32 i = 0; i < old_cap; ++i) next[i] = (*ptr)[i];
    *ptr = next;
    return Status::Ok;
}

static Status grow_sym(Arena* arena, SymId** ptr, U32 old_cap, U32 new_cap) noexcept {
    SymId* next = static_cast<SymId*>(arena_alloc(arena, sizeof(SymId) * new_cap, 4));
    if (next == nullptr) return Status::Full;
    for (U32 i = 0; i < old_cap; ++i) next[i] = (*ptr)[i];
    *ptr = next;
    return Status::Ok;
}

static Status grow_env(Cesk* m, U32 need) noexcept {
    if (need <= cestore(m)->env_cap) return Status::Ok;
    U32 cap = cestore(m)->env_cap == 0 ? 8u : cestore(m)->env_cap;
    while (cap < need) cap *= 2u;
    if (grow_sym(cestore(m)->arena, &cestore(m)->env_name, cestore(m)->env_count, cap) != Status::Ok) return Status::Full;
    if (grow_u32(cestore(m)->arena, &cestore(m)->env_addr, cestore(m)->env_count, cap) != Status::Ok) return Status::Full;
    cestore(m)->env_cap = cap;
    return Status::Ok;
}

static Status grow_store(Cesk* m, U32 need) noexcept {
    if (need <= cestore(m)->store_cap) return Status::Ok;
    U32 cap = cestore(m)->store_cap == 0 ? 16u : cestore(m)->store_cap;
    while (cap < need) cap *= 2u;
    I64* data = static_cast<I64*>(arena_alloc(cestore(m)->arena, sizeof(I64) * cap, 8));
    U8* kind = static_cast<U8*>(arena_alloc(cestore(m)->arena, cap, 1));
    if (data == nullptr || kind == nullptr) return Status::Full;
    for (U32 i = 0; i < cestore(m)->store_count; ++i) {
        data[i] = cestore(m)->store_data[i];
        kind[i] = cestore(m)->store_kind[i];
    }
    cestore(m)->store_data = data;
    cestore(m)->store_kind = kind;
    cestore(m)->store_cap = cap;
    return Status::Ok;
}

struct SpriteFrame {
    IrSpriteId sprite;
    IrStmtId pc;
    EnvRoot env_root;
    U8 started;
};

struct MachineExt {
    Cesk cesk;
    Env env;
    PieceTable store;
    SpriteFrame* frames;
    U32 frame_count;
    U32 frame_cap;
    U32 snap_count;
    U32 snap_cap;
    SymId* snap_name;
    U32* snap_addr;
    U32 frame_base;
    IrClassId frame_class;
    IrStmtId pred_label;
    IrStmtId cur_label;
    U8 jumped;
    IrStmtId* kont_pred;
    IrStmtId* kont_label;
    Value* scratch;
    U32 scratch_cap;
    IrStmtId* trace;
    U32 trace_cap;
    U32 trace_n;
    U32* frame_base_tab;
    U32 frame_base_n;
    U32 frame_base_cap;
    Cell* compact_cells;
    U32 compact_cell_cap;
    U32* compact_map;
    U32 compact_map_cap;
    EnvKey* env_keys;
    U32* env_addrs;
    U32 env_live_cap;
    EnvRoot* env_stack;
    U32 env_stack_cap;
    U32 kont_peak;
    U32* buf_desc;
    U32 buf_desc_n;
};

static MachineExt* ext_of(Cesk* m) noexcept { return reinterpret_cast<MachineExt*>(m); }

static Status grow_kont(Cesk* m, U32 need) noexcept {
    if (need <= cestore(m)->kont_cap) return Status::Ok;
    U32 cap = cestore(m)->kont_cap == 0 ? 8u : cestore(m)->kont_cap;
    while (cap < need) cap *= 2u;
    Kont* next = static_cast<Kont*>(arena_alloc(cestore(m)->arena, sizeof(Kont) * cap, alignof(Kont)));
    if (next == nullptr) return Status::Full;
    for (U32 i = 0; i < cestore(m)->kont_count; ++i) next[i] = cestore(m)->kont[i];
    cestore(m)->kont = next;
    cestore(m)->kont_cap = cap;
    MachineExt* ext = ext_of(m);
    IrStmtId* pred = static_cast<IrStmtId*>(arena_alloc(cestore(m)->arena, sizeof(IrStmtId) * cap, alignof(IrStmtId)));
    IrStmtId* label = static_cast<IrStmtId*>(arena_alloc(cestore(m)->arena, sizeof(IrStmtId) * cap, alignof(IrStmtId)));
    if (pred == nullptr || label == nullptr) return Status::Full;
    for (U32 i = 0; i < cestore(m)->kont_count; ++i) {
        pred[i] = ext->kont_pred[i];
        label[i] = ext->kont_label[i];
    }
    ext->kont_pred = pred;
    ext->kont_label = label;
    return Status::Ok;
}

static StoreAddr env_lookup_key(const Cesk* m, EnvKey key) noexcept { return env_find(&ext_of(const_cast<Cesk*>(m))->env, cestore(m)->env_root, key); }
static StoreAddr env_lookup(const Cesk* m, SymId name) noexcept { return env_lookup_key(m, env_key_sym(name)); }

static Status env_bind_key(Cesk* m, EnvKey key, StoreAddr addr) noexcept {
    EnvRoot next = env_root_none();
    Status st = env_insert(&ext_of(m)->env, cestore(m)->env_root, key, addr, &next);
    if (st != Status::Ok) return st;
    cestore(m)->env_root = next;
    cestore(m)->env_count += 1;
    return Status::Ok;
}

static Status env_bind(Cesk* m, SymId name, StoreAddr addr) noexcept { return env_bind_key(m, env_key_sym(name), addr); }

static U32 cesk_store_index(StoreAddr addr) noexcept { return static_cast<U32>(piece_addr_payload(piece_addr_store(addr))); }

static StoreAddr cesk_store_addr(U32 idx) noexcept { return store_addr_piece(piece_addr_from_payload(static_cast<I64>(idx))); }

static Status store_alloc(Cesk* m, Value v, U32* addr) noexcept {
    Cell cell{v.data, v.kind};
    PieceRoot next{};
    PieceAddr at{};
    Status st = piece_push(&ext_of(m)->store, cestore(m)->store_root, cell, &next, &at);
    if (st != Status::Ok) return st;
    cestore(m)->store_root = next;
    cestore(m)->store_count = piece_length(&ext_of(m)->store, cestore(m)->store_root);
    if (addr != nullptr) *addr = static_cast<U32>(piece_addr_payload(at));
    return Status::Ok;
}

static Status store_read(Cesk* m, U32 addr, Value* out) noexcept {
    Cell cell{};
    Status st = piece_get(&ext_of(m)->store, cestore(m)->store_root, piece_addr_from_payload(static_cast<I64>(addr)), &cell);
    if (st != Status::Ok) return st;
    out->data = cell.data;
    out->kind = cell.kind;
    return Status::Ok;
}

static Status store_write(Cesk* m, U32 addr, Value v) noexcept {
    Cell cell{v.data, v.kind};
    PieceRoot next{};
    Status st = piece_set(&ext_of(m)->store, cestore(m)->store_root, piece_addr_from_payload(static_cast<I64>(addr)), cell, &next);
    if (st != Status::Ok) return st;
    cestore(m)->store_root = next;
    return Status::Ok;
}

static Status bind_value(Cesk* m, SymId local, Value v) noexcept {
    U32 addr = 0;
    Status st = store_alloc(m, v, &addr);
    if (st != Status::Ok) return st;
    return env_bind(m, local, cesk_store_addr(addr));
}

static Status snap_push_env(Cesk* m, U32* begin, U32* count) noexcept {
    MachineExt* ext = ext_of(m);
    *begin = ext->snap_count;
    *count = cestore(m)->env_count;
    U32 need = ext->snap_count + cestore(m)->env_count;
    if (need > ext->snap_cap) {
        U32 cap = ext->snap_cap == 0 ? 16u : ext->snap_cap;
        while (cap < need) cap *= 2u;
        if (grow_sym(cestore(m)->arena, &ext->snap_name, ext->snap_count, cap) != Status::Ok) return Status::Full;
        if (grow_u32(cestore(m)->arena, &ext->snap_addr, ext->snap_count, cap) != Status::Ok) return Status::Full;
        ext->snap_cap = cap;
    }
    for (U32 i = 0; i < cestore(m)->env_count; ++i) {
        ext->snap_name[ext->snap_count] = cestore(m)->env_name[i];
        ext->snap_addr[ext->snap_count] = cestore(m)->env_addr[i];
        ext->snap_count += 1;
    }
    return Status::Ok;
}

static Status grow_scratch(Cesk* m, U32 need) noexcept {
    MachineExt* ext = ext_of(m);
    if (need <= ext->scratch_cap) return Status::Ok;
    U32 cap = ext->scratch_cap == 0 ? 8u : ext->scratch_cap;
    while (cap < need) cap *= 2u;
    Value* next = static_cast<Value*>(arena_alloc(cestore(m)->arena, sizeof(Value) * cap, alignof(Value)));
    if (next == nullptr) return Status::Full;
    for (U32 i = 0; i < ext->scratch_cap; ++i) next[i] = ext->scratch[i];
    ext->scratch = next;
    ext->scratch_cap = cap;
    return Status::Ok;
}

static Status note_frame_base(Cesk* m, U32 base) noexcept {
    MachineExt* ext = ext_of(m);
    for (U32 i = 0; i < ext->frame_base_n; ++i) {
        if (ext->frame_base_tab[i] == base) return Status::Ok;
    }
    if (ext->frame_base_n == ext->frame_base_cap) {
        U32 cap = ext->frame_base_cap == 0 ? 4u : ext->frame_base_cap * 2u;
        U32* next = static_cast<U32*>(arena_alloc(cestore(m)->arena, sizeof(U32) * cap, 4));
        if (next == nullptr) return Status::Full;
        for (U32 i = 0; i < ext->frame_base_n; ++i) next[i] = ext->frame_base_tab[i];
        ext->frame_base_tab = next;
        ext->frame_base_cap = cap;
    }
    ext->frame_base_tab[ext->frame_base_n++] = base;
    return Status::Ok;
}

static Status grow_compact(Cesk* m, U32 cells, U32 maps, U32 env) noexcept {
    MachineExt* ext = ext_of(m);
    if (cells > ext->compact_cell_cap) {
        U32 cap = ext->compact_cell_cap == 0 ? 16u : ext->compact_cell_cap;
        while (cap < cells) cap *= 2u;
        Cell* next = static_cast<Cell*>(arena_alloc(cestore(m)->arena, sizeof(Cell) * cap, alignof(Cell)));
        if (next == nullptr) return Status::Full;
        ext->compact_cells = next;
        ext->compact_cell_cap = cap;
    }
    if (maps > ext->compact_map_cap) {
        U32 cap = ext->compact_map_cap == 0 ? 16u : ext->compact_map_cap;
        while (cap < maps) cap *= 2u;
        U32* next = static_cast<U32*>(arena_alloc(cestore(m)->arena, sizeof(U32) * cap, 4));
        if (next == nullptr) return Status::Full;
        ext->compact_map = next;
        ext->compact_map_cap = cap;
    }
    if (env > ext->env_live_cap) {
        U32 cap = ext->env_live_cap == 0 ? 8u : ext->env_live_cap;
        while (cap < env) cap *= 2u;
        EnvKey* keys = static_cast<EnvKey*>(arena_alloc(cestore(m)->arena, sizeof(EnvKey) * cap, alignof(EnvKey)));
        U32* addrs = static_cast<U32*>(arena_alloc(cestore(m)->arena, sizeof(U32) * cap, 4));
        EnvRoot* stack = static_cast<EnvRoot*>(arena_alloc(cestore(m)->arena, sizeof(EnvRoot) * cap, 4));
        if (keys == nullptr || addrs == nullptr || stack == nullptr) return Status::Full;
        ext->env_keys = keys;
        ext->env_addrs = addrs;
        ext->env_stack = stack;
        ext->env_live_cap = cap;
        ext->env_stack_cap = cap;
    }
    return Status::Ok;
}

static Status collect_env_root(Cesk* m, EnvRoot root, U32* count) noexcept {
    MachineExt* ext = ext_of(m);
    U32 n = *count;
    U32 sp = 0;
    EnvRoot at = root;
    while (!env_none(at) || sp != 0) {
        while (!env_none(at)) {
            if (!env_root_live(&ext->env, at)) return Status::Runtime;
            if (sp >= ext->env_stack_cap) return Status::Full;
            ext->env_stack[sp++] = at;
            at = env_left(&ext->env, at);
        }
        at = ext->env_stack[--sp];
        if (n >= ext->env_live_cap) return Status::Full;
        ext->env_keys[n] = env_node_key(&ext->env, at);
        ext->env_addrs[n] = cesk_store_index(env_node_addr(&ext->env, at));
        ++n;
        at = env_right(&ext->env, at);
    }
    *count = n;
    return Status::Ok;
}

static Status snapshot_env_root(Cesk* m, EnvRoot old_root, U32 old_count, EnvKey** keys_out, U32** addrs_out, U32* count_out) noexcept {
    MachineExt* ext = ext_of(m);
    U32 collected = 0;
    if (collect_env_root(m, old_root, &collected) != Status::Ok) return Status::Full;
    EnvKey* keys = static_cast<EnvKey*>(arena_alloc(cestore(m)->arena, sizeof(EnvKey) * (collected + 1u), alignof(EnvKey)));
    U32* addrs = static_cast<U32*>(arena_alloc(cestore(m)->arena, sizeof(U32) * (collected + 1u), 4));
    if (keys == nullptr || addrs == nullptr) return Status::Full;
    for (U32 i = 0; i < collected; ++i) {
        keys[i] = ext->env_keys[i];
        U32 old = ext->env_addrs[i];
        addrs[i] = old < old_count && ext->compact_map[old] != id_none() ? ext->compact_map[old] : old;
    }
    *keys_out = keys;
    *addrs_out = addrs;
    *count_out = collected;
    return Status::Ok;
}

static Status rebuild_env_from_snapshot(Cesk* m, const EnvKey* keys, const U32* addrs, U32 count, EnvRoot* new_root) noexcept {
    MachineExt* ext = ext_of(m);
    EnvRoot root = env_root_none();
    for (U32 i = 0; i < count; ++i) {
        EnvRoot next = env_root_none();
        if (env_insert(&ext->env, root, keys[i], cesk_store_addr(addrs[i]), &next) != Status::Ok) return Status::Full;
        root = next;
    }
    *new_root = root;
    return Status::Ok;
}

static Cell remap_frame_cell(const U32* old_base, const U32* new_base, U32 n, Cell cell) noexcept {
    if (cell.kind != static_cast<U8>(ValKind::Frame) || cell.data < 0) return cell;
    U32 base = static_cast<U32>(cell.data);
    for (U32 f = 0; f < n; ++f) {
        if (old_base[f] == base) {
            cell.data = static_cast<I64>(new_base[f]);
            return cell;
        }
    }
    return cell;
}

static U32 buf_desc_at(const Cesk* m, IrBufId buf) noexcept {
    U32 desc = id_none();
    const MachineExt* ext = ext_of(const_cast<Cesk*>(m));
    if (ext->buf_desc != nullptr) ir_buf_load(ext->buf_desc, sizeof(U32), buf, &desc);
    return desc;
}

static Void set_buf_desc(Cesk* m, IrBufId buf, U32 desc) noexcept {
    MachineExt* ext = ext_of(m);
    if (ext->buf_desc != nullptr) ir_buf_store(ext->buf_desc, sizeof(U32), buf, &desc);
}

static Status compact_store(Cesk* m) noexcept {
    MachineExt* ext = ext_of(m);
    U32 env_n = (env_count(&ext->env) + 1u) * (cestore(m)->kont_count + 1u) + 8u;
    if (grow_compact(m, cestore(m)->store_count + env_n + 1u, cestore(m)->store_count + 1u, env_n + 1u) != Status::Ok) return Status::Full;
    U32 collected = 0;
    if (collect_env_root(m, cestore(m)->env_root, &collected) != Status::Ok) return Status::Full;
    for (U32 k = 0; k < cestore(m)->kont_count; ++k) {
        if (collect_env_root(m, cestore(m)->kont[k].env_begin, &collected) != Status::Ok) return Status::Full;
    }
    for (U32 i = 0; i < cestore(m)->store_count; ++i) ext->compact_map[i] = id_none();
    U32* old_base = static_cast<U32*>(arena_alloc(cestore(m)->arena, sizeof(U32) * (ext->frame_base_n + 1u), 4));
    U32* new_base = static_cast<U32*>(arena_alloc(cestore(m)->arena, sizeof(U32) * (ext->frame_base_n + 1u), 4));
    if (old_base == nullptr || new_base == nullptr) return Status::Full;
    U32 next = 0;
    for (U32 f = 0; f < ext->frame_base_n; ++f) {
        U32 base = ext->frame_base_tab[f];
        old_base[f] = base;
        new_base[f] = base;
        if (base >= cestore(m)->store_count) continue;
        Value header{};
        if (store_read(m, base, &header) != Status::Ok) continue;
        if (header.kind != static_cast<U8>(ValKind::Frame) || header.data < 0) continue;
        IrClassId cls = ir_class_from_word(header.data);
        U32 span = 1u;
        if (ir_class_live(cestore(m)->program, cls)) span += ir_class_slot_count(cestore(m)->program, cls);
        U32 neu = next;
        for (U32 i = 0; i < span && base + i < cestore(m)->store_count; ++i) {
            Cell cell{};
            if (piece_get(&ext->store, cestore(m)->store_root, piece_addr_from_payload(static_cast<I64>(base + i)), &cell) != Status::Ok) return Status::Runtime;
            ext->compact_cells[next] = cell;
            ext->compact_map[base + i] = next;
            ++next;
        }
        new_base[f] = neu;
        ext->frame_base_tab[f] = neu;
        if (ext->frame_base == base) ext->frame_base = neu;
    }
    for (U32 f = 0; f < ext->frame_base_n; ++f) {
        U32 base = new_base[f];
        if (base >= next) continue;
        U32 cls_span = 1u;
        if (ext->compact_cells[base].kind == static_cast<U8>(ValKind::Frame) && ext->compact_cells[base].data >= 0) {
            IrClassId cls = ir_class_from_word(ext->compact_cells[base].data);
            if (ir_class_live(cestore(m)->program, cls)) cls_span += ir_class_slot_count(cestore(m)->program, cls);
        }
        for (U32 i = 1; i < cls_span && base + i < next; ++i) {
            ext->compact_cells[base + i] = remap_frame_cell(old_base, new_base, ext->frame_base_n, ext->compact_cells[base + i]);
        }
    }
    U32* old_buf = static_cast<U32*>(arena_alloc(cestore(m)->arena, sizeof(U32) * (ext->buf_desc_n + 1u), 4));
    U32* new_buf = static_cast<U32*>(arena_alloc(cestore(m)->arena, sizeof(U32) * (ext->buf_desc_n + 1u), 4));
    U32* old_desc = static_cast<U32*>(arena_alloc(cestore(m)->arena, sizeof(U32) * (ext->buf_desc_n + 1u), 4));
    if (old_buf == nullptr || new_buf == nullptr || old_desc == nullptr) return Status::Full;
    U32 b = 0;
    for (IrBufId buf = ir_buf_first(cestore(m)->program); !ir_buf_none(buf); buf = ir_next_buf(cestore(m)->program, buf)) {
        U32 desc = buf_desc_at(m, buf);
        old_desc[b] = desc;
        old_buf[b] = id_none();
        new_buf[b] = id_none();
        if (desc + 2u >= cestore(m)->store_count) {
            ++b;
            continue;
        }
        Value base_cell{};
        Value len_cell{};
        Value born_cell{};
        if (store_read(m, desc, &base_cell) != Status::Ok || store_read(m, desc + 1u, &len_cell) != Status::Ok || store_read(m, desc + 2u, &born_cell) != Status::Ok) return Status::Runtime;
        U32 neu_desc = next;
        ext->compact_cells[next++] = Cell{base_cell.data, base_cell.kind};
        ext->compact_cells[next++] = Cell{len_cell.data, len_cell.kind};
        ext->compact_cells[next++] = Cell{born_cell.data, born_cell.kind};
        ext->compact_map[desc] = neu_desc;
        ext->compact_map[desc + 1u] = neu_desc + 1u;
        ext->compact_map[desc + 2u] = neu_desc + 2u;
        set_buf_desc(m, buf, neu_desc);
        if (base_cell.data < 0 || len_cell.data < 0) {
            ++b;
            continue;
        }
        U32 base = static_cast<U32>(base_cell.data);
        U32 len = static_cast<U32>(len_cell.data);
        old_buf[b] = base;
        U32 neu = next;
        for (U32 i = 0; i < len && base + i < cestore(m)->store_count; ++i) {
            Cell cell{};
            if (piece_get(&ext->store, cestore(m)->store_root, piece_addr_from_payload(static_cast<I64>(base + i)), &cell) != Status::Ok) return Status::Runtime;
            ext->compact_cells[next] = remap_frame_cell(old_base, new_base, ext->frame_base_n, cell);
            ext->compact_map[base + i] = next;
            ++next;
        }
        new_buf[b] = neu;
        ext->compact_cells[neu_desc].data = static_cast<I64>(neu);
        ++b;
    }
    for (U32 i = 0; i < collected; ++i) {
        U32 addr = ext->env_addrs[i];
        if (addr >= cestore(m)->store_count || ext->compact_map[addr] != id_none()) continue;
        Cell cell{};
        if (piece_get(&ext->store, cestore(m)->store_root, piece_addr_from_payload(static_cast<I64>(addr)), &cell) != Status::Ok) return Status::Runtime;
        ext->compact_cells[next] = remap_frame_cell(old_base, new_base, ext->frame_base_n, cell);
        ext->compact_map[addr] = next;
        ++next;
    }
    U32 old_count = cestore(m)->store_count;
    PieceRoot root{};
    if (piece_rebuild(&ext->store, ext->compact_cells, next, &root) != Status::Ok) return Status::Full;
    cestore(m)->store_root = root;
    cestore(m)->store_count = next;
    EnvKey* current_keys = nullptr;
    U32* current_addrs = nullptr;
    U32 current_n = 0;
    if (snapshot_env_root(m, cestore(m)->env_root, old_count, &current_keys, &current_addrs, &current_n) != Status::Ok) return Status::Full;
    EnvKey** kont_keys = static_cast<EnvKey**>(arena_alloc(cestore(m)->arena, sizeof(EnvKey*) * (cestore(m)->kont_count + 1u), alignof(EnvKey*)));
    U32** kont_addrs = static_cast<U32**>(arena_alloc(cestore(m)->arena, sizeof(U32*) * (cestore(m)->kont_count + 1u), alignof(U32*)));
    U32* kont_ns = static_cast<U32*>(arena_alloc(cestore(m)->arena, sizeof(U32) * (cestore(m)->kont_count + 1u), 4));
    if (kont_keys == nullptr || kont_addrs == nullptr || kont_ns == nullptr) return Status::Full;
    for (U32 k = 0; k < cestore(m)->kont_count; ++k) {
        if (snapshot_env_root(m, cestore(m)->kont[k].env_begin, old_count, &kont_keys[k], &kont_addrs[k], &kont_ns[k]) != Status::Ok) return Status::Full;
    }
    envstore(&ext->env)->count = 0;
    if (rebuild_env_from_snapshot(m, current_keys, current_addrs, current_n, &cestore(m)->env_root) != Status::Ok) return Status::Full;
    cestore(m)->env_count = current_n;
    for (U32 k = 0; k < cestore(m)->kont_count; ++k) {
        if (rebuild_env_from_snapshot(m, kont_keys[k], kont_addrs[k], kont_ns[k], &cestore(m)->kont[k].env_begin) != Status::Ok) return Status::Full;
        cestore(m)->kont[k].env_count = kont_ns[k];
    }
    return Status::Ok;
}

static Status compact_store_unused(Cesk* m) noexcept {
    MachineExt* ext = ext_of(m);
    if (cestore(m)->store_count == 0) return Status::Ok;
    U32* map = static_cast<U32*>(arena_alloc(cestore(m)->arena, sizeof(U32) * cestore(m)->store_count, 4));
    if (map == nullptr) return Status::Full;
    for (U32 i = 0; i < cestore(m)->store_count; ++i) map[i] = id_none();
    for (U32 i = 0; i < cestore(m)->env_count; ++i) {
        if (cestore(m)->env_addr[i] < cestore(m)->store_count) map[cestore(m)->env_addr[i]] = 0;
    }
    for (U32 k = 0; k < cestore(m)->kont_count; ++k) {
        U32 begin = 0;
        U32 count = cestore(m)->kont[k].env_count;
        for (U32 i = 0; i < count; ++i) {
            U32 addr = ext->snap_addr[begin + i];
            if (addr < cestore(m)->store_count) map[addr] = 0;
        }
    }
    U32 next = 0;
    for (U32 i = 0; i < cestore(m)->store_count; ++i) {
        if (map[i] == id_none()) continue;
        map[i] = next;
        cestore(m)->store_data[next] = cestore(m)->store_data[i];
        cestore(m)->store_kind[next] = cestore(m)->store_kind[i];
        ++next;
    }
    for (U32 i = 0; i < cestore(m)->env_count; ++i) cestore(m)->env_addr[i] = map[cestore(m)->env_addr[i]];
    for (U32 i = 0; i < ext->snap_count; ++i) {
        if (ext->snap_addr[i] < cestore(m)->store_count && map[ext->snap_addr[i]] != id_none()) ext->snap_addr[i] = map[ext->snap_addr[i]];
    }
    cestore(m)->store_count = next;
    return Status::Ok;
}

static Status snap_restore(Cesk* m, U32 begin, U32 count) noexcept {
    MachineExt* ext = ext_of(m);
    cestore(m)->env_count = 0;
    if (grow_env(m, count) != Status::Ok) return Status::Full;
    for (U32 i = 0; i < count; ++i) {
        cestore(m)->env_name[i] = ext->snap_name[begin + i];
        cestore(m)->env_addr[i] = ext->snap_addr[begin + i];
    }
    cestore(m)->env_count = count;
    return Status::Ok;
}

static Void atom_eval_int(Cesk* m, IrAtomId atom, AtomJobs* jobs) noexcept {
    jobs->value.data = ir_atom_payload(cestore(m)->program, atom);
    jobs->value.kind = ir_atom_kind(cestore(m)->program, atom);
}

static Void atom_eval_float(Cesk* m, IrAtomId atom, AtomJobs* jobs) noexcept {
    jobs->value.data = ir_atom_payload(cestore(m)->program, atom);
    jobs->value.kind = ir_atom_kind(cestore(m)->program, atom);
}

static Void atom_eval_bool(Cesk* m, IrAtomId atom, AtomJobs* jobs) noexcept {
    jobs->value.data = ir_atom_payload(cestore(m)->program, atom);
    jobs->value.kind = static_cast<U8>(ValKind::Bool);
}

static Void atom_eval_local(Cesk* m, IrAtomId atom, AtomJobs* jobs) noexcept {
    SymId name = ir_atom_name(cestore(m)->program, atom);
    StoreAddr found = env_lookup(m, name);
    U32 addr = cesk_store_index(found);
    if (store_addr_none(found) || addr >= cestore(m)->store_count) {
        cestore(m)->status = Status::Runtime;
        return;
    }
    if (store_read(m, addr, &jobs->value) != Status::Ok) cestore(m)->status = Status::Runtime;
}

static Bool slot_private_here(Cesk* m, IrSlotId slot) noexcept {
    if (!ir_slot_live(cestore(m)->program, slot)) return false;
    if (cestore(m)->unit_kind != static_cast<U8>(UnitKind::Sprite)) return false;
    return ir_slot_sprite(cestore(m)->program, slot) == cestore(m)->sprite;
}

static U32 slot_field_addr(Cesk* m, IrSlotId slot) noexcept { return ext_of(m)->frame_base + ir_slot_offset(cestore(m)->program, slot); }

static Bool slot_addr_on_frame(Cesk* m, IrSlotId slot, SymId frame_name, U32* addr) noexcept {
    if (!slot_private_here(m, slot) || sym_none(frame_name)) return false;
    StoreAddr found = env_lookup(m, frame_name);
    if (store_addr_none(found)) return false;
    U32 cell = cesk_store_index(found);
    Value frame{};
    if (store_read(m, cell, &frame) != Status::Ok) return false;
    if (frame.kind != static_cast<U8>(ValKind::Frame) || frame.data < 0) return false;
    U32 base = static_cast<U32>(frame.data);
    if (base >= cestore(m)->store_count) return false;
    Value header{};
    if (store_read(m, base, &header) != Status::Ok) return false;
    if (header.kind != static_cast<U8>(ValKind::Frame) || header.data < 0) return false;
    if (ir_class_from_word(header.data) != ir_slot_class(cestore(m)->program, slot)) return false;
    *addr = base + ir_slot_offset(cestore(m)->program, slot);
    return *addr < cestore(m)->store_count;
}

static Status alloc_frame_instance(Cesk* m, IrClassId cls, Value* out) noexcept {
    if (!ir_class_live(cestore(m)->program, cls)) return Status::BadArg;
    U32 base = cestore(m)->store_count;
    Value header{ir_class_word(cls), static_cast<U8>(ValKind::Frame)};
    U32 addr = 0;
    if (store_alloc(m, header, &addr) != Status::Ok || addr != base) return Status::Full;
    U32 field = 0;
    for (IrSlotId slot = ir_slot_first(cestore(m)->program); !ir_slot_none(slot); slot = ir_next_slot(cestore(m)->program, slot)) {
        if (ir_slot_class(cestore(m)->program, slot) != cls) continue;
        Value init{0, static_cast<U8>(ValKind::Int)};
        init.data = ir_slot_init_data(cestore(m)->program, slot);
        init.kind = ir_slot_init_kind(cestore(m)->program, slot);
        if (store_alloc(m, init, &addr) != Status::Ok || addr != base + 1u + field) return Status::Full;
        ++field;
    }
    if (field != ir_class_slot_count(cestore(m)->program, cls)) return Status::Runtime;
    if (note_frame_base(m, base) != Status::Ok) return Status::Full;
    out->data = static_cast<I64>(base);
    out->kind = static_cast<U8>(ValKind::Frame);
    return Status::Ok;
}

static Bool enter_frame_instance(Cesk* m, Value frame) noexcept {
    if (frame.kind != static_cast<U8>(ValKind::Frame) || frame.data < 0) return false;
    U32 base = static_cast<U32>(frame.data);
    if (base >= cestore(m)->store_count) return false;
    Value header{};
    if (store_read(m, base, &header) != Status::Ok) return false;
    if (header.kind != static_cast<U8>(ValKind::Frame) || header.data < 0) return false;
    IrClassId cls = ir_class_from_word(header.data);
    if (!ir_sprite_live(cestore(m)->program, cestore(m)->sprite) || cls != ir_sprite_class(cestore(m)->program, cestore(m)->sprite)) return false;
    if (base + 1u + ir_class_slot_count(cestore(m)->program, cls) > cestore(m)->store_count) return false;
    ext_of(m)->frame_base = base;
    ext_of(m)->frame_class = cls;
    return true;
}

static Status bind_sprite_slots(Cesk* m) noexcept {
    if (cestore(m)->unit_kind != static_cast<U8>(UnitKind::Sprite)) return Status::Ok;
    for (IrSlotId slot = ir_sprite_slot_first(cestore(m)->program, cestore(m)->sprite); !ir_slot_none(slot); slot = ir_sprite_slot_next(cestore(m)->program, cestore(m)->sprite, slot)) {
        if (env_bind_key(m, env_key_slot(slot), cesk_store_addr(slot_field_addr(m, slot))) != Status::Ok) return Status::Full;
    }
    return Status::Ok;
}

static Void atom_eval_slot(Cesk* m, IrAtomId atom, AtomJobs* jobs) noexcept {
    IrSlotId slot = ir_atom_slot(cestore(m)->program, atom);
    U32 addr = id_none();
    if (!slot_addr_on_frame(m, slot, ir_atom_frame(cestore(m)->program, atom), &addr)) {
        cestore(m)->status = Status::Runtime;
        return;
    }
    if (store_read(m, addr, &jobs->value) != Status::Ok) cestore(m)->status = Status::Runtime;
}

static Status eval_atom(Cesk* m, IrAtomId atom, Value* out) noexcept {
    if (!ir_atom_live(cestore(m)->program, atom)) return Status::Runtime;
    AtomJobs jobs{};
    U32 op = ir_atom_op(cestore(m)->program, atom);
    if (op >= static_cast<U32>(AtomOp::Count)) return Status::Runtime;
    jobs.count[op] = 1;
    if (jobs.count[static_cast<U32>(AtomOp::Int)]) atom_eval_int(m, atom, &jobs);
    if (jobs.count[static_cast<U32>(AtomOp::Bool)]) atom_eval_bool(m, atom, &jobs);
    if (jobs.count[static_cast<U32>(AtomOp::Local)]) atom_eval_local(m, atom, &jobs);
    if (jobs.count[static_cast<U32>(AtomOp::Slot)]) atom_eval_slot(m, atom, &jobs);
    if (jobs.count[static_cast<U32>(AtomOp::Float)]) atom_eval_float(m, atom, &jobs);
    if (cestore(m)->status != Status::Ok) return cestore(m)->status;
    *out = jobs.value;
    return Status::Ok;
}

static Void advance(Cesk* m) noexcept {
    IrStmtId next = ir_stmt_next(cestore(m)->program, cestore(m)->pc);
    if (ir_stmt_none(next)) {
        cestore(m)->status = Status::Runtime;
        return;
    }
    cestore(m)->pc = next;
}

static Status eval_stmt_args(Cesk* m, IrStmtId pc, Value* args, U32 argc) noexcept {
    U32 a = 0;
    for (IrArgId arg = ir_stmt_arg_first(cestore(m)->program, pc); !ir_arg_none(arg); arg = ir_stmt_arg_next(cestore(m)->program, pc, arg)) {
        if (a >= argc) break;
        if (eval_atom(m, ir_arg_atom(cestore(m)->program, arg), &args[a]) != Status::Ok) return cestore(m)->status;
        ++a;
    }
    return Status::Ok;
}

static Void kernel_let(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        Value v{};
        if (eval_atom(m, ir_stmt_a_atom(cestore(m)->program, pc), &v) != Status::Ok) return;
        if (bind_value(m, ir_stmt_dst(cestore(m)->program, pc), v) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        cestore(m)->pc = pc;
        advance(m);
    }
}

static Void kernel_bin(Cesk* m, const IrStmtId* jobs, U32 count, U8 op) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        Value a{};
        Value b{};
        if (eval_atom(m, ir_stmt_a_atom(cestore(m)->program, pc), &a) != Status::Ok) return;
        if (eval_atom(m, ir_stmt_b_atom(cestore(m)->program, pc), &b) != Status::Ok) return;
        if (a.kind != b.kind) {
            cestore(m)->status = Status::Type;
            return;
        }
        if (!num_bin_ok(a, b, op)) {
            cestore(m)->status = Status::Runtime;
            return;
        }
        Value r = num_bin(a, b, op);
        if (bind_value(m, ir_stmt_dst(cestore(m)->program, pc), r) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        cestore(m)->pc = pc;
        advance(m);
    }
}

static Void kernel_add(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Add)); }
static Void kernel_sub(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Sub)); }
static Void kernel_mul(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Mul)); }
static Void kernel_eq(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Eq)); }
static Void kernel_lt(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Lt)); }
static Void kernel_div(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Div)); }
static Void kernel_mod(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Mod)); }
static Void kernel_ne(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Ne)); }
static Void kernel_gt(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Gt)); }
static Void kernel_le(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Le)); }
static Void kernel_ge(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Ge)); }
static Void kernel_shl(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Shl)); }
static Void kernel_shr(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Shr)); }
static Void kernel_bit_and(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::BitAnd)); }
static Void kernel_bit_xor(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::BitXor)); }
static Void kernel_bit_or(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::BitOr)); }
static Void kernel_log_and(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::LogAnd)); }
static Void kernel_log_or(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::LogOr)); }

static Void kernel_unary(Cesk* m, const IrStmtId* jobs, U32 count, U8 op) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        Value a{};
        if (eval_atom(m, ir_stmt_a_atom(cestore(m)->program, pc), &a) != Status::Ok) return;
        Value r = num_unary(a, op);
        if (bind_value(m, ir_stmt_dst(cestore(m)->program, pc), r) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        cestore(m)->pc = pc;
        advance(m);
    }
}

static Void kernel_neg(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_unary(m, jobs, count, static_cast<U8>(StmtOp::Neg)); }
static Void kernel_not(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_unary(m, jobs, count, static_cast<U8>(StmtOp::Not)); }
static Void kernel_bit_not(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_unary(m, jobs, count, static_cast<U8>(StmtOp::BitNot)); }
static Void kernel_pos(Cesk* m, const IrStmtId* jobs, U32 count) noexcept { kernel_unary(m, jobs, count, static_cast<U8>(StmtOp::Pos)); }

static Void kernel_cast(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        Value a{};
        Value r{};
        if (eval_atom(m, ir_stmt_a_atom(cestore(m)->program, pc), &a) != Status::Ok) return;
        if (!num_convert(a, ir_stmt_type(cestore(m)->program, pc), &r)) {
            cestore(m)->status = Status::Type;
            return;
        }
        if (bind_value(m, ir_stmt_dst(cestore(m)->program, pc), r) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        cestore(m)->pc = pc;
        advance(m);
    }
}

static Void kernel_sizeof(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        U8 size = static_cast<U8>(ir_stmt_c_size(cestore(m)->program, pc));
        if (!ir_atom_none(ir_stmt_a_atom(cestore(m)->program, pc))) {
            Value a{};
            if (eval_atom(m, ir_stmt_a_atom(cestore(m)->program, pc), &a) != Status::Ok) return;
            size = type_size(a.kind);
        }
        Value r{static_cast<I64>(size), static_cast<U8>(ValKind::Int)};
        if (bind_value(m, ir_stmt_dst(cestore(m)->program, pc), r) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        cestore(m)->pc = pc;
        advance(m);
    }
}

static Void kernel_comma(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        Value a{};
        Value b{};
        if (eval_atom(m, ir_stmt_a_atom(cestore(m)->program, pc), &a) != Status::Ok) return;
        if (eval_atom(m, ir_stmt_b_atom(cestore(m)->program, pc), &b) != Status::Ok) return;
        if (bind_value(m, ir_stmt_dst(cestore(m)->program, pc), b) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        cestore(m)->pc = pc;
        advance(m);
    }
}

static Void kernel_select(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        Value cond{};
        Value yes{};
        Value no{};
        if (eval_atom(m, ir_stmt_a_atom(cestore(m)->program, pc), &cond) != Status::Ok) return;
        if (eval_atom(m, ir_stmt_b_atom(cestore(m)->program, pc), &yes) != Status::Ok) return;
        if (eval_atom(m, ir_stmt_c_atom(cestore(m)->program, pc), &no) != Status::Ok) return;
        Value r = cond.data != 0 ? yes : no;
        if (bind_value(m, ir_stmt_dst(cestore(m)->program, pc), r) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        cestore(m)->pc = pc;
        advance(m);
    }
}

static Void kernel_store(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        Value v{};
        if (eval_atom(m, ir_stmt_a_atom(cestore(m)->program, pc), &v) != Status::Ok) return;
        IrSlotId slot = ir_stmt_slot(cestore(m)->program, pc);
        SymId frame_name = SymId{};
        IrAtomId b_atom = ir_stmt_b_atom(cestore(m)->program, pc);
        if (ir_atom_live(cestore(m)->program, b_atom) && ir_atom_op(cestore(m)->program, b_atom) == static_cast<U8>(AtomOp::Local)) {
            frame_name = ir_atom_name(cestore(m)->program, b_atom);
        }
        U32 addr = id_none();
        if (!slot_addr_on_frame(m, slot, frame_name, &addr)) {
            cestore(m)->status = Status::Runtime;
            return;
        }
        if (store_write(m, addr, v) != Status::Ok) {
            cestore(m)->status = Status::Runtime;
            return;
        }
        cestore(m)->pc = pc;
        advance(m);
    }
}

static Void kernel_if(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        Value v{};
        if (eval_atom(m, ir_stmt_a_atom(cestore(m)->program, pc), &v) != Status::Ok) return;
        cestore(m)->pc = v.data != 0 ? ir_stmt_b_stmt(cestore(m)->program, pc) : ir_stmt_c_stmt(cestore(m)->program, pc);
        if (ir_stmt_none(cestore(m)->pc)) cestore(m)->status = Status::Runtime;
    }
}

static Void kernel_call(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        IrRoutineId routine = ir_stmt_c_routine(cestore(m)->program, pc);
        U32 argc = ir_stmt_arg_count(cestore(m)->program, pc);
        if (grow_scratch(m, argc + 1u) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        Value* args = ext_of(m)->scratch;
        if (eval_stmt_args(m, pc, args, argc) != Status::Ok) return;
        if (grow_kont(m, cestore(m)->kont_count + 1u) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        Kont* k = &cestore(m)->kont[cestore(m)->kont_count++];
        if (cestore(m)->kont_count > ext_of(m)->kont_peak) ext_of(m)->kont_peak = cestore(m)->kont_count;
        k->op = static_cast<U8>(KontOp::Return);
        k->unit_kind = cestore(m)->unit_kind;
        k->sprite = cestore(m)->sprite;
        k->routine = cestore(m)->routine;
        k->pc = ir_stmt_next(cestore(m)->program, pc);
        k->dst_local = ir_stmt_dst(cestore(m)->program, pc);
        k->env_begin = cestore(m)->env_root;
        k->env_count = cestore(m)->env_count;
        ext_of(m)->kont_pred[cestore(m)->kont_count - 1u] = ext_of(m)->pred_label;
        ext_of(m)->kont_label[cestore(m)->kont_count - 1u] = ext_of(m)->cur_label;
        ext_of(m)->pred_label = IrStmtId{};
        ext_of(m)->cur_label = IrStmtId{};
        ext_of(m)->jumped = 0;
        cestore(m)->env_root = env_root_none();
        cestore(m)->env_count = 0;
        cestore(m)->unit_kind = static_cast<U8>(UnitKind::Routine);
        cestore(m)->routine = routine;
        cestore(m)->sprite = IrSpriteId{};
        cestore(m)->pc = ir_routine_entry(cestore(m)->program, routine);
        U32 a = 0;
        for (IrParamId pname_id = ir_routine_param_first(cestore(m)->program, routine); a < argc; pname_id = ir_next_param(cestore(m)->program, pname_id)) {
            SymId pname = ir_param_name(cestore(m)->program, pname_id);
            if (bind_value(m, pname, args[a]) != Status::Ok) {
                cestore(m)->status = Status::Full;
                return;
            }
            ++a;
        }
    }
}

static Void kernel_tail(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        IrSpriteId sprite = ir_stmt_c_sprite(cestore(m)->program, pc);
        U32 argc = ir_stmt_arg_count(cestore(m)->program, pc);
        if (argc != ir_sprite_param_count(cestore(m)->program, sprite)) {
            cestore(m)->status = Status::BadArg;
            return;
        }
        if (grow_scratch(m, argc + 1u) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        Value* args = ext_of(m)->scratch;
        if (eval_stmt_args(m, pc, args, argc) != Status::Ok) return;
        cestore(m)->env_root = env_root_none();
        cestore(m)->env_count = 0;
        cestore(m)->unit_kind = static_cast<U8>(UnitKind::Sprite);
        cestore(m)->sprite = sprite;
        cestore(m)->routine = IrRoutineId{};
        cestore(m)->pc = ir_sprite_entry(cestore(m)->program, sprite);
        ext_of(m)->pred_label = IrStmtId{};
        ext_of(m)->cur_label = IrStmtId{};
        ext_of(m)->jumped = 0;
        if (argc == 0 || !enter_frame_instance(m, args[0])) {
            cestore(m)->status = Status::Type;
            return;
        }
        U32 a = 0;
        for (IrParamId pname_id = ir_sprite_param_first(cestore(m)->program, sprite); a < argc; pname_id = ir_next_param(cestore(m)->program, pname_id)) {
            SymId pname = ir_param_name(cestore(m)->program, pname_id);
            if (bind_value(m, pname, args[a]) != Status::Ok) {
                cestore(m)->status = Status::Full;
                return;
            }
            ++a;
        }
        if (bind_sprite_slots(m) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        if (compact_store(m) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
    }
}

static Void kernel_return(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        Value v{};
        if (eval_atom(m, ir_stmt_a_atom(cestore(m)->program, pc), &v) != Status::Ok) return;
        if (cestore(m)->kont_count == 0) {
            cestore(m)->status = Status::Runtime;
            return;
        }
        Kont k = cestore(m)->kont[--cestore(m)->kont_count];
        if (k.op != static_cast<U8>(KontOp::Return)) {
            cestore(m)->status = Status::Runtime;
            return;
        }
        ext_of(m)->pred_label = ext_of(m)->kont_pred[cestore(m)->kont_count];
        ext_of(m)->cur_label = ext_of(m)->kont_label[cestore(m)->kont_count];
        ext_of(m)->jumped = 0;
        cestore(m)->env_root = k.env_begin;
        cestore(m)->env_count = k.env_count;
        if (bind_value(m, k.dst_local, v) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        cestore(m)->unit_kind = k.unit_kind;
        cestore(m)->sprite = k.sprite;
        cestore(m)->routine = k.routine;
        cestore(m)->pc = k.pc;
        if (ir_stmt_none(cestore(m)->pc)) {
            cestore(m)->status = Status::Runtime;
            return;
        }
        if (compact_store(m) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
    }
}

static Status frame_grow(MachineExt* ext, U32 need) noexcept {
    if (need <= ext->frame_cap) return Status::Ok;
    U32 cap = ext->frame_cap == 0 ? 4u : ext->frame_cap;
    while (cap < need) cap *= 2u;
    SpriteFrame* next = static_cast<SpriteFrame*>(arena_alloc(cestore(&ext->cesk)->arena, sizeof(SpriteFrame) * cap, alignof(SpriteFrame)));
    if (next == nullptr) return Status::Full;
    for (U32 i = 0; i < ext->frame_count; ++i) next[i] = ext->frames[i];
    ext->frames = next;
    ext->frame_cap = cap;
    return Status::Ok;
}

static Void kernel_frame(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        IrSpriteId sprite = ir_stmt_c_sprite(cestore(m)->program, pc);
        if (ir_stmt_arg_count(cestore(m)->program, pc) != 0) {
            cestore(m)->status = Status::BadArg;
            return;
        }
        MachineExt* ext = ext_of(m);
        if (frame_grow(ext, ext->frame_count + 1u) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        U32 id = ext->frame_count++;
        ext->frames[id].sprite = sprite;
        ext->frames[id].pc = ir_sprite_entry(cestore(m)->program, sprite);
        ext->frames[id].env_root = env_root_none();
        ext->frames[id].started = 0;
        Value frame_val{static_cast<I64>(id), static_cast<U8>(ValKind::Frame)};
        if (bind_value(m, ir_stmt_dst(cestore(m)->program, pc), frame_val) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        cestore(m)->pc = pc;
        advance(m);
    }
}

static Void kernel_tail_frame(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        Value v{};
        if (eval_atom(m, ir_stmt_a_atom(cestore(m)->program, pc), &v) != Status::Ok) return;
        if (v.kind != static_cast<U8>(ValKind::Frame) || v.data < 0) {
            cestore(m)->status = Status::Type;
            return;
        }
        MachineExt* ext = ext_of(m);
        U32 argc = ir_stmt_arg_count(cestore(m)->program, pc);
        if (grow_scratch(m, argc + 1u) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        Value* args = ext_of(m)->scratch;
        if (eval_stmt_args(m, pc, args, argc) != Status::Ok) return;
        U32 target = id_none();
        IrSpriteId sprite{};
        Value inst = argc != 0 ? args[0] : v;
        if (inst.kind == static_cast<U8>(ValKind::Frame) && inst.data >= 0) {
            U32 base = static_cast<U32>(inst.data);
            if (base < cestore(m)->store_count) {
                Value header{};
                if (store_read(m, base, &header) == Status::Ok && header.kind == static_cast<U8>(ValKind::Frame) && header.data >= 0) {
                    IrClassId cls = ir_class_from_word(header.data);
                    U32 match_n = 0;
                    U32 other_n = 0;
                    IrSpriteId only{};
                    IrSpriteId other{};
                    U32 fit_n = 0;
                    U32 fit_other_n = 0;
                    IrSpriteId fit_only{};
                    IrSpriteId fit_other{};
                    for (IrSpriteId s = ir_sprite_first(cestore(m)->program); !ir_sprite_none(s); s = ir_next_sprite(cestore(m)->program, s)) {
                        if (ir_sprite_class(cestore(m)->program, s) != cls) continue;
                        if (ir_sprite_param_count(cestore(m)->program, s) != argc) continue;
                        Bool fit = true;
                        Bool exact = true;
                        U32 a = 0;
                        for (IrParamId param = ir_sprite_param_first(cestore(m)->program, s); !ir_param_none(param) && a < argc; param = ir_sprite_param_next(cestore(m)->program, s, param), ++a) {
                            U8 want = ir_param_type(cestore(m)->program, param);
                            Bool frame_arg = args[a].kind == static_cast<U8>(ValKind::Frame);
                            Bool addr_arg = args[a].kind == static_cast<U8>(ValKind::Addr) || frame_arg;
                            if (want == static_cast<U8>(Type::Frame)) {
                                if (!frame_arg || args[a].data < 0) fit = false;
                                else {
                                    Value arg_header{};
                                    IrClassId want_cls = ir_param_class(cestore(m)->program, param);
                                    if (store_read(m, static_cast<U32>(args[a].data), &arg_header) != Status::Ok || arg_header.kind != static_cast<U8>(ValKind::Frame) || arg_header.data < 0 || ir_class_from_word(arg_header.data) != want_cls) fit = false;
                                }
                            } else if (want == static_cast<U8>(Type::Addr)) {
                                if (!addr_arg) fit = false;
                            } else if (frame_arg) {
                                fit = false;
                            } else if (want == static_cast<U8>(Type::Bool)) {
                                if (args[a].kind != static_cast<U8>(ValKind::Bool)) fit = false;
                            } else if (want == static_cast<U8>(Type::Int)) {
                                if (!type_is_int(args[a].kind)) fit = false;
                            } else if (type_is_num(want) && args[a].kind != type_kind(want)) {
                                exact = false;
                                IrAtomId atom{};
                                U32 at = 0;
                                for (IrArgId arg = ir_stmt_arg_first(cestore(m)->program, pc); !ir_arg_none(arg); arg = ir_stmt_arg_next(cestore(m)->program, pc, arg), ++at) {
                                    if (at == a) {
                                        atom = ir_arg_atom(cestore(m)->program, arg);
                                        break;
                                    }
                                }
                                Bool literal = ir_atom_live(cestore(m)->program, atom) && (ir_atom_op(cestore(m)->program, atom) == static_cast<U8>(AtomOp::Int) || ir_atom_op(cestore(m)->program, atom) == static_cast<U8>(AtomOp::Float));
                                if (!literal || !literal_fits(ir_atom_payload(cestore(m)->program, atom), ir_atom_kind(cestore(m)->program, atom), want)) fit = false;
                            }
                        }
                        if (!fit) continue;
                        Bool current = cestore(m)->unit_kind == static_cast<U8>(UnitKind::Sprite) ? s == cestore(m)->sprite : false;
                        if (exact) {
                            ++match_n;
                            only = s;
                            if (!current) {
                                ++other_n;
                                other = s;
                            }
                        } else {
                            ++fit_n;
                            fit_only = s;
                            if (!current) {
                                ++fit_other_n;
                                fit_other = s;
                            }
                        }
                    }
                    if (match_n == 0) {
                        match_n = fit_n;
                        other_n = fit_other_n;
                        only = fit_only;
                        other = fit_other;
                    }
                    if (match_n == 1) sprite = only;
                    else if (other_n == 1) sprite = other;
                    if (!ir_sprite_none(sprite)) {
                        if (frame_grow(ext, ext->frame_count + 1u) != Status::Ok) {
                            cestore(m)->status = Status::Full;
                            return;
                        }
                        target = ext->frame_count++;
                        ext->frames[target].sprite = sprite;
                        ext->frames[target].pc = ir_sprite_entry(cestore(m)->program, sprite);
                        ext->frames[target].env_root = env_root_none();
                        ext->frames[target].started = 0;
                    }
                }
            }
        }
        if (ir_sprite_none(sprite)) {
            cestore(m)->status = Status::Type;
            return;
        }
        if (argc != ir_sprite_param_count(cestore(m)->program, sprite)) {
            cestore(m)->status = Status::BadArg;
            return;
        }
        cestore(m)->env_root = env_root_none();
        cestore(m)->env_count = 0;
        if (argc == 0 || !enter_frame_instance(m, args[0])) {
            cestore(m)->status = Status::Type;
            return;
        }
        U32 a = 0;
        for (IrParamId param = ir_sprite_param_first(cestore(m)->program, sprite); a < argc; param = ir_next_param(cestore(m)->program, param), ++a) {
            SymId pname = ir_param_name(cestore(m)->program, param);
            U8 want = ir_param_type(cestore(m)->program, param);
            if (type_is_num(want) && args[a].kind != type_kind(want)) {
                Value fitted{};
                if (!num_convert(args[a], want, &fitted)) {
                    cestore(m)->status = Status::Type;
                    return;
                }
                args[a] = fitted;
            }
            if (bind_value(m, pname, args[a]) != Status::Ok) {
                cestore(m)->status = Status::Full;
                return;
            }
        }
        cestore(m)->unit_kind = static_cast<U8>(UnitKind::Sprite);
        cestore(m)->sprite = sprite;
        cestore(m)->routine = IrRoutineId{};
        if (bind_sprite_slots(m) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        ext->frames[target].env_root = cestore(m)->env_root;
        ext->frames[target].pc = ir_sprite_entry(cestore(m)->program, sprite);
        ext->frames[target].started = 1;
        cestore(m)->frame = target;
        cestore(m)->unit_kind = static_cast<U8>(UnitKind::Sprite);
        cestore(m)->sprite = sprite;
        cestore(m)->pc = ir_sprite_entry(cestore(m)->program, sprite);
        ext->pred_label = IrStmtId{};
        ext->cur_label = IrStmtId{};
        ext->jumped = 0;
    }
}

static Void kernel_alloc(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        Value frame{};
        if (alloc_frame_instance(m, ir_stmt_c_class(cestore(m)->program, pc), &frame) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        if (bind_value(m, ir_stmt_dst(cestore(m)->program, pc), frame) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        cestore(m)->pc = pc;
        advance(m);
    }
}

static Void kernel_label(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        MachineExt* ext = ext_of(m);
        if (!ext->jumped) ext->pred_label = ext->cur_label;
        ext->jumped = 0;
        ext->cur_label = pc;
        cestore(m)->pc = pc;
        advance(m);
    }
}

static Void kernel_jmp(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        MachineExt* ext = ext_of(m);
        ext->pred_label = ext->cur_label;
        ext->jumped = 1;
        cestore(m)->pc = ir_stmt_b_stmt(cestore(m)->program, pc);
        if (ir_stmt_none(cestore(m)->pc) || !ir_stmt_live(cestore(m)->program, cestore(m)->pc)) cestore(m)->status = Status::Runtime;
    }
}

static Void kernel_br(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        Value v{};
        if (eval_atom(m, ir_stmt_a_atom(cestore(m)->program, pc), &v) != Status::Ok) return;
        MachineExt* ext = ext_of(m);
        ext->pred_label = ext->cur_label;
        ext->jumped = 1;
        cestore(m)->pc = v.data != 0 ? ir_stmt_b_stmt(cestore(m)->program, pc) : ir_stmt_c_stmt(cestore(m)->program, pc);
        if (ir_stmt_none(cestore(m)->pc) || !ir_stmt_live(cestore(m)->program, cestore(m)->pc)) cestore(m)->status = Status::Runtime;
    }
}

static Void kernel_phi(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        MachineExt* ext = ext_of(m);
        IrAtomId chosen{};
        for (IrArgId arg = ir_stmt_arg_first(cestore(m)->program, pc); !ir_arg_none(arg); arg = ir_stmt_arg_next(cestore(m)->program, pc, arg)) {
            if (ir_arg_pred(cestore(m)->program, arg) == ext->pred_label) {
                chosen = ir_arg_atom(cestore(m)->program, arg);
                break;
            }
        }
        if (ir_atom_none(chosen)) {
            cestore(m)->status = Status::Runtime;
            return;
        }
        Value v{};
        if (eval_atom(m, chosen, &v) != Status::Ok) return;
        if (bind_value(m, ir_stmt_dst(cestore(m)->program, pc), v) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        cestore(m)->pc = pc;
        advance(m);
    }
}

static Bool addr_value(Value v) noexcept { return v.kind == static_cast<U8>(ValKind::Addr) || v.kind == static_cast<U8>(ValKind::Frame); }

static Bool buf_atom_id(Cesk* m, IrAtomId atom, IrBufId* id) noexcept {
    if (!ir_atom_live(cestore(m)->program, atom) || ir_atom_op(cestore(m)->program, atom) != static_cast<U8>(AtomOp::Buf)) return false;
    IrBufId buf = ir_atom_buf(cestore(m)->program, atom);
    if (!ir_buf_live(cestore(m)->program, buf)) return false;
    *id = buf;
    return true;
}

static Status buf_read_desc(Cesk* m, IrBufId buf, I64* base, I64* len) noexcept {
    if (!ir_buf_live(cestore(m)->program, buf) || ir_buf_none(buf)) return Status::Runtime;
    U32 desc = buf_desc_at(m, buf);
    if (desc == id_none()) return Status::Runtime;
    Value b{};
    Value n{};
    if (store_read(m, desc, &b) != Status::Ok) return Status::Runtime;
    if (store_read(m, desc + 1u, &n) != Status::Ok) return Status::Runtime;
    *base = b.data;
    *len = n.data;
    return Status::Ok;
}

static Status buf_write_desc(Cesk* m, IrBufId buf, I64 base, I64 len) noexcept {
    if (!ir_buf_live(cestore(m)->program, buf)) return Status::Runtime;
    U32 desc = buf_desc_at(m, buf);
    if (desc == id_none()) return Status::Runtime;
    Value b{base, static_cast<U8>(ValKind::BufDesc)};
    Value n{len, static_cast<U8>(ValKind::Int)};
    if (store_write(m, desc, b) != Status::Ok) return Status::Runtime;
    if (store_write(m, desc + 1u, n) != Status::Ok) return Status::Runtime;
    return Status::Ok;
}

static Status buf_read_born(Cesk* m, IrBufId buf, I64* born) noexcept {
    if (!ir_buf_live(cestore(m)->program, buf)) return Status::Runtime;
    U32 desc = buf_desc_at(m, buf);
    if (desc == id_none()) return Status::Runtime;
    Value v{};
    if (store_read(m, desc + 2u, &v) != Status::Ok) return Status::Runtime;
    *born = v.data;
    return Status::Ok;
}

static Status buf_write_born(Cesk* m, IrBufId buf, I64 born) noexcept {
    if (!ir_buf_live(cestore(m)->program, buf)) return Status::Runtime;
    U32 desc = buf_desc_at(m, buf);
    if (desc == id_none()) return Status::Runtime;
    Value v{born, static_cast<U8>(ValKind::Int)};
    if (store_write(m, desc + 2u, v) != Status::Ok) return Status::Runtime;
    return Status::Ok;
}

static Status buf_alloc_cells(Cesk* m, U32 n, U32* base) noexcept {
    U32 start = cestore(m)->store_count;
    for (U32 i = 0; i < n; ++i) {
        Value zero{0, static_cast<U8>(ValKind::Int)};
        U32 addr = 0;
        if (store_alloc(m, zero, &addr) != Status::Ok || addr != start + i) return Status::Full;
    }
    *base = start;
    return Status::Ok;
}

static Status buf_lazy_init(Cesk* m, IrBufId buf) noexcept {
    if (!ir_buf_live(cestore(m)->program, buf) || ir_buf_kind(cestore(m)->program, buf) != static_cast<U8>(BufKind::Lazy)) return Status::Runtime;
    I64 born = 0;
    I64 base = -1;
    I64 len = 0;
    if (buf_read_born(m, buf, &born) != Status::Ok || buf_read_desc(m, buf, &base, &len) != Status::Ok) return Status::Runtime;
    if (base >= 0) return Status::Ok;
    if (born != 0) return Status::Runtime;
    U32 neu = 0;
    U32 size = ir_buf_size(cestore(m)->program, buf);
    if (buf_alloc_cells(m, size, &neu) != Status::Ok) return Status::Full;
    if (buf_write_desc(m, buf, static_cast<I64>(neu), static_cast<I64>(size)) != Status::Ok) return Status::Runtime;
    if (buf_write_born(m, buf, 1) != Status::Ok) return Status::Runtime;
    return Status::Ok;
}

static Status buf_touch(Cesk* m, IrBufId buf) noexcept {
    I64 base = -1;
    I64 len = 0;
    if (buf_read_desc(m, buf, &base, &len) != Status::Ok) return Status::Runtime;
    if (base >= 0) return Status::Ok;
    return buf_lazy_init(m, buf);
}

static Status init_buffers(Cesk* m) noexcept {
    MachineExt* ext = ext_of(m);
    ext->buf_desc_n = ir_buf_count(cestore(m)->program);
    ext->buf_desc = static_cast<U32*>(arena_alloc(cestore(m)->arena, sizeof(U32) * (ext->buf_desc_n + 1u), 4));
    if (ext->buf_desc == nullptr) return Status::Full;
    for (IrBufId buf = ir_buf_first(cestore(m)->program); !ir_buf_none(buf); buf = ir_next_buf(cestore(m)->program, buf)) {
        U32 desc = cestore(m)->store_count;
        Value base{-1, static_cast<U8>(ValKind::BufDesc)};
        Value len{0, static_cast<U8>(ValKind::Int)};
        Value born{0, static_cast<U8>(ValKind::Int)};
        U32 addr = 0;
        if (store_alloc(m, base, &addr) != Status::Ok || addr != desc) return Status::Full;
        if (store_alloc(m, len, &addr) != Status::Ok || addr != desc + 1u) return Status::Full;
        if (store_alloc(m, born, &addr) != Status::Ok || addr != desc + 2u) return Status::Full;
        set_buf_desc(m, buf, desc);
        if (ir_buf_kind(cestore(m)->program, buf) != static_cast<U8>(BufKind::Fixed)) continue;
        U32 neu = 0;
        U32 size = ir_buf_size(cestore(m)->program, buf);
        if (buf_alloc_cells(m, size, &neu) != Status::Ok) return Status::Full;
        if (buf_write_desc(m, buf, static_cast<I64>(neu), static_cast<I64>(size)) != Status::Ok) return Status::Runtime;
        if (buf_write_born(m, buf, 1) != Status::Ok) return Status::Runtime;
    }
    return Status::Ok;
}

static Bool buf_index(Cesk* m, IrBufId buf, Value off, U32* at) noexcept {
    I64 base = -1;
    I64 len = 0;
    if (buf_touch(m, buf) != Status::Ok) return false;
    if (buf_read_desc(m, buf, &base, &len) != Status::Ok) return false;
    if (base < 0 || off.data < 0 || off.data >= len) return false;
    if (static_cast<U64>(base) + static_cast<U64>(off.data) > 0xffffffffull) return false;
    *at = static_cast<U32>(base) + static_cast<U32>(off.data);
    return true;
}

static Void kernel_load(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        Value off{};
        if (eval_atom(m, ir_stmt_b_atom(cestore(m)->program, pc), &off) != Status::Ok) return;
        U32 at = 0;
        IrBufId buf{};
        if (buf_atom_id(m, ir_stmt_a_atom(cestore(m)->program, pc), &buf)) {
            if (!buf_index(m, buf, off, &at)) {
                cestore(m)->status = Status::Runtime;
                return;
            }
        } else {
            Value addr{};
            if (eval_atom(m, ir_stmt_a_atom(cestore(m)->program, pc), &addr) != Status::Ok) return;
            if (!addr_value(addr) || addr.data < 0 || off.data < 0) {
                cestore(m)->status = Status::Type;
                return;
            }
            if (static_cast<U64>(addr.data) + static_cast<U64>(off.data) > 0xffffffffull) {
                cestore(m)->status = Status::Runtime;
                return;
            }
            at = static_cast<U32>(addr.data) + static_cast<U32>(off.data);
        }
        Value v{};
        if (store_read(m, at, &v) != Status::Ok) {
            cestore(m)->status = Status::Runtime;
            return;
        }
        Value typed{};
        if (!num_cast(v, ir_stmt_type(cestore(m)->program, pc), &typed)) {
            cestore(m)->status = Status::Type;
            return;
        }
        if (bind_value(m, ir_stmt_dst(cestore(m)->program, pc), typed) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        cestore(m)->pc = pc;
        advance(m);
    }
}

static Void kernel_addr_store(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        Value off{};
        Value v{};
        if (eval_atom(m, ir_stmt_b_atom(cestore(m)->program, pc), &off) != Status::Ok) return;
        if (eval_atom(m, ir_stmt_c_atom(cestore(m)->program, pc), &v) != Status::Ok) return;
        U32 at = 0;
        IrBufId buf{};
        if (buf_atom_id(m, ir_stmt_a_atom(cestore(m)->program, pc), &buf)) {
            if (!buf_index(m, buf, off, &at)) {
                cestore(m)->status = Status::Runtime;
                return;
            }
        } else {
            Value addr{};
            if (eval_atom(m, ir_stmt_a_atom(cestore(m)->program, pc), &addr) != Status::Ok) return;
            if (!addr_value(addr) || addr.data < 0 || off.data < 0) {
                cestore(m)->status = Status::Type;
                return;
            }
            if (static_cast<U64>(addr.data) + static_cast<U64>(off.data) > 0xffffffffull) {
                cestore(m)->status = Status::Runtime;
                return;
            }
            at = static_cast<U32>(addr.data) + static_cast<U32>(off.data);
        }
        if (store_write(m, at, v) != Status::Ok) {
            cestore(m)->status = Status::Runtime;
            return;
        }
        cestore(m)->pc = pc;
        advance(m);
    }
}

static Void kernel_buf_alloc(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        Value size{};
        if (eval_atom(m, ir_stmt_a_atom(cestore(m)->program, pc), &size) != Status::Ok) return;
        IrBufId buf = ir_stmt_c_buf(cestore(m)->program, pc);
        I64 base = -1;
        I64 len = 0;
        if (size.data < 0 || buf_read_desc(m, buf, &base, &len) != Status::Ok || base >= 0) {
            cestore(m)->status = Status::Runtime;
            return;
        }
        U32 neu = 0;
        if (buf_alloc_cells(m, static_cast<U32>(size.data), &neu) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        if (buf_write_desc(m, buf, static_cast<I64>(neu), size.data) != Status::Ok || buf_write_born(m, buf, 1) != Status::Ok) {
            cestore(m)->status = Status::Runtime;
            return;
        }
        cestore(m)->pc = pc;
        advance(m);
    }
}

static Void kernel_buf_realloc(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        Value size{};
        if (eval_atom(m, ir_stmt_a_atom(cestore(m)->program, pc), &size) != Status::Ok) return;
        IrBufId buf = ir_stmt_c_buf(cestore(m)->program, pc);
        I64 base = -1;
        I64 len = 0;
        if (buf_touch(m, buf) != Status::Ok || size.data < 0 || buf_read_desc(m, buf, &base, &len) != Status::Ok || base < 0) {
            cestore(m)->status = Status::Runtime;
            return;
        }
        U32 neu = 0;
        U32 want = static_cast<U32>(size.data);
        if (buf_alloc_cells(m, want, &neu) != Status::Ok) {
            cestore(m)->status = Status::Full;
            return;
        }
        U32 keep = static_cast<U32>(len) < want ? static_cast<U32>(len) : want;
        for (U32 c = 0; c < keep; ++c) {
            Value cell{};
            if (store_read(m, static_cast<U32>(base) + c, &cell) != Status::Ok || store_write(m, neu + c, cell) != Status::Ok) {
                cestore(m)->status = Status::Runtime;
                return;
            }
        }
        if (buf_write_desc(m, buf, static_cast<I64>(neu), size.data) != Status::Ok) {
            cestore(m)->status = Status::Runtime;
            return;
        }
        cestore(m)->pc = pc;
        advance(m);
    }
}

static Void kernel_buf_free(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        IrBufId buf = ir_stmt_c_buf(cestore(m)->program, pc);
        I64 base = -1;
        I64 len = 0;
        if (buf_touch(m, buf) != Status::Ok || buf_read_desc(m, buf, &base, &len) != Status::Ok || base < 0) {
            cestore(m)->status = Status::Runtime;
            return;
        }
        if (buf_write_desc(m, buf, -1, 0) != Status::Ok) {
            cestore(m)->status = Status::Runtime;
            return;
        }
        cestore(m)->pc = pc;
        advance(m);
    }
}

static Void kernel_halt(Cesk* m, const IrStmtId* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        IrStmtId pc = jobs[i];
        Value v{};
        if (eval_atom(m, ir_stmt_a_atom(cestore(m)->program, pc), &v) != Status::Ok) return;
        cestore(m)->result = v;
        cestore(m)->halted = true;
    }
}

static Void classify(Cesk* m, JobLists* jobs) noexcept {
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) jobs->count[k] = 0;
    if (cestore(m)->halted || cestore(m)->status != Status::Ok) return;
    if (!ir_stmt_live(cestore(m)->program, cestore(m)->pc)) {
        cestore(m)->status = Status::Runtime;
        return;
    }
    U8 op = ir_stmt_op(cestore(m)->program, cestore(m)->pc);
    if (op >= static_cast<U8>(StmtOp::Count)) {
        cestore(m)->status = Status::Runtime;
        return;
    }
    jobs->ids[op][jobs->count[op]++] = cestore(m)->pc;
}

static Status cesk_init(Cesk* m, MachineExt* ext, const Program* program, Arena* arena, const Value* args, U32 argc, const Bind* binds, U32 bind_count) noexcept {
    mem_set(ext, 0, sizeof(MachineExt));
    m = &ext->cesk;
    cestore(m)->program = program;
    cestore(m)->arena = arena;
    cestore(m)->status = Status::Ok;
    cestore(m)->slot_count = ir_slot_count(program);
    if (env_init(&ext->env, arena) != Status::Ok) return Status::Full;
    if (piece_init(&ext->store, arena) != Status::Ok) return Status::Full;
    cestore(m)->env_root = env_root_none();
    cestore(m)->store_root = PieceRoot{};
    IrSpriteId sprite_id = ir_main_sprite(program);
    if (!ir_sprite_live(program, sprite_id)) return Status::BadArg;
    Value main_frame{};
    if (alloc_frame_instance(m, ir_sprite_class(program, sprite_id), &main_frame) != Status::Ok) return Status::Full;
    ext->frame_base = static_cast<U32>(main_frame.data);
    ext->frame_class = ir_sprite_class(program, sprite_id);
    for (U32 i = 0; i < bind_count; ++i) {
        if (!ir_slot_live(program, binds[i].slot)) return Status::BadArg;
        if (ir_slot_class(program, binds[i].slot) != ir_sprite_class(program, sprite_id)) return Status::BadArg;
        Value bound{binds[i].value, binds[i].kind};
        if (store_write(m, ext->frame_base + ir_slot_offset(program, binds[i].slot), bound) != Status::Ok) return Status::Runtime;
    }
    if (ir_sprite_param_count(program, sprite_id) == 0 || argc != program_sprite_value_argc(program, sprite_id)) return Status::BadArg;
    cestore(m)->unit_kind = static_cast<U8>(UnitKind::Sprite);
    cestore(m)->sprite = sprite_id;
    cestore(m)->routine = IrRoutineId{};
    cestore(m)->pc = ir_sprite_entry(program, sprite_id);
    ext->pred_label = IrStmtId{};
    ext->cur_label = IrStmtId{};
    ext->jumped = 0;
    cestore(m)->frame = 0;
    if (frame_grow(ext, 1) != Status::Ok) return Status::Full;
    ext->frames[0].sprite = sprite_id;
    ext->frames[0].pc = cestore(m)->pc;
    ext->frames[0].env_root = env_root_none();
    ext->frames[0].started = 1;
    ext->frame_count = 1;
    SymId frame_param = ir_param_name(program, ir_sprite_param_begin(program, sprite_id));
    if (bind_value(m, frame_param, main_frame) != Status::Ok) return Status::Full;
    U32 value_i = 0;
    for (IrParamId at = ir_sprite_param_next(program, sprite_id, ir_sprite_param_first(program, sprite_id)); !ir_param_none(at); at = ir_sprite_param_next(program, sprite_id, at)) {
        SymId pname = ir_param_name(program, at);
        if (ir_param_type(program, at) == static_cast<U8>(Type::Frame)) {
            Value extra{};
            if (!ir_class_live(program, ir_param_class(program, at))) return Status::BadArg;
            if (alloc_frame_instance(m, ir_param_class(program, at), &extra) != Status::Ok) return Status::Full;
            if (bind_value(m, pname, extra) != Status::Ok) return Status::Full;
            continue;
        }
        if (value_i >= argc || args == nullptr) return Status::BadArg;
        if (bind_value(m, pname, args[value_i]) != Status::Ok) return Status::Full;
        ++value_i;
    }
    if (bind_sprite_slots(m) != Status::Ok) return Status::Full;
    if (init_buffers(m) != Status::Ok) return Status::Full;
    return Status::Ok;
}

struct CeskRun {
    Cesk* machine;
    JobLists* jobs;
    Kernel kernels[static_cast<U32>(StmtOp::Count)];
};

static Status cesk_step(Void* raw, Bool* done) noexcept {
    CeskRun* run = static_cast<CeskRun*>(raw);
    Cesk* m = run->machine;
    if (cestore(m)->halted || cestore(m)->status != Status::Ok) {
        *done = true;
        return cestore(m)->status;
    }
    MachineExt* ext = ext_of(m);
    if (ext->trace != nullptr && ext->trace_n < ext->trace_cap) ext->trace[ext->trace_n++] = cestore(m)->pc;
    classify(m, run->jobs);
    if (cestore(m)->status != Status::Ok) return cestore(m)->status;
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
        if (run->jobs->count[k] == 0) continue;
        run->kernels[k](m, run->jobs->ids[k], run->jobs->count[k]);
    }
    *done = cestore(m)->halted || cestore(m)->status != Status::Ok;
    return cestore(m)->status;
}

static Status cesk_loop(Cesk* m, JobLists* jobs, Value* result) noexcept {
    CeskRun run{};
    run.machine = m;
    run.jobs = jobs;
    Kernel kernels[static_cast<U32>(StmtOp::Count)] = {
        kernel_let,
        kernel_add,
        kernel_sub,
        kernel_mul,
        kernel_eq,
        kernel_lt,
        kernel_store,
        kernel_if,
        kernel_call,
        kernel_tail,
        kernel_return,
        kernel_halt,
        kernel_frame,
        kernel_tail_frame,
        kernel_alloc,
        kernel_label,
        kernel_jmp,
        kernel_br,
        kernel_phi,
        kernel_load,
        kernel_addr_store,
        kernel_div,
        kernel_mod,
        kernel_ne,
        kernel_gt,
        kernel_le,
        kernel_ge,
        kernel_shl,
        kernel_shr,
        kernel_bit_and,
        kernel_bit_xor,
        kernel_bit_or,
        kernel_log_and,
        kernel_log_or,
        kernel_neg,
        kernel_not,
        kernel_bit_not,
        kernel_pos,
        kernel_select,
        kernel_cast,
        kernel_sizeof,
        kernel_comma,
        kernel_buf_alloc,
        kernel_buf_free,
        kernel_buf_realloc,
    };
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) run.kernels[k] = kernels[k];
    Status driven = step_drive(&run, cesk_step, &cestore(m)->steps, max_steps());
    if (driven != Status::Ok) return driven;
    if (cestore(m)->status != Status::Ok) return cestore(m)->status;
    *result = cestore(m)->result;
    return Status::Ok;
}

static Status cesk_run_slots_tables(ArcState* st, const Program* program, const Value* args, U32 argc, const Bind* binds, U32 bind_count, Value* result) noexcept {
    if (st == nullptr || program == nullptr || result == nullptr) return Status::BadArg;
    Arena* arena = arc_arena(st);
    if (arena == nullptr) return Status::BadArg;
    MachineExt* ext = static_cast<MachineExt*>(arena_alloc(arena, sizeof(MachineExt), alignof(MachineExt)));
    if (ext == nullptr) return Status::Full;
    Status init = cesk_init(&ext->cesk, ext, program, arena, args, argc, binds, bind_count);
    if (init != Status::Ok) return init;
    JobLists jobs{};
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
        jobs.ids[k] = static_cast<IrStmtId*>(arena_alloc(arena, sizeof(IrStmtId), alignof(IrStmtId)));
        if (jobs.ids[k] == nullptr) return Status::Full;
    }
    return cesk_loop(&ext->cesk, &jobs, result);
}

static Status cesk_run_trace_tables(ArcState* st, const Program* program, const Value* args, U32 argc, Value* result, IrStmtId* trace, U32 cap, U32* n) noexcept {
    if (st == nullptr || program == nullptr || result == nullptr || n == nullptr) return Status::BadArg;
    Arena* arena = arc_arena(st);
    if (arena == nullptr) return Status::BadArg;
    MachineExt* ext = static_cast<MachineExt*>(arena_alloc(arena, sizeof(MachineExt), alignof(MachineExt)));
    if (ext == nullptr) return Status::Full;
    Status init = cesk_init(&ext->cesk, ext, program, arena, args, argc, nullptr, 0);
    if (init != Status::Ok) return init;
    ext->trace = trace;
    ext->trace_cap = cap;
    ext->trace_n = 0;
    JobLists jobs{};
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
        jobs.ids[k] = static_cast<IrStmtId*>(arena_alloc(arena, sizeof(IrStmtId), alignof(IrStmtId)));
        if (jobs.ids[k] == nullptr) return Status::Full;
    }
    init = cesk_loop(&ext->cesk, &jobs, result);
    *n = ext->trace_n;
    return init;
}

static Status cesk_run_kont_peak_tables(ArcState* st, const Program* program, const Value* args, U32 argc, Value* result, U32* peak) noexcept {
    if (st == nullptr || program == nullptr || result == nullptr || peak == nullptr) return Status::BadArg;
    Arena* arena = arc_arena(st);
    if (arena == nullptr) return Status::BadArg;
    MachineExt* ext = static_cast<MachineExt*>(arena_alloc(arena, sizeof(MachineExt), alignof(MachineExt)));
    if (ext == nullptr) return Status::Full;
    Status init = cesk_init(&ext->cesk, ext, program, arena, args, argc, nullptr, 0);
    if (init != Status::Ok) return init;
    JobLists jobs{};
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
        jobs.ids[k] = static_cast<IrStmtId*>(arena_alloc(arena, sizeof(IrStmtId), alignof(IrStmtId)));
        if (jobs.ids[k] == nullptr) return Status::Full;
    }
    init = cesk_loop(&ext->cesk, &jobs, result);
    *peak = ext->kont_peak;
    return init;
}

Status cesk_run(ArcState* st, const Program* program, const Value* args, U32 argc, Value* result) noexcept {
    if (st == nullptr) return Status::BadArg;
    return cesk_run_slots_tables(st, program, args, argc, nullptr, 0, result);
}

Status cesk_run_slots(ArcState* st, const Program* program, const Value* args, U32 argc, const Bind* binds, U32 bind_count, Value* result) noexcept {
    if (st == nullptr) return Status::BadArg;
    return cesk_run_slots_tables(st, program, args, argc, binds, bind_count, result);
}

Status cesk_run_trace(ArcState* st, const Program* program, const Value* args, U32 argc, Value* result, IrStmtId* trace, U32 cap, U32* n) noexcept {
    if (st == nullptr) return Status::BadArg;
    return cesk_run_trace_tables(st, program, args, argc, result, trace, cap, n);
}

Status cesk_run_kont_peak(ArcState* st, const Program* program, const Value* args, U32 argc, Value* result, U32* peak) noexcept {
    if (st == nullptr) return Status::BadArg;
    return cesk_run_kont_peak_tables(st, program, args, argc, result, peak);
}

} // namespace pe
