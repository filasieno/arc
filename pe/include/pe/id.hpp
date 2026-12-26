#pragma once

#include "pe/mem.hpp"
#include "pe/types.hpp"

namespace pe {

struct IdBitSet {
private:
    alignas(8) [[maybe_unused]] U8 opaque_[24];
};

struct IdMap {
private:
    alignas(8) [[maybe_unused]] U8 opaque_[24];
};

struct AstExprList {
private:
    alignas(8) [[maybe_unused]] U8 opaque_[24];
};

struct AstStmtList {
private:
    alignas(8) [[maybe_unused]] U8 opaque_[24];
};

struct IrStmtList {
private:
    alignas(8) [[maybe_unused]] U8 opaque_[24];
};

Bool id_bitset_ready(const IdBitSet* set) noexcept;
Void id_bitset_clear(IdBitSet* set) noexcept;
Bool id_map_ready(const IdMap* map) noexcept;

} // namespace pe
