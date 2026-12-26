#pragma once
#include "pe/ast.hpp"

namespace pe {

struct AstStore {
    static U32 expr(AstExprId id) noexcept { return id.idx; }
    static U32 stmt(AstStmtId id) noexcept { return id.idx; }
    static U32 routine(AstRoutineId id) noexcept { return id.idx; }
    static U32 sprite(AstSpriteId id) noexcept { return id.idx; }
    static U32 cls(AstClassId id) noexcept { return id.idx; }
    static U32 buf(AstBufId id) noexcept { return id.idx; }
    static U32 param(AstParamId id) noexcept { return id.idx; }
    static U32 slot(AstSlotId id) noexcept { return id.idx; }
    static U32 arg(AstArgId id) noexcept { return id.idx; }
    static AstExprId make_expr(U32 v) noexcept { return AstExprId(v); }
    static AstStmtId make_stmt(U32 v) noexcept { return AstStmtId(v); }
    static AstRoutineId make_routine(U32 v) noexcept { return AstRoutineId(v); }
    static AstSpriteId make_sprite(U32 v) noexcept { return AstSpriteId(v); }
    static AstClassId make_class(U32 v) noexcept { return AstClassId(v); }
    static AstBufId make_buf(U32 v) noexcept { return AstBufId(v); }
    static AstParamId make_param(U32 v) noexcept { return AstParamId(v); }
    static AstSlotId make_slot(U32 v) noexcept { return AstSlotId(v); }
    static AstArgId make_arg(U32 v) noexcept { return AstArgId(v); }
};

} // namespace pe
