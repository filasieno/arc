#pragma once

#include "pe/types.hpp"

namespace pe {

struct Value {
    I64 data;
    U8 kind;
};

Bool type_is_int(U8 type) noexcept;
Bool type_is_uint(U8 type) noexcept;
Bool type_is_float(U8 type) noexcept;
Bool type_is_num(U8 type) noexcept;
Bool literal_fits(I64 payload, U8 literal_type, U8 want) noexcept;
U8 type_kind(U8 type) noexcept;
Value num_bin(Value a, Value b, U8 op) noexcept;
Bool num_bin_ok(Value a, Value b, U8 op) noexcept;
Value num_unary(Value a, U8 op) noexcept;
const Char* type_name(U8 type) noexcept;
I64 float_bits_as(I64 f64_bits, U8 type) noexcept;
Bool num_cast(Value in, U8 want, Value* out) noexcept;
Bool num_convert(Value in, U8 want, Value* out) noexcept;
U8 type_size(U8 type) noexcept;

} // namespace pe
