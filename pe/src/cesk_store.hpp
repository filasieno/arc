#pragma once
#include "pe/cesk.hpp"

namespace pe {

struct Kont {
    U8 op;
    U8 unit_kind;
    IrSpriteId sprite;
    IrRoutineId routine;
    IrStmtId pc;
    SymId dst_local;
    EnvRoot env_begin;
    U32 env_count;
};

struct CeskLayout {
    const Program* program;
    Arena* arena;

    U8 unit_kind;
    IrSpriteId sprite;
    IrRoutineId routine;
    IrStmtId pc;

    EnvRoot env_root;
    U32 env_count;
    SymId* env_name;
    U32* env_addr;

    U32 store_count;
    I64* store_data;
    U8* store_kind;

    U32 stream_addr;
    PieceRoot store_root;
    U32 frame;
    U32 slot_count;
    I64* slot_data;
    U8* slot_kind;

    U32 kont_count;
    Kont* kont;

    U32 env_cap;
    U32 store_cap;
    U32 kont_cap;

    U32 steps;
    Bool halted;
    Value result;
    Status status;
};

inline CeskLayout* cestore(Cesk* machine) noexcept { return reinterpret_cast<CeskLayout*>(machine); }
inline const CeskLayout* cestore(const Cesk* machine) noexcept { return reinterpret_cast<const CeskLayout*>(machine); }

} // namespace pe
