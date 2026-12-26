#pragma once

#include "pe/cesk.hpp"
#include "pe/ir.hpp"
#include "pe/piece.hpp"

namespace pe {

struct ArcState;

enum class AbsOp : U8 { StaticInt = 0, StaticBool = 1, Dynamic = 2, Frame = 3 };

struct AbsVal {
    U8 op;
    U8 pad[3];
    IrAtomId atom;
    I64 payload;
    PieceAddr addr;
};

struct SpecKey {
    IrSpriteId sprite;
    U32 hash;
    U32 slot_mask_words;
    IdMap static_mask;
    IdMap static_slot;
    IdMap static_slot_kind;
    U32 extra_count;
    U8* extra_static;
    I64* extra_value;
    U8* extra_kind;
    IrSpriteId residual_sprite;
};

Status pe_specialize(ArcState* st, const Bind* binds, U32 bind_count, const AbsVal* main_args, U32 main_argc) noexcept;
Status pe_specialize_trace(ArcState* st, const Bind* binds, U32 bind_count, const AbsVal* main_args, U32 main_argc, IrStmtId* trace, U32 cap, U32* n) noexcept;

} // namespace pe
