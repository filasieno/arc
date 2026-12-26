#pragma once
#include "pe/ir.hpp"

namespace pe {

struct IrStore {
    static U32 atom(IrAtomId id) noexcept { return id.idx; }
    static U32 stmt(IrStmtId id) noexcept { return id.idx; }
    static U32 routine(IrRoutineId id) noexcept { return id.idx; }
    static U32 sprite(IrSpriteId id) noexcept { return id.idx; }
    static U32 cls(IrClassId id) noexcept { return id.idx; }
    static U32 buf(IrBufId id) noexcept { return id.idx; }
    static U32 param(IrParamId id) noexcept { return id.idx; }
    static U32 slot(IrSlotId id) noexcept { return id.idx; }
    static U32 arg(IrArgId id) noexcept { return id.idx; }
    static IrAtomId make_atom(U32 v) noexcept { return IrAtomId(v); }
    static IrStmtId make_stmt(U32 v) noexcept { return IrStmtId(v); }
    static IrRoutineId make_routine(U32 v) noexcept { return IrRoutineId(v); }
    static IrSpriteId make_sprite(U32 v) noexcept { return IrSpriteId(v); }
    static IrClassId make_class(U32 v) noexcept { return IrClassId(v); }
    static IrBufId make_buf(U32 v) noexcept { return IrBufId(v); }
    static IrParamId make_param(U32 v) noexcept { return IrParamId(v); }
    static IrSlotId make_slot(U32 v) noexcept { return IrSlotId(v); }
    static IrArgId make_arg(U32 v) noexcept { return IrArgId(v); }
};

} // namespace pe
