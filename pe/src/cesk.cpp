#include "pe/api.hpp"
#include "pe/env.hpp"
#include "pe/cesk.hpp"
#include "pe/sym.hpp"
#include "pe/num.hpp"
#include "pe/piece.hpp"
#include "pe/step.hpp"
#include "ir_store.hpp"

namespace pe {

using Kernel = Void (*)(Cesk* machine, const U32* jobs, U32 count) noexcept;

struct JobLists {
    U32* ids[static_cast<U32>(StmtOp::Count)];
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
    if (need <= m->env_cap) return Status::Ok;
    U32 cap = m->env_cap == 0 ? 8u : m->env_cap;
    while (cap < need) cap *= 2u;
    if (grow_sym(m->arena, &m->env_name, m->env_count, cap) != Status::Ok) return Status::Full;
    if (grow_u32(m->arena, &m->env_addr, m->env_count, cap) != Status::Ok) return Status::Full;
    m->env_cap = cap;
    return Status::Ok;
}

static Status grow_store(Cesk* m, U32 need) noexcept {
    if (need <= m->store_cap) return Status::Ok;
    U32 cap = m->store_cap == 0 ? 16u : m->store_cap;
    while (cap < need) cap *= 2u;
    I64* data = static_cast<I64*>(arena_alloc(m->arena, sizeof(I64) * cap, 8));
    U8* kind = static_cast<U8*>(arena_alloc(m->arena, cap, 1));
    if (data == nullptr || kind == nullptr) return Status::Full;
    for (U32 i = 0; i < m->store_count; ++i) {
        data[i] = m->store_data[i];
        kind[i] = m->store_kind[i];
    }
    m->store_data = data;
    m->store_kind = kind;
    m->store_cap = cap;
    return Status::Ok;
}

struct SpriteFrame {
    U32 sprite;
    U32 pc;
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
    U32 frame_class;
    U32 pred_label;
    U32 cur_label;
    U8 jumped;
    U32* kont_pred;
    U32* kont_label;
    Value* scratch;
    U32 scratch_cap;
    U32* trace;
    U32 trace_cap;
    U32 trace_n;
    U32* frame_base_tab;
    U32 frame_base_n;
    U32 frame_base_cap;
    Cell* compact_cells;
    U32 compact_cell_cap;
    U32* compact_map;
    U32 compact_map_cap;
    U32* env_keys;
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
    if (need <= m->kont_cap) return Status::Ok;
    U32 cap = m->kont_cap == 0 ? 8u : m->kont_cap;
    while (cap < need) cap *= 2u;
    Kont* next = static_cast<Kont*>(arena_alloc(m->arena, sizeof(Kont) * cap, alignof(Kont)));
    if (next == nullptr) return Status::Full;
    for (U32 i = 0; i < m->kont_count; ++i) next[i] = m->kont[i];
    m->kont = next;
    m->kont_cap = cap;
    MachineExt* ext = ext_of(m);
    U32* pred = static_cast<U32*>(arena_alloc(m->arena, sizeof(U32) * cap, 4));
    U32* label = static_cast<U32*>(arena_alloc(m->arena, sizeof(U32) * cap, 4));
    if (pred == nullptr || label == nullptr) return Status::Full;
    for (U32 i = 0; i < m->kont_count; ++i) {
        pred[i] = ext->kont_pred[i];
        label[i] = ext->kont_label[i];
    }
    ext->kont_pred = pred;
    ext->kont_label = label;
    return Status::Ok;
}

static StoreAddr env_lookup_key(const Cesk* m, EnvKey key) noexcept { return env_find(&ext_of(const_cast<Cesk*>(m))->env, m->env_root, key); }
static StoreAddr env_lookup(const Cesk* m, SymId name) noexcept { return env_lookup_key(m, env_key(name_key(name))); }

static Status env_bind_key(Cesk* m, EnvKey key, StoreAddr addr) noexcept {
    EnvRoot next = EnvRoot{0xffffffffu};
    Status st = env_insert(&ext_of(m)->env, m->env_root, key, addr, &next);
    if (st != Status::Ok) return st;
    m->env_root = next;
    m->env_count += 1;
    return Status::Ok;
}

static Status env_bind(Cesk* m, SymId name, StoreAddr addr) noexcept { return env_bind_key(m, env_key(name_key(name)), addr); }

static Status store_alloc(Cesk* m, Value v, U32* addr) noexcept {
    Cell cell{v.data, v.kind};
    U32 next = id_none();
    Status st = piece_push(&ext_of(m)->store, m->store_root, cell, &next, addr);
    if (st != Status::Ok) return st;
    m->store_root = next;
    m->store_count = piece_length(&ext_of(m)->store, m->store_root);
    return Status::Ok;
}

static Status store_read(Cesk* m, U32 addr, Value* out) noexcept {
    Cell cell{};
    Status st = piece_get(&ext_of(m)->store, m->store_root, addr, &cell);
    if (st != Status::Ok) return st;
    out->data = cell.data;
    out->kind = cell.kind;
    return Status::Ok;
}

static Status store_write(Cesk* m, U32 addr, Value v) noexcept {
    Cell cell{v.data, v.kind};
    U32 next = id_none();
    Status st = piece_set(&ext_of(m)->store, m->store_root, addr, cell, &next);
    if (st != Status::Ok) return st;
    m->store_root = next;
    return Status::Ok;
}

static Status bind_value(Cesk* m, SymId local, Value v) noexcept {
    U32 addr = 0;
    Status st = store_alloc(m, v, &addr);
    if (st != Status::Ok) return st;
    return env_bind(m, local, store_addr(addr));
}

static Status snap_push_env(Cesk* m, U32* begin, U32* count) noexcept {
    MachineExt* ext = ext_of(m);
    *begin = ext->snap_count;
    *count = m->env_count;
    U32 need = ext->snap_count + m->env_count;
    if (need > ext->snap_cap) {
        U32 cap = ext->snap_cap == 0 ? 16u : ext->snap_cap;
        while (cap < need) cap *= 2u;
        if (grow_sym(m->arena, &ext->snap_name, ext->snap_count, cap) != Status::Ok) return Status::Full;
        if (grow_u32(m->arena, &ext->snap_addr, ext->snap_count, cap) != Status::Ok) return Status::Full;
        ext->snap_cap = cap;
    }
    for (U32 i = 0; i < m->env_count; ++i) {
        ext->snap_name[ext->snap_count] = m->env_name[i];
        ext->snap_addr[ext->snap_count] = m->env_addr[i];
        ext->snap_count += 1;
    }
    return Status::Ok;
}

static Status grow_scratch(Cesk* m, U32 need) noexcept {
    MachineExt* ext = ext_of(m);
    if (need <= ext->scratch_cap) return Status::Ok;
    U32 cap = ext->scratch_cap == 0 ? 8u : ext->scratch_cap;
    while (cap < need) cap *= 2u;
    Value* next = static_cast<Value*>(arena_alloc(m->arena, sizeof(Value) * cap, alignof(Value)));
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
        U32* next = static_cast<U32*>(arena_alloc(m->arena, sizeof(U32) * cap, 4));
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
        Cell* next = static_cast<Cell*>(arena_alloc(m->arena, sizeof(Cell) * cap, alignof(Cell)));
        if (next == nullptr) return Status::Full;
        ext->compact_cells = next;
        ext->compact_cell_cap = cap;
    }
    if (maps > ext->compact_map_cap) {
        U32 cap = ext->compact_map_cap == 0 ? 16u : ext->compact_map_cap;
        while (cap < maps) cap *= 2u;
        U32* next = static_cast<U32*>(arena_alloc(m->arena, sizeof(U32) * cap, 4));
        if (next == nullptr) return Status::Full;
        ext->compact_map = next;
        ext->compact_map_cap = cap;
    }
    if (env > ext->env_live_cap) {
        U32 cap = ext->env_live_cap == 0 ? 8u : ext->env_live_cap;
        while (cap < env) cap *= 2u;
        U32* keys = static_cast<U32*>(arena_alloc(m->arena, sizeof(U32) * cap, 4));
        U32* addrs = static_cast<U32*>(arena_alloc(m->arena, sizeof(U32) * cap, 4));
        EnvRoot* stack = static_cast<EnvRoot*>(arena_alloc(m->arena, sizeof(EnvRoot) * cap, 4));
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
            if (at.idx >= ext->env.count) return Status::Runtime;
            if (sp >= ext->env_stack_cap) return Status::Full;
            ext->env_stack[sp++] = at;
            at = env_node(&ext->env, at).left;
        }
        at = ext->env_stack[--sp];
        if (n >= ext->env_live_cap) return Status::Full;
        EnvNode node = env_node(&ext->env, at);
        ext->env_keys[n] = node.key.bits;
        ext->env_addrs[n] = node.addr.idx;
        ++n;
        at = node.right;
    }
    *count = n;
    return Status::Ok;
}

static Status snapshot_env_root(Cesk* m, EnvRoot old_root, U32 old_count, U32** keys_out, U32** addrs_out, U32* count_out) noexcept {
    MachineExt* ext = ext_of(m);
    U32 collected = 0;
    if (collect_env_root(m, old_root, &collected) != Status::Ok) return Status::Full;
    U32* keys = static_cast<U32*>(arena_alloc(m->arena, sizeof(U32) * (collected + 1u), 4));
    U32* addrs = static_cast<U32*>(arena_alloc(m->arena, sizeof(U32) * (collected + 1u), 4));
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

static Status rebuild_env_from_snapshot(Cesk* m, const U32* keys, const U32* addrs, U32 count, EnvRoot* new_root) noexcept {
    MachineExt* ext = ext_of(m);
    EnvRoot root = EnvRoot{0xffffffffu};
    for (U32 i = 0; i < count; ++i) {
        EnvRoot next = EnvRoot{0xffffffffu};
        if (env_insert(&ext->env, root, env_key(keys[i]), store_addr(addrs[i]), &next) != Status::Ok) return Status::Full;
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

static Status compact_store(Cesk* m) noexcept {
    MachineExt* ext = ext_of(m);
    U32 env_n = (ext->env.count + 1u) * (m->kont_count + 1u) + 8u;
    if (grow_compact(m, m->store_count + env_n + 1u, m->store_count + 1u, env_n + 1u) != Status::Ok) return Status::Full;
    U32 collected = 0;
    if (collect_env_root(m, m->env_root, &collected) != Status::Ok) return Status::Full;
    for (U32 k = 0; k < m->kont_count; ++k) {
        if (collect_env_root(m, m->kont[k].env_begin, &collected) != Status::Ok) return Status::Full;
    }
    for (U32 i = 0; i < m->store_count; ++i) ext->compact_map[i] = id_none();
    U32* old_base = static_cast<U32*>(arena_alloc(m->arena, sizeof(U32) * (ext->frame_base_n + 1u), 4));
    U32* new_base = static_cast<U32*>(arena_alloc(m->arena, sizeof(U32) * (ext->frame_base_n + 1u), 4));
    if (old_base == nullptr || new_base == nullptr) return Status::Full;
    U32 next = 0;
    for (U32 f = 0; f < ext->frame_base_n; ++f) {
        U32 base = ext->frame_base_tab[f];
        old_base[f] = base;
        new_base[f] = base;
        if (base >= m->store_count) continue;
        Value header{};
        if (store_read(m, base, &header) != Status::Ok) continue;
        if (header.kind != static_cast<U8>(ValKind::Frame) || header.data < 0) continue;
        U32 cls = static_cast<U32>(header.data);
        U32 span = 1u;
        if (cls < ir_class_count(m->program)) span += ir_class_slot_count(m->program, IrStore::make_class(cls));
        U32 neu = next;
        for (U32 i = 0; i < span && base + i < m->store_count; ++i) {
            Cell cell{};
            if (piece_get(&ext->store, m->store_root, base + i, &cell) != Status::Ok) return Status::Runtime;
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
            U32 cls = static_cast<U32>(ext->compact_cells[base].data);
            if (cls < ir_class_count(m->program)) cls_span += ir_class_slot_count(m->program, IrStore::make_class(cls));
        }
        for (U32 i = 1; i < cls_span && base + i < next; ++i) {
            ext->compact_cells[base + i] = remap_frame_cell(old_base, new_base, ext->frame_base_n, ext->compact_cells[base + i]);
        }
    }
    U32* old_buf = static_cast<U32*>(arena_alloc(m->arena, sizeof(U32) * (ext->buf_desc_n + 1u), 4));
    U32* new_buf = static_cast<U32*>(arena_alloc(m->arena, sizeof(U32) * (ext->buf_desc_n + 1u), 4));
    U32* old_desc = static_cast<U32*>(arena_alloc(m->arena, sizeof(U32) * (ext->buf_desc_n + 1u), 4));
    if (old_buf == nullptr || new_buf == nullptr || old_desc == nullptr) return Status::Full;
    for (U32 b = 0; b < ext->buf_desc_n; ++b) {
        U32 desc = ext->buf_desc[b];
        old_desc[b] = desc;
        old_buf[b] = id_none();
        new_buf[b] = id_none();
        if (desc + 2u >= m->store_count) continue;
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
        ext->buf_desc[b] = neu_desc;
        if (base_cell.data < 0 || len_cell.data < 0) continue;
        U32 base = static_cast<U32>(base_cell.data);
        U32 len = static_cast<U32>(len_cell.data);
        old_buf[b] = base;
        U32 neu = next;
        for (U32 i = 0; i < len && base + i < m->store_count; ++i) {
            Cell cell{};
            if (piece_get(&ext->store, m->store_root, base + i, &cell) != Status::Ok) return Status::Runtime;
            ext->compact_cells[next] = remap_frame_cell(old_base, new_base, ext->frame_base_n, cell);
            ext->compact_map[base + i] = next;
            ++next;
        }
        new_buf[b] = neu;
        ext->compact_cells[neu_desc].data = static_cast<I64>(neu);
    }
    for (U32 i = 0; i < collected; ++i) {
        U32 addr = ext->env_addrs[i];
        if (addr >= m->store_count || ext->compact_map[addr] != id_none()) continue;
        Cell cell{};
        if (piece_get(&ext->store, m->store_root, addr, &cell) != Status::Ok) return Status::Runtime;
        ext->compact_cells[next] = remap_frame_cell(old_base, new_base, ext->frame_base_n, cell);
        ext->compact_map[addr] = next;
        ++next;
    }
    U32 old_count = m->store_count;
    U32 root = id_none();
    if (piece_rebuild(&ext->store, ext->compact_cells, next, &root) != Status::Ok) return Status::Full;
    m->store_root = root;
    m->store_count = next;
    U32* current_keys = nullptr;
    U32* current_addrs = nullptr;
    U32 current_n = 0;
    if (snapshot_env_root(m, m->env_root, old_count, &current_keys, &current_addrs, &current_n) != Status::Ok) return Status::Full;
    U32** kont_keys = static_cast<U32**>(arena_alloc(m->arena, sizeof(U32*) * (m->kont_count + 1u), alignof(U32*)));
    U32** kont_addrs = static_cast<U32**>(arena_alloc(m->arena, sizeof(U32*) * (m->kont_count + 1u), alignof(U32*)));
    U32* kont_ns = static_cast<U32*>(arena_alloc(m->arena, sizeof(U32) * (m->kont_count + 1u), 4));
    if (kont_keys == nullptr || kont_addrs == nullptr || kont_ns == nullptr) return Status::Full;
    for (U32 k = 0; k < m->kont_count; ++k) {
        if (snapshot_env_root(m, m->kont[k].env_begin, old_count, &kont_keys[k], &kont_addrs[k], &kont_ns[k]) != Status::Ok) return Status::Full;
    }
    ext->env.count = 0;
    if (rebuild_env_from_snapshot(m, current_keys, current_addrs, current_n, &m->env_root) != Status::Ok) return Status::Full;
    m->env_count = current_n;
    for (U32 k = 0; k < m->kont_count; ++k) {
        if (rebuild_env_from_snapshot(m, kont_keys[k], kont_addrs[k], kont_ns[k], &m->kont[k].env_begin) != Status::Ok) return Status::Full;
        m->kont[k].env_count = kont_ns[k];
    }
    return Status::Ok;
}

static Status compact_store_unused(Cesk* m) noexcept {
    MachineExt* ext = ext_of(m);
    if (m->store_count == 0) return Status::Ok;
    U32* map = static_cast<U32*>(arena_alloc(m->arena, sizeof(U32) * m->store_count, 4));
    if (map == nullptr) return Status::Full;
    for (U32 i = 0; i < m->store_count; ++i) map[i] = id_none();
    for (U32 i = 0; i < m->env_count; ++i) {
        if (m->env_addr[i] < m->store_count) map[m->env_addr[i]] = 0;
    }
    for (U32 k = 0; k < m->kont_count; ++k) {
        U32 begin = m->kont[k].env_begin.idx;
        U32 count = m->kont[k].env_count;
        for (U32 i = 0; i < count; ++i) {
            U32 addr = ext->snap_addr[begin + i];
            if (addr < m->store_count) map[addr] = 0;
        }
    }
    U32 next = 0;
    for (U32 i = 0; i < m->store_count; ++i) {
        if (map[i] == id_none()) continue;
        map[i] = next;
        m->store_data[next] = m->store_data[i];
        m->store_kind[next] = m->store_kind[i];
        ++next;
    }
    for (U32 i = 0; i < m->env_count; ++i) m->env_addr[i] = map[m->env_addr[i]];
    for (U32 i = 0; i < ext->snap_count; ++i) {
        if (ext->snap_addr[i] < m->store_count && map[ext->snap_addr[i]] != id_none()) ext->snap_addr[i] = map[ext->snap_addr[i]];
    }
    m->store_count = next;
    return Status::Ok;
}

static Status snap_restore(Cesk* m, U32 begin, U32 count) noexcept {
    MachineExt* ext = ext_of(m);
    m->env_count = 0;
    if (grow_env(m, count) != Status::Ok) return Status::Full;
    for (U32 i = 0; i < count; ++i) {
        m->env_name[i] = ext->snap_name[begin + i];
        m->env_addr[i] = ext->snap_addr[begin + i];
    }
    m->env_count = count;
    return Status::Ok;
}

static Void atom_eval_int(Cesk* m, U32 atom, AtomJobs* jobs) noexcept {
    jobs->value.data = ir_atom_payload(m->program, IrStore::make_atom(atom));
    jobs->value.kind = ir_atom_kind(m->program, IrStore::make_atom(atom));
}

static Void atom_eval_float(Cesk* m, U32 atom, AtomJobs* jobs) noexcept {
    jobs->value.data = ir_atom_payload(m->program, IrStore::make_atom(atom));
    jobs->value.kind = ir_atom_kind(m->program, IrStore::make_atom(atom));
}

static Void atom_eval_bool(Cesk* m, U32 atom, AtomJobs* jobs) noexcept {
    jobs->value.data = ir_atom_payload(m->program, IrStore::make_atom(atom));
    jobs->value.kind = static_cast<U8>(ValKind::Bool);
}

static Void atom_eval_local(Cesk* m, U32 atom, AtomJobs* jobs) noexcept {
    SymId name = ir_atom_name(m->program, IrStore::make_atom(atom));
    U32 addr = env_lookup(m, name).idx;
    if (addr == id_none() || addr >= m->store_count) {
        m->status = Status::Runtime;
        return;
    }
    if (store_read(m, addr, &jobs->value) != Status::Ok) m->status = Status::Runtime;
}

static U32 sprite_slot_key(U32 slot) noexcept { return 0x40000000u + slot; }

static Bool slot_private_here(Cesk* m, U32 slot) noexcept {
    if (slot >= m->slot_count) return false;
    if (m->unit_kind != static_cast<U8>(UnitKind::Sprite)) return false;
    return IrStore::sprite(ir_slot_sprite(m->program, IrStore::make_slot(slot))) == m->unit;
}

static U32 slot_field_addr(Cesk* m, U32 slot) noexcept { return ext_of(m)->frame_base + ir_slot_offset(m->program, IrStore::make_slot(slot)); }

static Bool slot_addr_on_frame(Cesk* m, U32 slot, SymId frame_name, U32* addr) noexcept {
    if (!slot_private_here(m, slot) || sym_none(frame_name)) return false;
    U32 cell = env_lookup(m, frame_name).idx;
    if (cell == id_none()) return false;
    Value frame{};
    if (store_read(m, cell, &frame) != Status::Ok) return false;
    if (frame.kind != static_cast<U8>(ValKind::Frame) || frame.data < 0) return false;
    U32 base = static_cast<U32>(frame.data);
    if (base >= m->store_count) return false;
    Value header{};
    if (store_read(m, base, &header) != Status::Ok) return false;
    if (header.kind != static_cast<U8>(ValKind::Frame) || header.data < 0) return false;
    if (static_cast<U32>(header.data) != IrStore::cls(ir_slot_class(m->program, IrStore::make_slot(slot)))) return false;
    *addr = base + ir_slot_offset(m->program, IrStore::make_slot(slot));
    return *addr < m->store_count;
}

static Status alloc_frame_instance(Cesk* m, U32 cls, Value* out) noexcept {
    if (cls >= ir_class_count(m->program)) return Status::BadArg;
    U32 base = m->store_count;
    Value header{static_cast<I64>(cls), static_cast<U8>(ValKind::Frame)};
    U32 addr = 0;
    if (store_alloc(m, header, &addr) != Status::Ok || addr != base) return Status::Full;
    U32 field = 0;
    for (U32 i = 0; i < m->slot_count; ++i) {
        if (IrStore::cls(ir_slot_class(m->program, IrStore::make_slot(i))) != cls) continue;
        Value init{0, static_cast<U8>(ValKind::Int)};
        init.data = ir_slot_init_data(m->program, IrStore::make_slot(i));
        init.kind = ir_slot_init_kind(m->program, IrStore::make_slot(i));
        if (store_alloc(m, init, &addr) != Status::Ok || addr != base + 1u + field) return Status::Full;
        ++field;
    }
    if (field != ir_class_slot_count(m->program, IrStore::make_class(cls))) return Status::Runtime;
    if (note_frame_base(m, base) != Status::Ok) return Status::Full;
    out->data = static_cast<I64>(base);
    out->kind = static_cast<U8>(ValKind::Frame);
    return Status::Ok;
}

static Bool enter_frame_instance(Cesk* m, Value frame) noexcept {
    if (frame.kind != static_cast<U8>(ValKind::Frame) || frame.data < 0) return false;
    U32 base = static_cast<U32>(frame.data);
    if (base >= m->store_count) return false;
    Value header{};
    if (store_read(m, base, &header) != Status::Ok) return false;
    if (header.kind != static_cast<U8>(ValKind::Frame) || header.data < 0) return false;
    U32 cls = static_cast<U32>(header.data);
    if (m->unit >= ir_sprite_count(m->program) || cls != IrStore::cls(ir_sprite_class(m->program, IrStore::make_sprite(m->unit)))) return false;
    if (base + 1u + ir_class_slot_count(m->program, IrStore::make_class(cls)) > m->store_count) return false;
    ext_of(m)->frame_base = base;
    ext_of(m)->frame_class = cls;
    return true;
}

static Status bind_sprite_slots(Cesk* m) noexcept {
    if (m->unit_kind != static_cast<U8>(UnitKind::Sprite)) return Status::Ok;
    for (U32 i = 0; i < m->slot_count; ++i) {
        if (IrStore::sprite(ir_slot_sprite(m->program, IrStore::make_slot(i))) != m->unit) continue;
        if (env_bind_key(m, env_key(sprite_slot_key(i)), store_addr(slot_field_addr(m, i))) != Status::Ok) return Status::Full;
    }
    return Status::Ok;
}

static Void atom_eval_slot(Cesk* m, U32 atom, AtomJobs* jobs) noexcept {
    U32 slot = static_cast<U32>(ir_atom_payload(m->program, IrStore::make_atom(atom)));
    U32 addr = id_none();
    if (!slot_addr_on_frame(m, slot, ir_atom_frame(m->program, IrStore::make_atom(atom)), &addr)) {
        m->status = Status::Runtime;
        return;
    }
    if (store_read(m, addr, &jobs->value) != Status::Ok) m->status = Status::Runtime;
}

static Status eval_atom(Cesk* m, U32 atom, Value* out) noexcept {
    if (atom >= ir_atom_count(m->program)) return Status::Runtime;
    AtomJobs jobs{};
    U32 op = ir_atom_op(m->program, IrStore::make_atom(atom));
    if (op >= static_cast<U32>(AtomOp::Count)) return Status::Runtime;
    jobs.count[op] = 1;
    if (jobs.count[static_cast<U32>(AtomOp::Int)]) atom_eval_int(m, atom, &jobs);
    if (jobs.count[static_cast<U32>(AtomOp::Bool)]) atom_eval_bool(m, atom, &jobs);
    if (jobs.count[static_cast<U32>(AtomOp::Local)]) atom_eval_local(m, atom, &jobs);
    if (jobs.count[static_cast<U32>(AtomOp::Slot)]) atom_eval_slot(m, atom, &jobs);
    if (jobs.count[static_cast<U32>(AtomOp::Float)]) atom_eval_float(m, atom, &jobs);
    if (m->status != Status::Ok) return m->status;
    *out = jobs.value;
    return Status::Ok;
}

static Void advance(Cesk* m) noexcept {
    U32 next = IrStore::stmt(ir_stmt_next(m->program, IrStore::make_stmt(m->pc)));
    if (next == id_none()) {
        m->status = Status::Runtime;
        return;
    }
    m->pc = next;
}

static Void kernel_let(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Value v{};
        if (eval_atom(m, IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))), &v) != Status::Ok) return;
        if (bind_value(m, ir_stmt_dst(m->program, IrStore::make_stmt(pc)), v) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        m->pc = pc;
        advance(m);
    }
}

static Void kernel_bin(Cesk* m, const U32* jobs, U32 count, U8 op) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Value a{};
        Value b{};
        if (eval_atom(m, IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))), &a) != Status::Ok) return;
        if (eval_atom(m, IrStore::atom(ir_stmt_b_atom(m->program, IrStore::make_stmt(pc))), &b) != Status::Ok) return;
        if (a.kind != b.kind) {
            m->status = Status::Type;
            return;
        }
        if (!num_bin_ok(a, b, op)) {
            m->status = Status::Runtime;
            return;
        }
        Value r = num_bin(a, b, op);
        if (bind_value(m, ir_stmt_dst(m->program, IrStore::make_stmt(pc)), r) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        m->pc = pc;
        advance(m);
    }
}

static Void kernel_add(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Add)); }
static Void kernel_sub(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Sub)); }
static Void kernel_mul(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Mul)); }
static Void kernel_eq(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Eq)); }
static Void kernel_lt(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Lt)); }
static Void kernel_div(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Div)); }
static Void kernel_mod(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Mod)); }
static Void kernel_ne(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Ne)); }
static Void kernel_gt(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Gt)); }
static Void kernel_le(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Le)); }
static Void kernel_ge(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Ge)); }
static Void kernel_shl(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Shl)); }
static Void kernel_shr(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::Shr)); }
static Void kernel_bit_and(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::BitAnd)); }
static Void kernel_bit_xor(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::BitXor)); }
static Void kernel_bit_or(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::BitOr)); }
static Void kernel_log_and(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::LogAnd)); }
static Void kernel_log_or(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_bin(m, jobs, count, static_cast<U8>(StmtOp::LogOr)); }

static Void kernel_unary(Cesk* m, const U32* jobs, U32 count, U8 op) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Value a{};
        if (eval_atom(m, IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))), &a) != Status::Ok) return;
        Value r = num_unary(a, op);
        if (bind_value(m, ir_stmt_dst(m->program, IrStore::make_stmt(pc)), r) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        m->pc = pc;
        advance(m);
    }
}

static Void kernel_neg(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_unary(m, jobs, count, static_cast<U8>(StmtOp::Neg)); }
static Void kernel_not(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_unary(m, jobs, count, static_cast<U8>(StmtOp::Not)); }
static Void kernel_bit_not(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_unary(m, jobs, count, static_cast<U8>(StmtOp::BitNot)); }
static Void kernel_pos(Cesk* m, const U32* jobs, U32 count) noexcept { kernel_unary(m, jobs, count, static_cast<U8>(StmtOp::Pos)); }

static Void kernel_cast(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Value a{};
        Value r{};
        if (eval_atom(m, IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))), &a) != Status::Ok) return;
        if (!num_convert(a, ir_stmt_type(m->program, IrStore::make_stmt(pc)), &r)) {
            m->status = Status::Type;
            return;
        }
        if (bind_value(m, ir_stmt_dst(m->program, IrStore::make_stmt(pc)), r) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        m->pc = pc;
        advance(m);
    }
}

static Void kernel_sizeof(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        U8 size = static_cast<U8>(ir_stmt_c_size(m->program, IrStore::make_stmt(pc)));
        if (IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))) != id_none()) {
            Value a{};
            if (eval_atom(m, IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))), &a) != Status::Ok) return;
            size = type_size(a.kind);
        }
        Value r{static_cast<I64>(size), static_cast<U8>(ValKind::Int)};
        if (bind_value(m, ir_stmt_dst(m->program, IrStore::make_stmt(pc)), r) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        m->pc = pc;
        advance(m);
    }
}

static Void kernel_comma(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Value a{};
        Value b{};
        if (eval_atom(m, IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))), &a) != Status::Ok) return;
        if (eval_atom(m, IrStore::atom(ir_stmt_b_atom(m->program, IrStore::make_stmt(pc))), &b) != Status::Ok) return;
        if (bind_value(m, ir_stmt_dst(m->program, IrStore::make_stmt(pc)), b) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        m->pc = pc;
        advance(m);
    }
}

static Void kernel_select(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Value cond{};
        Value yes{};
        Value no{};
        if (eval_atom(m, IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))), &cond) != Status::Ok) return;
        if (eval_atom(m, IrStore::atom(ir_stmt_b_atom(m->program, IrStore::make_stmt(pc))), &yes) != Status::Ok) return;
        if (eval_atom(m, IrStore::atom(ir_stmt_c_atom(m->program, IrStore::make_stmt(pc))), &no) != Status::Ok) return;
        Value r = cond.data != 0 ? yes : no;
        if (bind_value(m, ir_stmt_dst(m->program, IrStore::make_stmt(pc)), r) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        m->pc = pc;
        advance(m);
    }
}

static Void kernel_store(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Value v{};
        if (eval_atom(m, IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))), &v) != Status::Ok) return;
        U32 slot = IrStore::slot(ir_stmt_slot(m->program, IrStore::make_stmt(pc)));
        SymId frame_name = SymId{0xffffffffu};
        if (IrStore::atom(ir_stmt_b_atom(m->program, IrStore::make_stmt(pc))) < ir_atom_count(m->program) && ir_atom_op(m->program, IrStore::make_atom(IrStore::atom(ir_stmt_b_atom(m->program, IrStore::make_stmt(pc))))) == static_cast<U8>(AtomOp::Local)) {
            frame_name = ir_atom_name(m->program, IrStore::make_atom(IrStore::atom(ir_stmt_b_atom(m->program, IrStore::make_stmt(pc)))));
        }
        U32 addr = id_none();
        if (!slot_addr_on_frame(m, slot, frame_name, &addr)) {
            m->status = Status::Runtime;
            return;
        }
        if (store_write(m, addr, v) != Status::Ok) {
            m->status = Status::Runtime;
            return;
        }
        m->pc = pc;
        advance(m);
    }
}

static Void kernel_if(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Value v{};
        if (eval_atom(m, IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))), &v) != Status::Ok) return;
        m->pc = v.data != 0 ? IrStore::stmt(ir_stmt_b_stmt(m->program, IrStore::make_stmt(pc))) : IrStore::stmt(ir_stmt_c_stmt(m->program, IrStore::make_stmt(pc)));
        if (m->pc == id_none()) m->status = Status::Runtime;
    }
}

static Void kernel_call(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        U32 routine = IrStore::routine(ir_stmt_c_routine(m->program, IrStore::make_stmt(pc)));
        U32 argc = ir_stmt_arg_count(m->program, IrStore::make_stmt(pc));
        if (grow_scratch(m, argc + 1u) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        Value* args = ext_of(m)->scratch;
        for (U32 a = 0; a < argc; ++a) {
            if (eval_atom(m, IrStore::atom(ir_arg_atom(m->program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(m->program, IrStore::make_stmt(pc))) + a))), &args[a]) != Status::Ok) return;
        }
        if (grow_kont(m, m->kont_count + 1u) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        Kont* k = &m->kont[m->kont_count++];
        if (m->kont_count > ext_of(m)->kont_peak) ext_of(m)->kont_peak = m->kont_count;
        k->op = static_cast<U8>(KontOp::Return);
        k->unit_kind = m->unit_kind;
        k->unit = m->unit;
        k->pc = IrStore::stmt(ir_stmt_next(m->program, IrStore::make_stmt(pc)));
        k->dst_local = ir_stmt_dst(m->program, IrStore::make_stmt(pc));
        k->env_begin = m->env_root;
        k->env_count = m->env_count;
        ext_of(m)->kont_pred[m->kont_count - 1u] = ext_of(m)->pred_label;
        ext_of(m)->kont_label[m->kont_count - 1u] = ext_of(m)->cur_label;
        ext_of(m)->pred_label = id_none();
        ext_of(m)->cur_label = id_none();
        ext_of(m)->jumped = 0;
        m->env_root = EnvRoot{0xffffffffu};
        m->env_count = 0;
        m->unit_kind = static_cast<U8>(UnitKind::Routine);
        m->unit = routine;
        m->pc = IrStore::stmt(ir_routine_entry(m->program, IrStore::make_routine(routine)));
        for (U32 a = 0; a < argc; ++a) {
            SymId pname = ir_param_name(m->program, IrStore::make_param(IrStore::param(ir_routine_param_begin(m->program, IrStore::make_routine(routine))) + a));
            if (bind_value(m, pname, args[a]) != Status::Ok) {
                m->status = Status::Full;
                return;
            }
        }
    }
}

static Void kernel_tail(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        U32 sprite = IrStore::sprite(ir_stmt_c_sprite(m->program, IrStore::make_stmt(pc)));
        U32 argc = ir_stmt_arg_count(m->program, IrStore::make_stmt(pc));
        if (argc != ir_sprite_param_count(m->program, IrStore::make_sprite(sprite))) {
            m->status = Status::BadArg;
            return;
        }
        if (grow_scratch(m, argc + 1u) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        Value* args = ext_of(m)->scratch;
        for (U32 a = 0; a < argc; ++a) {
            if (eval_atom(m, IrStore::atom(ir_arg_atom(m->program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(m->program, IrStore::make_stmt(pc))) + a))), &args[a]) != Status::Ok) return;
        }
        m->env_root = EnvRoot{0xffffffffu};
        m->env_count = 0;
        m->unit_kind = static_cast<U8>(UnitKind::Sprite);
        m->unit = sprite;
        m->pc = IrStore::stmt(ir_sprite_entry(m->program, IrStore::make_sprite(sprite)));
        ext_of(m)->pred_label = id_none();
        ext_of(m)->cur_label = id_none();
        ext_of(m)->jumped = 0;
        if (argc == 0 || !enter_frame_instance(m, args[0])) {
            m->status = Status::Type;
            return;
        }
        for (U32 a = 0; a < argc; ++a) {
            SymId pname = ir_param_name(m->program, IrStore::make_param(IrStore::param(ir_sprite_param_begin(m->program, IrStore::make_sprite(sprite))) + a));
            if (bind_value(m, pname, args[a]) != Status::Ok) {
                m->status = Status::Full;
                return;
            }
        }
        if (bind_sprite_slots(m) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        if (compact_store(m) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
    }
}

static Void kernel_return(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Value v{};
        if (eval_atom(m, IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))), &v) != Status::Ok) return;
        if (m->kont_count == 0) {
            m->status = Status::Runtime;
            return;
        }
        Kont k = m->kont[--m->kont_count];
        if (k.op != static_cast<U8>(KontOp::Return)) {
            m->status = Status::Runtime;
            return;
        }
        ext_of(m)->pred_label = ext_of(m)->kont_pred[m->kont_count];
        ext_of(m)->cur_label = ext_of(m)->kont_label[m->kont_count];
        ext_of(m)->jumped = 0;
        m->env_root = k.env_begin;
        m->env_count = k.env_count;
        if (bind_value(m, k.dst_local, v) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        m->unit_kind = k.unit_kind;
        m->unit = k.unit;
        m->pc = k.pc;
        if (m->pc == id_none()) {
            m->status = Status::Runtime;
            return;
        }
        if (compact_store(m) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
    }
}

static Status frame_grow(MachineExt* ext, U32 need) noexcept {
    if (need <= ext->frame_cap) return Status::Ok;
    U32 cap = ext->frame_cap == 0 ? 4u : ext->frame_cap;
    while (cap < need) cap *= 2u;
    SpriteFrame* next = static_cast<SpriteFrame*>(arena_alloc(ext->cesk.arena, sizeof(SpriteFrame) * cap, alignof(SpriteFrame)));
    if (next == nullptr) return Status::Full;
    for (U32 i = 0; i < ext->frame_count; ++i) next[i] = ext->frames[i];
    ext->frames = next;
    ext->frame_cap = cap;
    return Status::Ok;
}

static Void kernel_frame(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        U32 sprite = IrStore::sprite(ir_stmt_c_sprite(m->program, IrStore::make_stmt(pc)));
        if (ir_stmt_arg_count(m->program, IrStore::make_stmt(pc)) != 0) {
            m->status = Status::BadArg;
            return;
        }
        MachineExt* ext = ext_of(m);
        if (frame_grow(ext, ext->frame_count + 1u) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        U32 id = ext->frame_count++;
        ext->frames[id].sprite = sprite;
        ext->frames[id].pc = IrStore::stmt(ir_sprite_entry(m->program, IrStore::make_sprite(sprite)));
        ext->frames[id].env_root = EnvRoot{0xffffffffu};
        ext->frames[id].started = 0;
        Value frame_val{static_cast<I64>(id), static_cast<U8>(ValKind::Frame)};
        if (bind_value(m, ir_stmt_dst(m->program, IrStore::make_stmt(pc)), frame_val) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        m->pc = pc;
        advance(m);
    }
}

static Void kernel_tail_frame(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Value v{};
        if (eval_atom(m, IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))), &v) != Status::Ok) return;
        if (v.kind != static_cast<U8>(ValKind::Frame) || v.data < 0) {
            m->status = Status::Type;
            return;
        }
        MachineExt* ext = ext_of(m);
        U32 argc = ir_stmt_arg_count(m->program, IrStore::make_stmt(pc));
        if (grow_scratch(m, argc + 1u) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        Value* args = ext_of(m)->scratch;
        for (U32 a = 0; a < argc; ++a) {
            if (eval_atom(m, IrStore::atom(ir_arg_atom(m->program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(m->program, IrStore::make_stmt(pc))) + a))), &args[a]) != Status::Ok) return;
        }
        U32 target = id_none();
        U32 sprite = id_none();
        Value inst = argc != 0 ? args[0] : v;
        if (inst.kind == static_cast<U8>(ValKind::Frame) && inst.data >= 0) {
            U32 base = static_cast<U32>(inst.data);
            if (base < m->store_count) {
                Value header{};
                if (store_read(m, base, &header) == Status::Ok && header.kind == static_cast<U8>(ValKind::Frame) && header.data >= 0) {
                    U32 cls = static_cast<U32>(header.data);
                    U32 match_n = 0;
                    U32 other_n = 0;
                    U32 only = id_none();
                    U32 other = id_none();
                    U32 fit_n = 0;
                    U32 fit_other_n = 0;
                    U32 fit_only = id_none();
                    U32 fit_other = id_none();
                    for (U32 s = 0; s < ir_sprite_count(m->program); ++s) {
                        if (IrStore::cls(ir_sprite_class(m->program, IrStore::make_sprite(s))) != cls) continue;
                        if (ir_sprite_param_count(m->program, IrStore::make_sprite(s)) != argc) continue;
                        Bool fit = true;
                        Bool exact = true;
                        for (U32 a = 0; a < argc; ++a) {
                            U8 want = ir_param_type(m->program, IrStore::make_param(IrStore::param(ir_sprite_param_begin(m->program, IrStore::make_sprite(s))) + a));
                            Bool frame_arg = args[a].kind == static_cast<U8>(ValKind::Frame);
                            Bool addr_arg = args[a].kind == static_cast<U8>(ValKind::Addr) || frame_arg;
                            if (want == static_cast<U8>(Type::Frame)) {
                                if (!frame_arg || args[a].data < 0) fit = false;
                                else {
                                    Value header{};
                                    U32 want_cls = IrStore::cls(ir_param_class(m->program, IrStore::make_param(IrStore::param(ir_sprite_param_begin(m->program, IrStore::make_sprite(s))) + a)));
                                    if (store_read(m, static_cast<U32>(args[a].data), &header) != Status::Ok || header.kind != static_cast<U8>(ValKind::Frame) || header.data < 0 || static_cast<U32>(header.data) != want_cls) fit = false;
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
                                U32 atom = IrStore::atom(ir_arg_atom(m->program, IrStore::make_arg(IrStore::arg(ir_stmt_arg_begin(m->program, IrStore::make_stmt(pc))) + a)));
                                Bool literal = atom < ir_atom_count(m->program) && (ir_atom_op(m->program, IrStore::make_atom(atom)) == static_cast<U8>(AtomOp::Int) || ir_atom_op(m->program, IrStore::make_atom(atom)) == static_cast<U8>(AtomOp::Float));
                                if (!literal || !literal_fits(ir_atom_payload(m->program, IrStore::make_atom(atom)), ir_atom_kind(m->program, IrStore::make_atom(atom)), want)) fit = false;
                            }
                        }
                        if (!fit) continue;
                        if (exact) {
                            ++match_n;
                            only = s;
                            if (s != m->unit) {
                                ++other_n;
                                other = s;
                            }
                        } else {
                            ++fit_n;
                            fit_only = s;
                            if (s != m->unit) {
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
                    if (sprite != id_none()) {
                        if (frame_grow(ext, ext->frame_count + 1u) != Status::Ok) {
                            m->status = Status::Full;
                            return;
                        }
                        target = ext->frame_count++;
                        ext->frames[target].sprite = sprite;
                        ext->frames[target].pc = IrStore::stmt(ir_sprite_entry(m->program, IrStore::make_sprite(sprite)));
                        ext->frames[target].env_root = EnvRoot{0xffffffffu};
                        ext->frames[target].started = 0;
                    }
                }
            }
        }
        if (sprite == id_none()) {
            m->status = Status::Type;
            return;
        }
        if (argc != ir_sprite_param_count(m->program, IrStore::make_sprite(sprite))) {
            m->status = Status::BadArg;
            return;
        }
        m->env_root = EnvRoot{0xffffffffu};
        m->env_count = 0;
        if (argc == 0 || !enter_frame_instance(m, args[0])) {
            m->status = Status::Type;
            return;
        }
        for (U32 a = 0; a < argc; ++a) {
            SymId pname = ir_param_name(m->program, IrStore::make_param(IrStore::param(ir_sprite_param_begin(m->program, IrStore::make_sprite(sprite))) + a));
            U8 want = ir_param_type(m->program, IrStore::make_param(IrStore::param(ir_sprite_param_begin(m->program, IrStore::make_sprite(sprite))) + a));
            if (type_is_num(want) && args[a].kind != type_kind(want)) {
                Value fitted{};
                if (!num_convert(args[a], want, &fitted)) {
                    m->status = Status::Type;
                    return;
                }
                args[a] = fitted;
            }
            if (bind_value(m, pname, args[a]) != Status::Ok) {
                m->status = Status::Full;
                return;
            }
        }
        m->unit_kind = static_cast<U8>(UnitKind::Sprite);
        m->unit = sprite;
        if (bind_sprite_slots(m) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        ext->frames[target].env_root = m->env_root;
        ext->frames[target].pc = IrStore::stmt(ir_sprite_entry(m->program, IrStore::make_sprite(sprite)));
        ext->frames[target].started = 1;
        m->frame = target;
        m->unit_kind = static_cast<U8>(UnitKind::Sprite);
        m->unit = sprite;
        m->pc = IrStore::stmt(ir_sprite_entry(m->program, IrStore::make_sprite(sprite)));
        ext->pred_label = id_none();
        ext->cur_label = id_none();
        ext->jumped = 0;
    }
}

static Void kernel_alloc(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Value frame{};
        if (alloc_frame_instance(m, IrStore::cls(ir_stmt_c_class(m->program, IrStore::make_stmt(pc))), &frame) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        if (bind_value(m, ir_stmt_dst(m->program, IrStore::make_stmt(pc)), frame) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        m->pc = pc;
        advance(m);
    }
}

static Void kernel_label(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        MachineExt* ext = ext_of(m);
        if (!ext->jumped) ext->pred_label = ext->cur_label;
        ext->jumped = 0;
        ext->cur_label = pc;
        m->pc = pc;
        advance(m);
    }
}

static Void kernel_jmp(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        MachineExt* ext = ext_of(m);
        ext->pred_label = ext->cur_label;
        ext->jumped = 1;
        m->pc = IrStore::stmt(ir_stmt_b_stmt(m->program, IrStore::make_stmt(pc)));
        if (m->pc == id_none() || m->pc >= ir_stmt_count(m->program)) m->status = Status::Runtime;
    }
}

static Void kernel_br(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Value v{};
        if (eval_atom(m, IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))), &v) != Status::Ok) return;
        MachineExt* ext = ext_of(m);
        ext->pred_label = ext->cur_label;
        ext->jumped = 1;
        m->pc = v.data != 0 ? IrStore::stmt(ir_stmt_b_stmt(m->program, IrStore::make_stmt(pc))) : IrStore::stmt(ir_stmt_c_stmt(m->program, IrStore::make_stmt(pc)));
        if (m->pc == id_none() || m->pc >= ir_stmt_count(m->program)) m->status = Status::Runtime;
    }
}

static Void kernel_phi(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        MachineExt* ext = ext_of(m);
        U32 chosen = id_none();
        for (U32 a = 0; a < ir_stmt_arg_count(m->program, IrStore::make_stmt(pc)); ++a) {
            U32 at = IrStore::arg(ir_stmt_arg_begin(m->program, IrStore::make_stmt(pc))) + a;
            if (IrStore::stmt(ir_arg_pred(m->program, IrStore::make_arg(at))) == ext->pred_label) {
                chosen = IrStore::atom(ir_arg_atom(m->program, IrStore::make_arg(at)));
                break;
            }
        }
        if (chosen == id_none()) {
            m->status = Status::Runtime;
            return;
        }
        Value v{};
        if (eval_atom(m, chosen, &v) != Status::Ok) return;
        if (bind_value(m, ir_stmt_dst(m->program, IrStore::make_stmt(pc)), v) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        m->pc = pc;
        advance(m);
    }
}

static Bool addr_value(Value v) noexcept { return v.kind == static_cast<U8>(ValKind::Addr) || v.kind == static_cast<U8>(ValKind::Frame); }

static Bool buf_atom_id(Cesk* m, U32 atom, U32* id) noexcept {
    if (atom >= ir_atom_count(m->program) || ir_atom_op(m->program, IrStore::make_atom(atom)) != static_cast<U8>(AtomOp::Buf)) return false;
    U32 buf = static_cast<U32>(ir_atom_payload(m->program, IrStore::make_atom(atom)));
    if (buf >= ir_buf_count(m->program)) return false;
    *id = buf;
    return true;
}

static Status buf_read_desc(Cesk* m, U32 buf, I64* base, I64* len) noexcept {
    MachineExt* ext = ext_of(m);
    if (buf >= ext->buf_desc_n) return Status::Runtime;
    Value b{};
    Value n{};
    if (store_read(m, ext->buf_desc[buf], &b) != Status::Ok) return Status::Runtime;
    if (store_read(m, ext->buf_desc[buf] + 1u, &n) != Status::Ok) return Status::Runtime;
    *base = b.data;
    *len = n.data;
    return Status::Ok;
}

static Status buf_write_desc(Cesk* m, U32 buf, I64 base, I64 len) noexcept {
    MachineExt* ext = ext_of(m);
    if (buf >= ext->buf_desc_n) return Status::Runtime;
    Value b{base, static_cast<U8>(ValKind::BufDesc)};
    Value n{len, static_cast<U8>(ValKind::Int)};
    if (store_write(m, ext->buf_desc[buf], b) != Status::Ok) return Status::Runtime;
    if (store_write(m, ext->buf_desc[buf] + 1u, n) != Status::Ok) return Status::Runtime;
    return Status::Ok;
}

static Status buf_read_born(Cesk* m, U32 buf, I64* born) noexcept {
    MachineExt* ext = ext_of(m);
    if (buf >= ext->buf_desc_n) return Status::Runtime;
    Value v{};
    if (store_read(m, ext->buf_desc[buf] + 2u, &v) != Status::Ok) return Status::Runtime;
    *born = v.data;
    return Status::Ok;
}

static Status buf_write_born(Cesk* m, U32 buf, I64 born) noexcept {
    MachineExt* ext = ext_of(m);
    if (buf >= ext->buf_desc_n) return Status::Runtime;
    Value v{born, static_cast<U8>(ValKind::Int)};
    if (store_write(m, ext->buf_desc[buf] + 2u, v) != Status::Ok) return Status::Runtime;
    return Status::Ok;
}

static Status buf_alloc_cells(Cesk* m, U32 n, U32* base) noexcept {
    U32 start = m->store_count;
    for (U32 i = 0; i < n; ++i) {
        Value zero{0, static_cast<U8>(ValKind::Int)};
        U32 addr = 0;
        if (store_alloc(m, zero, &addr) != Status::Ok || addr != start + i) return Status::Full;
    }
    *base = start;
    return Status::Ok;
}

static Status buf_lazy_init(Cesk* m, U32 buf) noexcept {
    if (buf >= ir_buf_count(m->program) || ir_buf_kind(m->program, IrStore::make_buf(buf)) != static_cast<U8>(BufKind::Lazy)) return Status::Runtime;
    I64 born = 0;
    I64 base = -1;
    I64 len = 0;
    if (buf_read_born(m, buf, &born) != Status::Ok || buf_read_desc(m, buf, &base, &len) != Status::Ok) return Status::Runtime;
    if (base >= 0) return Status::Ok;
    if (born != 0) return Status::Runtime;
    U32 neu = 0;
    U32 size = ir_buf_size(m->program, IrStore::make_buf(buf));
    if (buf_alloc_cells(m, size, &neu) != Status::Ok) return Status::Full;
    if (buf_write_desc(m, buf, static_cast<I64>(neu), static_cast<I64>(size)) != Status::Ok) return Status::Runtime;
    if (buf_write_born(m, buf, 1) != Status::Ok) return Status::Runtime;
    return Status::Ok;
}

static Status buf_touch(Cesk* m, U32 buf) noexcept {
    I64 base = -1;
    I64 len = 0;
    if (buf_read_desc(m, buf, &base, &len) != Status::Ok) return Status::Runtime;
    if (base >= 0) return Status::Ok;
    return buf_lazy_init(m, buf);
}

static Status init_buffers(Cesk* m) noexcept {
    MachineExt* ext = ext_of(m);
    ext->buf_desc_n = ir_buf_count(m->program);
    ext->buf_desc = static_cast<U32*>(arena_alloc(m->arena, sizeof(U32) * (ext->buf_desc_n + 1u), 4));
    if (ext->buf_desc == nullptr) return Status::Full;
    for (U32 i = 0; i < ext->buf_desc_n; ++i) {
        U32 desc = m->store_count;
        Value base{-1, static_cast<U8>(ValKind::BufDesc)};
        Value len{0, static_cast<U8>(ValKind::Int)};
        Value born{0, static_cast<U8>(ValKind::Int)};
        U32 addr = 0;
        if (store_alloc(m, base, &addr) != Status::Ok || addr != desc) return Status::Full;
        if (store_alloc(m, len, &addr) != Status::Ok || addr != desc + 1u) return Status::Full;
        if (store_alloc(m, born, &addr) != Status::Ok || addr != desc + 2u) return Status::Full;
        ext->buf_desc[i] = desc;
        if (ir_buf_kind(m->program, IrStore::make_buf(i)) != static_cast<U8>(BufKind::Fixed)) continue;
        U32 neu = 0;
        U32 size = ir_buf_size(m->program, IrStore::make_buf(i));
        if (buf_alloc_cells(m, size, &neu) != Status::Ok) return Status::Full;
        if (buf_write_desc(m, i, static_cast<I64>(neu), static_cast<I64>(size)) != Status::Ok) return Status::Runtime;
        if (buf_write_born(m, i, 1) != Status::Ok) return Status::Runtime;
    }
    return Status::Ok;
}

static Bool buf_index(Cesk* m, U32 buf, Value off, U32* at) noexcept {
    I64 base = -1;
    I64 len = 0;
    if (buf_touch(m, buf) != Status::Ok) return false;
    if (buf_read_desc(m, buf, &base, &len) != Status::Ok) return false;
    if (base < 0 || off.data < 0 || off.data >= len) return false;
    if (static_cast<U64>(base) + static_cast<U64>(off.data) > 0xffffffffull) return false;
    *at = static_cast<U32>(base) + static_cast<U32>(off.data);
    return true;
}

static Void kernel_load(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Value off{};
        if (eval_atom(m, IrStore::atom(ir_stmt_b_atom(m->program, IrStore::make_stmt(pc))), &off) != Status::Ok) return;
        U32 at = 0;
        U32 buf = id_none();
        if (buf_atom_id(m, IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))), &buf)) {
            if (!buf_index(m, buf, off, &at)) {
                m->status = Status::Runtime;
                return;
            }
        } else {
            Value addr{};
            if (eval_atom(m, IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))), &addr) != Status::Ok) return;
            if (!addr_value(addr) || addr.data < 0 || off.data < 0) {
                m->status = Status::Type;
                return;
            }
            if (static_cast<U64>(addr.data) + static_cast<U64>(off.data) > 0xffffffffull) {
                m->status = Status::Runtime;
                return;
            }
            at = static_cast<U32>(addr.data) + static_cast<U32>(off.data);
        }
        Value v{};
        if (store_read(m, at, &v) != Status::Ok) {
            m->status = Status::Runtime;
            return;
        }
        Value typed{};
        if (!num_cast(v, ir_stmt_type(m->program, IrStore::make_stmt(pc)), &typed)) {
            m->status = Status::Type;
            return;
        }
        if (bind_value(m, ir_stmt_dst(m->program, IrStore::make_stmt(pc)), typed) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        m->pc = pc;
        advance(m);
    }
}

static Void kernel_addr_store(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Value off{};
        Value v{};
        if (eval_atom(m, IrStore::atom(ir_stmt_b_atom(m->program, IrStore::make_stmt(pc))), &off) != Status::Ok) return;
        if (eval_atom(m, IrStore::atom(ir_stmt_c_atom(m->program, IrStore::make_stmt(pc))), &v) != Status::Ok) return;
        U32 at = 0;
        U32 buf = id_none();
        if (buf_atom_id(m, IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))), &buf)) {
            if (!buf_index(m, buf, off, &at)) {
                m->status = Status::Runtime;
                return;
            }
        } else {
            Value addr{};
            if (eval_atom(m, IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))), &addr) != Status::Ok) return;
            if (!addr_value(addr) || addr.data < 0 || off.data < 0) {
                m->status = Status::Type;
                return;
            }
            if (static_cast<U64>(addr.data) + static_cast<U64>(off.data) > 0xffffffffull) {
                m->status = Status::Runtime;
                return;
            }
            at = static_cast<U32>(addr.data) + static_cast<U32>(off.data);
        }
        if (store_write(m, at, v) != Status::Ok) {
            m->status = Status::Runtime;
            return;
        }
        m->pc = pc;
        advance(m);
    }
}

static Void kernel_buf_alloc(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Value size{};
        if (eval_atom(m, IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))), &size) != Status::Ok) return;
        U32 buf = IrStore::buf(ir_stmt_c_buf(m->program, IrStore::make_stmt(pc)));
        I64 base = -1;
        I64 len = 0;
        if (size.data < 0 || buf_read_desc(m, buf, &base, &len) != Status::Ok || base >= 0) {
            m->status = Status::Runtime;
            return;
        }
        U32 neu = 0;
        if (buf_alloc_cells(m, static_cast<U32>(size.data), &neu) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        if (buf_write_desc(m, buf, static_cast<I64>(neu), size.data) != Status::Ok || buf_write_born(m, buf, 1) != Status::Ok) {
            m->status = Status::Runtime;
            return;
        }
        m->pc = pc;
        advance(m);
    }
}

static Void kernel_buf_realloc(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Value size{};
        if (eval_atom(m, IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))), &size) != Status::Ok) return;
        U32 buf = IrStore::buf(ir_stmt_c_buf(m->program, IrStore::make_stmt(pc)));
        I64 base = -1;
        I64 len = 0;
        if (buf_touch(m, buf) != Status::Ok || size.data < 0 || buf_read_desc(m, buf, &base, &len) != Status::Ok || base < 0) {
            m->status = Status::Runtime;
            return;
        }
        U32 neu = 0;
        U32 want = static_cast<U32>(size.data);
        if (buf_alloc_cells(m, want, &neu) != Status::Ok) {
            m->status = Status::Full;
            return;
        }
        U32 keep = static_cast<U32>(len) < want ? static_cast<U32>(len) : want;
        for (U32 c = 0; c < keep; ++c) {
            Value cell{};
            if (store_read(m, static_cast<U32>(base) + c, &cell) != Status::Ok || store_write(m, neu + c, cell) != Status::Ok) {
                m->status = Status::Runtime;
                return;
            }
        }
        if (buf_write_desc(m, buf, static_cast<I64>(neu), size.data) != Status::Ok) {
            m->status = Status::Runtime;
            return;
        }
        m->pc = pc;
        advance(m);
    }
}

static Void kernel_buf_free(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        U32 buf = IrStore::buf(ir_stmt_c_buf(m->program, IrStore::make_stmt(pc)));
        I64 base = -1;
        I64 len = 0;
        if (buf_touch(m, buf) != Status::Ok || buf_read_desc(m, buf, &base, &len) != Status::Ok || base < 0) {
            m->status = Status::Runtime;
            return;
        }
        if (buf_write_desc(m, buf, -1, 0) != Status::Ok) {
            m->status = Status::Runtime;
            return;
        }
        m->pc = pc;
        advance(m);
    }
}

static Void kernel_halt(Cesk* m, const U32* jobs, U32 count) noexcept {
    for (U32 i = 0; i < count; ++i) {
        U32 pc = jobs[i];
        Value v{};
        if (eval_atom(m, IrStore::atom(ir_stmt_a_atom(m->program, IrStore::make_stmt(pc))), &v) != Status::Ok) return;
        m->result = v;
        m->halted = true;
    }
}

static Void classify(Cesk* m, JobLists* jobs) noexcept {
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) jobs->count[k] = 0;
    if (m->halted || m->status != Status::Ok) return;
    if (m->pc >= ir_stmt_count(m->program)) {
        m->status = Status::Runtime;
        return;
    }
    U8 op = ir_stmt_op(m->program, IrStore::make_stmt(m->pc));
    if (op >= static_cast<U8>(StmtOp::Count)) {
        m->status = Status::Runtime;
        return;
    }
    jobs->ids[op][jobs->count[op]++] = m->pc;
}

static Status cesk_init(Cesk* m, MachineExt* ext, const Program* program, Arena* arena, const Value* args, U32 argc, const Bind* binds, U32 bind_count) noexcept {
    mem_set(ext, 0, sizeof(MachineExt));
    m = &ext->cesk;
    m->program = program;
    m->arena = arena;
    m->status = Status::Ok;
    m->slot_count = ir_slot_count(program);
    if (env_init(&ext->env, arena) != Status::Ok) return Status::Full;
    if (piece_init(&ext->store, arena) != Status::Ok) return Status::Full;
    m->env_root = EnvRoot{0xffffffffu};
    m->store_root = id_none();
    IrSpriteId sprite_id = ir_main_sprite(program);
    if (!ir_sprite_live(program, sprite_id)) return Status::BadArg;
    U32 sprite = IrStore::sprite(sprite_id);
    Value main_frame{};
    if (alloc_frame_instance(m, IrStore::cls(ir_sprite_class(program, sprite_id)), &main_frame) != Status::Ok) return Status::Full;
    ext->frame_base = static_cast<U32>(main_frame.data);
    ext->frame_class = IrStore::cls(ir_sprite_class(program, sprite_id));
    for (U32 i = 0; i < bind_count; ++i) {
        if (!ir_slot_live(program, binds[i].slot)) return Status::BadArg;
        if (ir_slot_class(program, binds[i].slot) != ir_sprite_class(program, sprite_id)) return Status::BadArg;
        Value bound{binds[i].value, binds[i].kind};
        if (store_write(m, ext->frame_base + ir_slot_offset(program, binds[i].slot), bound) != Status::Ok) return Status::Runtime;
    }
    if (ir_sprite_param_count(program, sprite_id) == 0 || argc != program_sprite_value_argc(program, sprite_id)) return Status::BadArg;
    m->unit_kind = static_cast<U8>(UnitKind::Sprite);
    m->unit = sprite;
    m->pc = IrStore::stmt(ir_sprite_entry(program, sprite_id));
    ext->pred_label = id_none();
    ext->cur_label = id_none();
    ext->jumped = 0;
    m->frame = 0;
    if (frame_grow(ext, 1) != Status::Ok) return Status::Full;
    ext->frames[0].sprite = sprite;
    ext->frames[0].pc = m->pc;
    ext->frames[0].env_root = EnvRoot{0xffffffffu};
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
            if (alloc_frame_instance(m, IrStore::cls(ir_param_class(program, at)), &extra) != Status::Ok) return Status::Full;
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
    if (m->halted || m->status != Status::Ok) {
        *done = true;
        return m->status;
    }
    MachineExt* ext = ext_of(m);
    if (ext->trace != nullptr && ext->trace_n < ext->trace_cap) ext->trace[ext->trace_n++] = m->pc;
    classify(m, run->jobs);
    if (m->status != Status::Ok) return m->status;
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
        if (run->jobs->count[k] == 0) continue;
        run->kernels[k](m, run->jobs->ids[k], run->jobs->count[k]);
    }
    *done = m->halted || m->status != Status::Ok;
    return m->status;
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
    Status driven = step_drive(&run, cesk_step, &m->steps, max_steps());
    if (driven != Status::Ok) return driven;
    if (m->status != Status::Ok) return m->status;
    *result = m->result;
    return Status::Ok;
}

static Status cesk_run_slots_tables(const Program* program, Arena* arena, const Value* args, U32 argc, const Bind* binds, U32 bind_count, Value* result) noexcept {
    if (program == nullptr || arena == nullptr || result == nullptr) return Status::BadArg;
    MachineExt* ext = static_cast<MachineExt*>(arena_alloc(arena, sizeof(MachineExt), alignof(MachineExt)));
    if (ext == nullptr) return Status::Full;
    Status st = cesk_init(&ext->cesk, ext, program, arena, args, argc, binds, bind_count);
    if (st != Status::Ok) return st;
    JobLists jobs{};
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
        jobs.ids[k] = static_cast<U32*>(arena_alloc(arena, sizeof(U32), 4));
        if (jobs.ids[k] == nullptr) return Status::Full;
    }
    return cesk_loop(&ext->cesk, &jobs, result);
}

static Status cesk_run_trace_tables(const Program* program, Arena* arena, const Value* args, U32 argc, Value* result, U32* trace, U32 cap, U32* n) noexcept {
    if (program == nullptr || arena == nullptr || result == nullptr || n == nullptr) return Status::BadArg;
    MachineExt* ext = static_cast<MachineExt*>(arena_alloc(arena, sizeof(MachineExt), alignof(MachineExt)));
    if (ext == nullptr) return Status::Full;
    Status st = cesk_init(&ext->cesk, ext, program, arena, args, argc, nullptr, 0);
    if (st != Status::Ok) return st;
    ext->trace = trace;
    ext->trace_cap = cap;
    ext->trace_n = 0;
    JobLists jobs{};
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
        jobs.ids[k] = static_cast<U32*>(arena_alloc(arena, sizeof(U32), 4));
        if (jobs.ids[k] == nullptr) return Status::Full;
    }
    st = cesk_loop(&ext->cesk, &jobs, result);
    *n = ext->trace_n;
    return st;
}

static Status cesk_run_kont_peak_tables(const Program* program, Arena* arena, const Value* args, U32 argc, Value* result, U32* peak) noexcept {
    if (program == nullptr || arena == nullptr || result == nullptr || peak == nullptr) return Status::BadArg;
    MachineExt* ext = static_cast<MachineExt*>(arena_alloc(arena, sizeof(MachineExt), alignof(MachineExt)));
    if (ext == nullptr) return Status::Full;
    Status st = cesk_init(&ext->cesk, ext, program, arena, args, argc, nullptr, 0);
    if (st != Status::Ok) return st;
    JobLists jobs{};
    for (U32 k = 0; k < static_cast<U32>(StmtOp::Count); ++k) {
        jobs.ids[k] = static_cast<U32*>(arena_alloc(arena, sizeof(U32), 4));
        if (jobs.ids[k] == nullptr) return Status::Full;
    }
    st = cesk_loop(&ext->cesk, &jobs, result);
    *peak = ext->kont_peak;
    return st;
}

Status cesk_run(ArcState* st, const Program* program, const Value* args, U32 argc, Value* result) noexcept {
    if (st == nullptr) return Status::BadArg;
    return cesk_run_slots_tables(program, &st->arena, args, argc, nullptr, 0, result);
}

Status cesk_run_slots(ArcState* st, const Program* program, const Value* args, U32 argc, const Bind* binds, U32 bind_count, Value* result) noexcept {
    if (st == nullptr) return Status::BadArg;
    return cesk_run_slots_tables(program, &st->arena, args, argc, binds, bind_count, result);
}

Status cesk_run_trace(ArcState* st, const Program* program, const Value* args, U32 argc, Value* result, U32* trace, U32 cap, U32* n) noexcept {
    if (st == nullptr) return Status::BadArg;
    return cesk_run_trace_tables(program, &st->arena, args, argc, result, trace, cap, n);
}

Status cesk_run_kont_peak(ArcState* st, const Program* program, const Value* args, U32 argc, Value* result, U32* peak) noexcept {
    if (st == nullptr) return Status::BadArg;
    return cesk_run_kont_peak_tables(program, &st->arena, args, argc, result, peak);
}

} // namespace pe
