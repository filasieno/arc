#pragma once

#include "textdoc/types.hpp"

namespace textdoc {

U64 utf8_decode_replace(const U8* in, U64 n, U8* out, U64 cap);
U64 utf16_units(const U8* s, U64 n);
U64 utf16_to_byte(const U8* s, U64 n, U64 units);
U64 utf16_encode_wtf8(const U8* s, U64 n, U64 start_unit, U64 end_unit, U8* out, U64 cap);
U64 utf16_replace_wtf8(const U8* s, U64 n, U64 start_unit, U64 end_unit, const U8* ins, U64 ins_n, U8* out, U64 cap);
U8 utf8_is_wtf8_surrogate(const U8* s, U64 i, U64 n);
U64 utf8_units(const U8* s, U64 n);
U64 utf32_units(const U8* s, U64 n);
U64 encoding_units(Encoding encoding, const U8* s, U64 n);
inline U32 utf8_seq_len(U8 c) { return 1u + (c >= 0xC0) + (c >= 0xE0) + (c >= 0xF0); }
U32 utf8_unit_width(const U8* s, U64 i, U64 n);

}
