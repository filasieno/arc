#pragma once

#include "pe/ast.hpp"
#include "pe/types.hpp"

namespace pe {

struct AstValue {
    I64 data;
    U8 kind;
};

Bool ast_type_is_int(U8 type) noexcept;
Bool ast_type_is_uint(U8 type) noexcept;
Bool ast_type_is_float(U8 type) noexcept;
Bool ast_type_is_num(U8 type) noexcept;
Bool ast_literal_fits(I64 payload, U8 literal_type, U8 want) noexcept;
U8 ast_type_kind(U8 type) noexcept;
U8 ast_type_size(U8 type) noexcept;
I64 ast_float_bits_as(I64 f64_bits, U8 type) noexcept;
Bool ast_num_cast(AstValue in, U8 want, AstValue* out) noexcept;
Bool ast_num_convert(AstValue in, U8 want, AstValue* out) noexcept;

} // namespace pe
