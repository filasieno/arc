#include "textdoc/utf8.hpp"

namespace textdoc {

U64 utf8_decode_replace(const U8* in, U64 n, U8* out, U64 cap) {
    U64 i = 0;
    U64 o = 0;
    while (i < n) {
        U8 c = in[i];
        U32 cp = 0;
        U32 need = 0;
        if (c < 0x80) {
            cp = c;
            need = 0;
        } else if ((c & 0xE0) == 0xC0) {
            cp = c & 0x1F;
            need = 1;
        } else if ((c & 0xF0) == 0xE0) {
            cp = c & 0x0F;
            need = 2;
        } else if ((c & 0xF8) == 0xF0) {
            cp = c & 0x07;
            need = 3;
        } else {
            cp = 0xFFFD;
            need = 0;
            i++;
            if (o + 3 > cap) return o;
            out[o++] = 0xEF;
            out[o++] = 0xBF;
            out[o++] = 0xBD;
            continue;
        }
        if (i + need >= n && need > 0) {
            cp = 0xFFFD;
            i = n;
        } else {
            bool bad = false;
            for (U32 k = 1; k <= need; k++) {
                U8 cc = in[i + k];
                if ((cc & 0xC0) != 0x80) {
                    bad = true;
                    break;
                }
                cp = (cp << 6) | (cc & 0x3F);
            }
            if (bad || (need == 1 && cp < 0x80) || (need == 2 && cp < 0x800) || (need == 3 && cp < 0x10000) || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
                cp = 0xFFFD;
                i++;
            } else {
                i += need + 1;
            }
        }
        if (cp < 0x80) {
            if (o + 1 > cap) return o;
            out[o++] = (U8)cp;
        } else if (cp < 0x800) {
            if (o + 2 > cap) return o;
            out[o++] = (U8)(0xC0 | (cp >> 6));
            out[o++] = (U8)(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            if (o + 3 > cap) return o;
            out[o++] = (U8)(0xE0 | (cp >> 12));
            out[o++] = (U8)(0x80 | ((cp >> 6) & 0x3F));
            out[o++] = (U8)(0x80 | (cp & 0x3F));
        } else {
            if (o + 4 > cap) return o;
            out[o++] = (U8)(0xF0 | (cp >> 18));
            out[o++] = (U8)(0x80 | ((cp >> 12) & 0x3F));
            out[o++] = (U8)(0x80 | ((cp >> 6) & 0x3F));
            out[o++] = (U8)(0x80 | (cp & 0x3F));
        }
    }
    return o;
}

static U64 ascii_prefix(const U8* s, U64 n, U64 i) {
    while (i + 8 <= n) {
        U64 word = 0;
        __builtin_memcpy(&word, s + i, 8);
        if (word & 0x8080808080808080ull) break;
        i += 8;
    }
    while (i < n && s[i] < 0x80) i++;
    return i;
}

U64 utf16_units(const U8* s, U64 n) {
    U64 i = ascii_prefix(s, n, 0);
    U64 units = i;
    while (i < n) {
        U8 c = s[i];
        U32 len = 1;
        U32 cp = c;
        if (c >= 0xF0) {
            len = 4;
            cp = ((c & 0x07) << 18) | ((s[i + 1] & 0x3F) << 12) | ((s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F);
        } else if (c >= 0xE0) {
            len = 3;
            cp = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
        } else if (c >= 0xC0) {
            len = 2;
            cp = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F);
        }
        if (c == 0xED && i + 2 < n && s[i + 1] >= 0xA0 && s[i + 1] <= 0xBF) {
            units += 1;
            i += 3;
            continue;
        }
        units += (cp >= 0x10000) ? 2 : 1;
        i += len;
    }
    return units;
}

U8 utf8_is_wtf8_surrogate(const U8* s, U64 i, U64 n) {
    return i + 2 < n && s[i] == 0xED && s[i + 1] >= 0xA0 && s[i + 1] <= 0xBF && (s[i + 2] & 0xC0) == 0x80;
}

U32 utf8_unit_width(const U8* s, U64 i, U64 n) {
    if (i >= n) return 0;
    U32 len = utf8_seq_len(s[i]);
    if (i + len > n) len = 1;
    if (utf8_is_wtf8_surrogate(s, i, n)) return 1;
    return len == 4 ? 2 : 1;
}

U64 utf8_units(const U8* s, U64 n) {
    (void)s;
    (void)n;
    __builtin_trap();
    return 0;
}

U64 utf32_units(const U8* s, U64 n) {
    (void)s;
    (void)n;
    __builtin_trap();
    return 0;
}

U64 encoding_units(Encoding encoding, const U8* s, U64 n) {
    if (encoding == Encoding::Utf16) return utf16_units(s, n);
    if (encoding == Encoding::Utf8) return utf8_units(s, n);
    return utf32_units(s, n);
}

U64 utf16_to_byte(const U8* s, U64 n, U64 units) {
    U64 i = 0;
    U64 ascii_cap = units < n ? units : n;
    i = ascii_prefix(s, ascii_cap, 0);
    U64 seen = i;
    while (i < n && seen < units) {
        U8 c = s[i];
        U32 len = 1;
        U32 cp = c;
        if (c >= 0xF0) {
            len = 4;
            cp = ((c & 0x07) << 18) | ((s[i + 1] & 0x3F) << 12) | ((s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F);
        } else if (c >= 0xE0) {
            len = 3;
            cp = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
        } else if (c >= 0xC0) {
            len = 2;
            cp = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F);
        }
        U32 add = 1;
        if (utf8_is_wtf8_surrogate(s, i, n)) len = 3;
        else if (cp >= 0x10000) add = 2;
        if (seen + add > units) return i;
        seen += add;
        i += len;
    }
    return i;
}

static U32 read_cp(const U8* s, U64 i, U64 n, U32* len) {
    U8 c = s[i];
    if (utf8_is_wtf8_surrogate(s, i, n)) {
        *len = 3;
        return 0xD800 + (((s[i + 1] & 0x3F) - 0x20) << 6) + (s[i + 2] & 0x3F);
    }
    *len = utf8_seq_len(c);
    if (i + *len > n) {
        *len = 1;
        return c;
    }
    if (*len == 1) return c;
    if (*len == 2) return ((c & 0x1F) << 6) | (s[i + 1] & 0x3F);
    if (*len == 3) return ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
    return ((c & 0x07) << 18) | ((s[i + 1] & 0x3F) << 12) | ((s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F);
}

static U64 write_unit(U32 unit, U8* out, U64 cap, U64 o) {
    if (unit < 0x80) {
        if (o + 1 > cap) return o;
        out[o++] = (U8)unit;
    } else if (unit < 0x800) {
        if (o + 2 > cap) return o;
        out[o++] = (U8)(0xC0 | (unit >> 6));
        out[o++] = (U8)(0x80 | (unit & 0x3F));
    } else if (unit >= 0xD800 && unit <= 0xDFFF) {
        if (o + 3 > cap) return o;
        out[o++] = 0xED;
        out[o++] = (U8)(0x80 | ((unit >> 6) & 0x3F));
        out[o++] = (U8)(0x80 | (unit & 0x3F));
    } else {
        if (o + 3 > cap) return o;
        out[o++] = (U8)(0xE0 | (unit >> 12));
        out[o++] = (U8)(0x80 | ((unit >> 6) & 0x3F));
        out[o++] = (U8)(0x80 | (unit & 0x3F));
    }
    return o;
}

static U64 append_units_range(const U8* s, U64 n, U64 start_unit, U64 end_unit, U8* out, U64 cap, U64 o) {
    U64 seen = 0;
    U64 i = 0;
    while (i < n && seen < end_unit) {
        U32 len = 1;
        U32 cp = read_cp(s, i, n, &len);
        if (cp >= 0x10000) {
            U32 hi = 0xD800 + ((cp - 0x10000) >> 10);
            U32 lo = 0xDC00 + ((cp - 0x10000) & 0x3FF);
            if (seen >= start_unit && seen < end_unit) o = write_unit(hi, out, cap, o);
            seen++;
            if (seen >= start_unit && seen < end_unit) o = write_unit(lo, out, cap, o);
            seen++;
        } else {
            if (seen >= start_unit && seen < end_unit) o = write_unit(cp, out, cap, o);
            seen++;
        }
        i += len;
    }
    return o;
}

U64 utf16_encode_wtf8(const U8* s, U64 n, U64 start_unit, U64 end_unit, U8* out, U64 cap) {
    return append_units_range(s, n, start_unit, end_unit, out, cap, 0);
}

U64 utf16_replace_wtf8(const U8* s, U64 n, U64 start_unit, U64 end_unit, const U8* ins, U64 ins_n, U8* out, U64 cap) {
    U64 o = append_units_range(s, n, 0, start_unit, out, cap, 0);
    for (U64 i = 0; i < ins_n && o < cap; i++) out[o++] = ins[i];
    U64 total = utf16_units(s, n);
    return append_units_range(s, n, end_unit, total, out, cap, o);
}

}
