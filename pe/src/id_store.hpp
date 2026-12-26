#pragma once

#include "pe/id.hpp"

namespace pe {

Void id_bitset_mark_raw(IdBitSet* set, U32 idx) noexcept;
Bool id_bitset_marked_raw(const IdBitSet* set, U32 idx) noexcept;
Void id_map_set_raw(IdMap* map, U32 idx, const Void* value) noexcept;
Void id_map_get_raw(const IdMap* map, U32 idx, Void* value) noexcept;

} // namespace pe
