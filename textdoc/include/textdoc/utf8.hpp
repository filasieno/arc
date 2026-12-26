#pragma once

#include "textdoc/types.hpp"

namespace textdoc {

U64 utf8_decode_replace(const U8* in, U64 n, U8* out, U64 cap);
U64 utf16_units(const U8* s, U64 n);
U64 utf16_to_byte(const U8* s, U64 n, U64 units);

}
