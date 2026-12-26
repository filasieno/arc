#pragma once

#include "pe/ir.hpp"
#include "pe/mem.hpp"
#include "pe/piece.hpp"
#include "pe/sym.hpp"

namespace pe {

struct Env;

struct EnvRoot {
private:
    U32 idx;
    constexpr explicit EnvRoot(U32 v) : idx(v) {}
    friend struct Env;
    friend U32 env_root_idx(EnvRoot id) noexcept;
    friend EnvRoot env_root_from_idx(U32 idx) noexcept;
public:
    constexpr EnvRoot() : idx(0xffffffffu) {}
};

struct StoreAddr {
private:
    U32 idx;
    constexpr explicit StoreAddr(U32 v) : idx(v) {}
    friend struct Env;
    friend U32 store_addr_idx(StoreAddr id) noexcept;
    friend StoreAddr store_addr_from_idx(U32 idx) noexcept;
public:
    constexpr StoreAddr() : idx(0xffffffffu) {}
};

struct EnvBind {
    SymId name;
    IrSlotId slot;
    StoreAddr addr;
};

Env* env_alloc(Arena* arena) noexcept;
Status env_init(Env* env, Arena* arena) noexcept;
StoreAddr env_find(const Env* env, EnvRoot root, SymId name) noexcept;
StoreAddr env_find_slot(const Env* env, EnvRoot root, IrSlotId slot) noexcept;
Status env_insert(Env* env, EnvRoot root, SymId name, StoreAddr addr, EnvRoot* next_root) noexcept;
Status env_insert_slot(Env* env, EnvRoot root, IrSlotId slot, StoreAddr addr, EnvRoot* next_root) noexcept;
Status env_insert_bind(Env* env, EnvRoot root, EnvBind bind, EnvRoot* next_root) noexcept;
Status env_collect(const Env* env, EnvRoot root, EnvBind* out, U32 cap, U32* count) noexcept;
StoreAddr store_addr_piece(PieceAddr addr) noexcept;
PieceAddr piece_addr_store(StoreAddr addr) noexcept;
U32 env_count(const Env* env) noexcept;
U32 env_bind_count(const Env* env, EnvRoot root) noexcept;
Bool env_none(EnvRoot id) noexcept;
Bool store_addr_none(StoreAddr id) noexcept;
Bool operator==(EnvRoot a, EnvRoot b) noexcept;
Bool operator!=(EnvRoot a, EnvRoot b) noexcept;
Bool operator==(StoreAddr a, StoreAddr b) noexcept;
Bool operator!=(StoreAddr a, StoreAddr b) noexcept;
EnvRoot env_root_none() noexcept;
Bool env_root_live(const Env* env, EnvRoot root) noexcept;

} // namespace pe
