#pragma once

#include "pe/env.hpp"
#include "pe/ir.hpp"
#include "pe/num.hpp"
#include "pe/piece.hpp"
#include "pe/sym.hpp"

namespace pe {

struct ArcState;

enum class KontOp : U8 { Halt = 0, Return = 1 };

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

struct Cesk {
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

Status cesk_run(ArcState* st, const Program* program, const Value* args, U32 argc, Value* result) noexcept;
Status cesk_run_slots(ArcState* st, const Program* program, const Value* args, U32 argc, const Bind* binds, U32 bind_count, Value* result) noexcept;
Status cesk_run_trace(ArcState* st, const Program* program, const Value* args, U32 argc, Value* result, IrStmtId* trace, U32 cap, U32* n) noexcept;
Status cesk_run_kont_peak(ArcState* st, const Program* program, const Value* args, U32 argc, Value* result, U32* peak) noexcept;

} // namespace pe
