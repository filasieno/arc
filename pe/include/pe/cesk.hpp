#pragma once

#include "pe/ir.hpp"

namespace pe {

enum class KontOp : U8 { Halt = 0, Return = 1 };

struct Value {
    I64 data;
    U8 kind;
};

struct Kont {
    U8 op;
    U8 unit_kind;
    U32 unit;
    U32 pc;
    U32 dst_local;
    U32 env_begin;
    U32 env_count;
};

struct Cesk {
    const Program* program;
    Arena* arena;

    U8 unit_kind;
    U32 unit;
    U32 pc;

    U32 env_root;
    U32 env_count;
    U32* env_name;
    U32* env_addr;

    U32 store_count;
    I64* store_data;
    U8* store_kind;

    U32 stream_addr;
    U32 store_root;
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

Status cesk_run(const Program* program, Arena* arena, const Value* args, U32 argc, Value* result) noexcept;
Status cesk_run_slots(const Program* program, Arena* arena, const Value* args, U32 argc, const Bind* binds, U32 bind_count, Value* result) noexcept;
Status cesk_run_trace(const Program* program, Arena* arena, const Value* args, U32 argc, Value* result, U32* trace, U32 cap, U32* n) noexcept;
Status cesk_run_kont_peak(const Program* program, Arena* arena, const Value* args, U32 argc, Value* result, U32* peak) noexcept;

} // namespace pe
