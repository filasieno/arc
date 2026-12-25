#include "pe/ir.hpp"
#include "pe/mem.hpp"
#include "pe/num.hpp"

namespace pe {

Bool type_is_uint(U8 type) noexcept {
    return type == static_cast<U8>(Type::U8) || type == static_cast<U8>(Type::U16) || type == static_cast<U8>(Type::U32) || type == static_cast<U8>(Type::U64);
}

Bool type_is_int(U8 type) noexcept {
    return type == static_cast<U8>(Type::Int) || type == static_cast<U8>(Type::I8) || type == static_cast<U8>(Type::I16) || type == static_cast<U8>(Type::I32) || type_is_uint(type);
}

Bool type_is_float(U8 type) noexcept {
    return type == static_cast<U8>(Type::F16) || type == static_cast<U8>(Type::F32) || type == static_cast<U8>(Type::F64);
}

Bool type_is_num(U8 type) noexcept { return type_is_int(type) || type_is_float(type); }

U8 type_kind(U8 type) noexcept { return type; }

const Char* type_name(U8 type) noexcept {
    if (type == static_cast<U8>(Type::Bool)) return "bool";
    if (type == static_cast<U8>(Type::Addr)) return "addr";
    if (type == static_cast<U8>(Type::I8)) return "i8";
    if (type == static_cast<U8>(Type::I16)) return "i16";
    if (type == static_cast<U8>(Type::I32)) return "i32";
    if (type == static_cast<U8>(Type::U8)) return "u8";
    if (type == static_cast<U8>(Type::U16)) return "u16";
    if (type == static_cast<U8>(Type::U32)) return "u32";
    if (type == static_cast<U8>(Type::U64)) return "u64";
    if (type == static_cast<U8>(Type::F16)) return "f16";
    if (type == static_cast<U8>(Type::F32)) return "f32";
    if (type == static_cast<U8>(Type::F64)) return "f64";
    if (type == static_cast<U8>(Type::Buffer)) return "buffer";
    return "int";
}

static U64 bits_u64(I64 v) noexcept { return static_cast<U64>(v); }

static I64 mask_signed(I64 v, U32 bits) noexcept {
    if (bits >= 64u) return v;
    U64 mask = (1ull << bits) - 1ull;
    U64 u = bits_u64(v) & mask;
    U64 sign = 1ull << (bits - 1u);
    if (u & sign) u |= ~mask;
    return static_cast<I64>(u);
}

static I64 mask_unsigned(I64 v, U32 bits) noexcept {
    if (bits >= 64u) return v;
    U64 mask = (1ull << bits) - 1ull;
    return static_cast<I64>(bits_u64(v) & mask);
}

Bool literal_fits(I64 payload, U8 literal_type, U8 want) noexcept {
    if (literal_type == want) {
        if ((want == static_cast<U8>(Type::Int) || want == static_cast<U8>(Type::I64)) && payload < 0) return false;
        return true;
    }
    if (type_is_int(literal_type) && type_is_int(want)) {
        if (want == static_cast<U8>(Type::Int) || want == static_cast<U8>(Type::I64)) return payload >= 0;
        if (want == static_cast<U8>(Type::I8)) return payload >= -128 && payload <= 127;
        if (want == static_cast<U8>(Type::I16)) return payload >= -32768 && payload <= 32767;
        if (want == static_cast<U8>(Type::I32)) return payload >= -2147483647 - 1 && payload <= 2147483647;
        if (want == static_cast<U8>(Type::U8)) return payload >= 0 && payload <= 255;
        if (want == static_cast<U8>(Type::U16)) return payload >= 0 && payload <= 65535;
        if (want == static_cast<U8>(Type::U32)) return payload >= 0 && bits_u64(payload) <= 4294967295ull;
        if (want == static_cast<U8>(Type::U64)) return true;
    }
    if (type_is_float(literal_type) && type_is_float(want)) return true;
    if (type_is_int(literal_type) && type_is_float(want)) return true;
    return false;
}

static U16 f32_to_f16(float f) noexcept {
    U32 x = 0;
    mem_copy(&x, &f, 4);
    U32 sign = (x >> 16) & 0x8000u;
    U32 exp = (x >> 23) & 0xffu;
    U32 mant = x & 0x7fffffu;
    if (exp == 255u) {
        if (mant == 0) return static_cast<U16>(sign | 0x7c00u);
        U32 nan = mant >> 13;
        if (nan == 0) nan = 1;
        return static_cast<U16>(sign | 0x7c00u | nan);
    }
    I32 half_exp = static_cast<I32>(exp) - 127 + 15;
    if (half_exp >= 31) return static_cast<U16>(sign | 0x7c00u);
    if (half_exp <= 0) {
        if (half_exp < -10) return static_cast<U16>(sign);
        mant |= 0x800000u;
        U32 shift = static_cast<U32>(14 - half_exp);
        U32 half_mant = mant >> shift;
        U32 round = mant & ((1u << shift) - 1u);
        U32 halfway = 1u << (shift - 1u);
        if (round > halfway || (round == halfway && (half_mant & 1u) != 0)) ++half_mant;
        return static_cast<U16>(sign | half_mant);
    }
    U32 half_mant = mant >> 13;
    U32 round = mant & 0x1fffu;
    if (round > 0x1000u || (round == 0x1000u && (half_mant & 1u) != 0)) {
        ++half_mant;
        if (half_mant == 0x400u) {
            half_mant = 0;
            ++half_exp;
            if (half_exp >= 31) return static_cast<U16>(sign | 0x7c00u);
        }
    }
    return static_cast<U16>(sign | (static_cast<U32>(half_exp) << 10) | half_mant);
}

static float f16_to_f32(U16 h) noexcept {
    U32 sign = (static_cast<U32>(h) & 0x8000u) << 16;
    U32 exp = (static_cast<U32>(h) >> 10) & 0x1fu;
    U32 mant = static_cast<U32>(h) & 0x3ffu;
    U32 out = 0;
    if (exp == 0) {
        if (mant == 0) out = sign;
        else {
            I32 unbiased = 1;
            while ((mant & 0x400u) == 0) {
                mant <<= 1;
                --unbiased;
            }
            mant &= 0x3ffu;
            out = sign | (static_cast<U32>(unbiased + 127 - 15) << 23) | (mant << 13);
        }
    } else if (exp == 31) out = sign | 0x7f800000u | (mant << 13);
    else out = sign | ((exp + 112u) << 23) | (mant << 13);
    float f = 0;
    mem_copy(&f, &out, 4);
    return f;
}

static float as_f32(Value v) noexcept {
    if (v.kind == static_cast<U8>(ValKind::F64)) {
        double d = 0;
        mem_copy(&d, &v.data, 8);
        return static_cast<float>(d);
    }
    if (v.kind == static_cast<U8>(ValKind::F32)) {
        float f = 0;
        U32 bits = static_cast<U32>(v.data);
        mem_copy(&f, &bits, 4);
        return f;
    }
    return f16_to_f32(static_cast<U16>(v.data));
}

static double as_f64(Value v) noexcept {
    if (v.kind == static_cast<U8>(ValKind::F64)) {
        double d = 0;
        mem_copy(&d, &v.data, 8);
        return d;
    }
    return static_cast<double>(as_f32(v));
}

static Value from_f64(double d, U8 kind) noexcept {
    Value r{};
    r.kind = kind;
    if (kind == static_cast<U8>(ValKind::F64)) {
        mem_copy(&r.data, &d, 8);
        return r;
    }
    float f = static_cast<float>(d);
    if (kind == static_cast<U8>(ValKind::F32)) {
        U32 bits = 0;
        mem_copy(&bits, &f, 4);
        r.data = static_cast<I64>(bits);
        return r;
    }
    r.data = static_cast<I64>(f32_to_f16(f));
    return r;
}

static I64 wrap_int(I64 v, U8 kind) noexcept {
    if (kind == static_cast<U8>(ValKind::I8)) return mask_signed(v, 8);
    if (kind == static_cast<U8>(ValKind::I16)) return mask_signed(v, 16);
    if (kind == static_cast<U8>(ValKind::I32)) return mask_signed(v, 32);
    if (kind == static_cast<U8>(ValKind::U8)) return mask_unsigned(v, 8);
    if (kind == static_cast<U8>(ValKind::U16)) return mask_unsigned(v, 16);
    if (kind == static_cast<U8>(ValKind::U32)) return mask_unsigned(v, 32);
    return v;
}

I64 float_bits_as(I64 f64_bits, U8 type) noexcept {
    Value v{f64_bits, static_cast<U8>(ValKind::F64)};
    return from_f64(as_f64(v), type_kind(type)).data;
}

Bool num_cast(Value in, U8 want, Value* out) noexcept {
    if (out == nullptr) return false;
    U8 kind = type_kind(want);
    if (in.kind == kind) {
        *out = in;
        return true;
    }
    if (type_is_int(in.kind) && type_is_int(kind)) {
        out->data = wrap_int(in.data, kind);
        out->kind = kind;
        return true;
    }
    if ((type_is_float(in.kind) || type_is_int(in.kind)) && type_is_float(kind)) {
        double d = 0;
        if (type_is_float(in.kind)) d = as_f64(in);
        else if (type_is_uint(in.kind)) d = static_cast<double>(bits_u64(in.data));
        else d = static_cast<double>(in.data);
        *out = from_f64(d, kind);
        return true;
    }
    return false;
}

Bool num_convert(Value in, U8 want, Value* out) noexcept {
    if (num_cast(in, want, out)) return true;
    if (out == nullptr) return false;
    U8 kind = type_kind(want);
    if (in.kind == static_cast<U8>(ValKind::Bool) && type_is_int(kind)) {
        out->data = in.data != 0 ? 1 : 0;
        out->kind = kind;
        return true;
    }
    if ((type_is_int(in.kind) || type_is_float(in.kind)) && kind == static_cast<U8>(ValKind::Bool)) {
        Bool nonzero = type_is_float(in.kind) ? as_f64(in) != 0 : in.data != 0;
        out->data = nonzero ? 1 : 0;
        out->kind = kind;
        return true;
    }
    if (type_is_float(in.kind) && type_is_int(kind)) {
        double d = as_f64(in);
        I64 converted = 0;
        if (d != d) converted = 0;
        else if (d >= 9223372036854775808.0) converted = 9223372036854775807ll;
        else if (d < -9223372036854775808.0) converted = static_cast<I64>(-9223372036854775807ll - 1);
        else converted = static_cast<I64>(d);
        if (type_is_uint(kind)) {
            if (d != d || d < 0) converted = 0;
            else if (d >= 18446744073709551616.0) converted = static_cast<I64>(~0ull);
            else converted = static_cast<I64>(static_cast<U64>(d));
        }
        out->data = wrap_int(converted, kind);
        out->kind = kind;
        return true;
    }
    if (in.kind == static_cast<U8>(ValKind::Bool) && type_is_float(kind)) {
        *out = from_f64(in.data != 0 ? 1 : 0, kind);
        return true;
    }
    return false;
}

U8 type_size(U8 type) noexcept {
    if (type == static_cast<U8>(Type::Bool) || type == static_cast<U8>(Type::I8) || type == static_cast<U8>(Type::U8)) return 1;
    if (type == static_cast<U8>(Type::I16) || type == static_cast<U8>(Type::U16) || type == static_cast<U8>(Type::F16)) return 2;
    if (type == static_cast<U8>(Type::I32) || type == static_cast<U8>(Type::U32) || type == static_cast<U8>(Type::F32)) return 4;
    return 8;
}

static U32 int_width(U8 kind) noexcept {
    if (kind == static_cast<U8>(ValKind::I8) || kind == static_cast<U8>(ValKind::U8)) return 8;
    if (kind == static_cast<U8>(ValKind::I16) || kind == static_cast<U8>(ValKind::U16)) return 16;
    if (kind == static_cast<U8>(ValKind::I32) || kind == static_cast<U8>(ValKind::U32)) return 32;
    return 64;
}

Bool num_bin_ok(Value a, Value b, U8 op) noexcept {
    if (op == static_cast<U8>(StmtOp::Div) || op == static_cast<U8>(StmtOp::Mod)) {
        if (type_is_float(a.kind)) return as_f64(b) != 0;
        return b.data != 0;
    }
    if (op == static_cast<U8>(StmtOp::Shl) || op == static_cast<U8>(StmtOp::Shr)) {
        if (b.data < 0) return false;
        return static_cast<U64>(b.data) < int_width(a.kind);
    }
    return true;
}

Value num_unary(Value a, U8 op) noexcept {
    Value r = a;
    if (op == static_cast<U8>(StmtOp::Pos)) return r;
    if (op == static_cast<U8>(StmtOp::Not)) {
        r.kind = static_cast<U8>(ValKind::Bool);
        r.data = a.data == 0 ? 1 : 0;
        return r;
    }
    if (op == static_cast<U8>(StmtOp::Neg)) {
        if (type_is_float(a.kind)) return from_f64(-as_f64(a), a.kind);
        r.data = wrap_int(static_cast<I64>(0ull - bits_u64(a.data)), a.kind);
        return r;
    }
    r.data = wrap_int(~a.data, a.kind);
    return r;
}

Value num_bin(Value a, Value b, U8 op) noexcept {
    Value r{};
    if (stmt_is_cmp(op)) {
        r.kind = static_cast<U8>(ValKind::Bool);
        Bool lt = false;
        Bool eq = false;
        Bool gt = false;
        if (type_is_float(a.kind)) {
            double x = as_f64(a);
            double y = as_f64(b);
            eq = x == y;
            lt = x < y;
            gt = x > y;
        } else if (type_is_uint(a.kind)) {
            eq = bits_u64(a.data) == bits_u64(b.data);
            lt = bits_u64(a.data) < bits_u64(b.data);
            gt = bits_u64(a.data) > bits_u64(b.data);
        } else {
            eq = a.data == b.data;
            lt = a.data < b.data;
            gt = a.data > b.data;
        }
        Bool yes = false;
        if (op == static_cast<U8>(StmtOp::Eq)) yes = eq;
        else if (op == static_cast<U8>(StmtOp::Ne)) yes = !eq;
        else if (op == static_cast<U8>(StmtOp::Lt)) yes = lt;
        else if (op == static_cast<U8>(StmtOp::Gt)) yes = gt;
        else if (op == static_cast<U8>(StmtOp::Le)) yes = lt || eq;
        else yes = gt || eq;
        r.data = yes ? 1 : 0;
        return r;
    }
    if (op == static_cast<U8>(StmtOp::LogAnd) || op == static_cast<U8>(StmtOp::LogOr)) {
        r.kind = static_cast<U8>(ValKind::Bool);
        Bool left = a.data != 0;
        Bool right = b.data != 0;
        r.data = (op == static_cast<U8>(StmtOp::LogAnd) ? (left && right) : (left || right)) ? 1 : 0;
        return r;
    }
    if (type_is_float(a.kind)) {
        double x = as_f64(a);
        double y = as_f64(b);
        double z = x + y;
        if (op == static_cast<U8>(StmtOp::Sub)) z = x - y;
        else if (op == static_cast<U8>(StmtOp::Mul)) z = x * y;
        else if (op == static_cast<U8>(StmtOp::Div)) z = x / y;
        return from_f64(z, a.kind);
    }
    if (type_is_uint(a.kind)) {
        U64 x = bits_u64(a.data);
        U64 y = bits_u64(b.data);
        U64 z = x + y;
        if (op == static_cast<U8>(StmtOp::Sub)) z = x - y;
        else if (op == static_cast<U8>(StmtOp::Mul)) z = x * y;
        else if (op == static_cast<U8>(StmtOp::Div)) z = y == 0 ? 0 : x / y;
        else if (op == static_cast<U8>(StmtOp::Mod)) z = y == 0 ? 0 : x % y;
        else if (op == static_cast<U8>(StmtOp::Shl)) z = x << y;
        else if (op == static_cast<U8>(StmtOp::Shr)) z = x >> y;
        else if (op == static_cast<U8>(StmtOp::BitAnd)) z = x & y;
        else if (op == static_cast<U8>(StmtOp::BitXor)) z = x ^ y;
        else if (op == static_cast<U8>(StmtOp::BitOr)) z = x | y;
        r.data = static_cast<I64>(z);
        r.kind = a.kind;
        if (a.kind != static_cast<U8>(ValKind::U64)) r.data = wrap_int(r.data, a.kind);
        return r;
    }
    I64 z = 0;
    if (op == static_cast<U8>(StmtOp::Add)) z = static_cast<I64>(bits_u64(a.data) + bits_u64(b.data));
    else if (op == static_cast<U8>(StmtOp::Sub)) z = static_cast<I64>(bits_u64(a.data) - bits_u64(b.data));
    else if (op == static_cast<U8>(StmtOp::Mul)) z = static_cast<I64>(bits_u64(a.data) * bits_u64(b.data));
    else if (op == static_cast<U8>(StmtOp::Div) || op == static_cast<U8>(StmtOp::Mod)) {
        I64 min_int = static_cast<I64>(-9223372036854775807ll - 1);
        if (b.data == 0) z = 0;
        else if (a.data == min_int && b.data == -1) z = op == static_cast<U8>(StmtOp::Div) ? min_int : 0;
        else if (op == static_cast<U8>(StmtOp::Div)) z = a.data / b.data;
        else z = a.data % b.data;
    }
    else if (op == static_cast<U8>(StmtOp::Shl)) z = static_cast<I64>(bits_u64(a.data) << b.data);
    else if (op == static_cast<U8>(StmtOp::Shr)) z = a.data >> b.data;
    else if (op == static_cast<U8>(StmtOp::BitAnd)) z = a.data & b.data;
    else if (op == static_cast<U8>(StmtOp::BitXor)) z = a.data ^ b.data;
    else if (op == static_cast<U8>(StmtOp::BitOr)) z = a.data | b.data;
    r.data = wrap_int(z, a.kind);
    r.kind = a.kind;
    return r;
}

} // namespace pe
