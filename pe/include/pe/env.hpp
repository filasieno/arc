#pragma once

#include "pe/mem.hpp"
#include "pe/piece.hpp"

namespace pe {

struct SymId;
struct IrSlotId;

struct EnvRoot {
private:
    U32 idx;
    constexpr explicit EnvRoot(U32 v) : idx(v) {}
    friend U32 env_root_idx(EnvRoot id) noexcept;
    friend EnvRoot env_root_from_idx(U32 idx) noexcept;
public:
    constexpr EnvRoot() : idx(id_none()) {}
};

struct EnvKey {
private:
    U32 bits;
    constexpr explicit EnvKey(U32 v) : bits(v) {}
    friend U32 env_key_bits(EnvKey id) noexcept;
    friend EnvKey env_key_from_bits(U32 bits) noexcept;
public:
    constexpr EnvKey() : bits(0) {}
};

struct StoreAddr {
private:
    U32 idx;
    constexpr explicit StoreAddr(U32 v) : idx(v) {}
    friend U32 store_addr_idx(StoreAddr id) noexcept;
    friend StoreAddr store_addr_from_idx(U32 idx) noexcept;
public:
    constexpr StoreAddr() : idx(id_none()) {}
};

struct EnvNode {
    EnvKey key;
    StoreAddr addr;
    EnvRoot left;
    EnvRoot right;
    U32 height;
};

struct Env {
    Arena* arena;
    EnvNode* nodes;
    U32 count;
    U32 cap;
};

Status env_init(Env* env, Arena* arena) noexcept;
StoreAddr env_find(const Env* env, EnvRoot root, EnvKey key) noexcept;
StoreAddr store_addr_piece(PieceAddr addr) noexcept;
PieceAddr piece_addr_store(StoreAddr addr) noexcept;
Status env_insert(Env* env, EnvRoot root, EnvKey key, StoreAddr addr, EnvRoot* next_root) noexcept;
U32 env_count(const Env* env) noexcept;
EnvRoot env_left(const Env* env, EnvRoot root) noexcept;
EnvRoot env_right(const Env* env, EnvRoot root) noexcept;
EnvKey env_node_key(const Env* env, EnvRoot root) noexcept;
StoreAddr env_node_addr(const Env* env, EnvRoot root) noexcept;
Bool env_none(EnvRoot id) noexcept;
Bool store_addr_none(StoreAddr id) noexcept;
Bool operator==(EnvRoot a, EnvRoot b) noexcept;
Bool operator!=(EnvRoot a, EnvRoot b) noexcept;
Bool operator==(EnvKey a, EnvKey b) noexcept;
Bool operator!=(EnvKey a, EnvKey b) noexcept;
Bool operator<(EnvKey a, EnvKey b) noexcept;
Bool operator==(StoreAddr a, StoreAddr b) noexcept;
Bool operator!=(StoreAddr a, StoreAddr b) noexcept;
EnvRoot env_root(U32 idx) noexcept;
EnvKey env_key(U32 bits) noexcept;
StoreAddr store_addr(U32 idx) noexcept;
EnvRoot env_root_none() noexcept;
EnvKey env_key_sym(SymId name) noexcept;
EnvKey env_key_slot(IrSlotId slot) noexcept;
U32 store_addr_get(StoreAddr addr) noexcept;
Bool env_root_live(const Env* env, EnvRoot root) noexcept;

} // namespace pe
