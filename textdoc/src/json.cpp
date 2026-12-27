#include "textdoc/json.hpp"

#include <string.h>

namespace textdoc {

struct Parser {
    Arena* arena;
    const U8* s;
    U64 n;
    U64 i;
};

static void skip(Parser* p) {
    while (p->i < p->n && (p->s[p->i] == ' ' || p->s[p->i] == '\n' || p->s[p->i] == '\r' || p->s[p->i] == '\t')) p->i++;
}

static JsonValue* make(Parser* p, JsonKind kind) {
    JsonValue* v = (JsonValue*)arena_alloc(p->arena, sizeof(JsonValue), 8);
    memset(v, 0, sizeof(JsonValue));
    v->kind = kind;
    return v;
}

static JsonValue* parse_value(Parser* p);

static U32 hex_value(U8 h) {
    if (h >= '0' && h <= '9') return h - '0';
    if (h >= 'a' && h <= 'f') return h - 'a' + 10;
    if (h >= 'A' && h <= 'F') return h - 'A' + 10;
    return 0;
}

static U8 is_hex4(const U8* s, U64 n, U64 i) {
    if (i + 4 > n) return 0;
    for (U32 k = 0; k < 4; k++) {
        U8 h = s[i + k];
        U8 hex = (h >= '0' && h <= '9') || (h >= 'a' && h <= 'f') || (h >= 'A' && h <= 'F');
        if (!hex) return 0;
    }
    return 1;
}

static U32 read_hex4(const U8* s, U64 i) {
    U32 cp = 0;
    for (U32 k = 0; k < 4; k++) cp = (cp << 4) | hex_value(s[i + k]);
    return cp;
}

static U8 raw_wtf8_surrogate(const U8* s, U64 n, U64 i) {
    if (i + 2 >= n || s[i] != 0xED) return 0;
    if ((s[i + 1] & 0xC0) != 0x80 || (s[i + 2] & 0xC0) != 0x80) return 0;
    U32 cp = ((s[i] & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
    return cp >= 0xD800 && cp <= 0xDFFF;
}

static void emit_utf8(char* out, U32* o, U32 cp) {
    if (cp < 0x80) out[(*o)++] = (char)cp;
    else if (cp < 0x800) {
        out[(*o)++] = (char)(0xC0 | (cp >> 6));
        out[(*o)++] = (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out[(*o)++] = (char)(0xE0 | (cp >> 12));
        out[(*o)++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[(*o)++] = (char)(0x80 | (cp & 0x3F));
    } else {
        out[(*o)++] = (char)(0xF0 | (cp >> 18));
        out[(*o)++] = (char)(0x80 | ((cp >> 12) & 0x3F));
        out[(*o)++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[(*o)++] = (char)(0x80 | (cp & 0x3F));
    }
}

static void emit_replacement(char* out, U32* o) {
    out[(*o)++] = (char)0xEF;
    out[(*o)++] = (char)0xBF;
    out[(*o)++] = (char)0xBD;
}

static U64 string_decoded_cap(Parser* p) {
    U64 i = p->i;
    U64 n = 0;
    while (i < p->n && p->s[i] != '"') {
        if (p->s[i] == '\\' && i + 1 < p->n) {
            if (p->s[i + 1] == 'u') {
                n += 4;
                i += 6;
            } else {
                n += 1;
                i += 2;
            }
        } else if (raw_wtf8_surrogate(p->s, p->n, i)) {
            n += 9;
            i += 3;
        } else {
            n += 1;
            i += 1;
        }
    }
    return n + 1;
}

static JsonValue* parse_string(Parser* p) {
    p->i++;
    char* out = (char*)arena_alloc(p->arena, string_decoded_cap(p), 1);
    U32 o = 0;
    while (p->i < p->n && p->s[p->i] != '"') {
        U8 c = p->s[p->i++];
        if (c == '\\' && p->i < p->n) {
            U8 e = p->s[p->i++];
            if (e == 'n') c = '\n';
            else if (e == 'r') c = '\r';
            else if (e == 't') c = '\t';
            else if (e == '"') c = '"';
            else if (e == '\\') c = '\\';
            else if (e == '/') c = '/';
            else if (e == 'u' && is_hex4(p->s, p->n, p->i)) {
                U32 cp = read_hex4(p->s, p->i);
                p->i += 4;
                if (cp >= 0xD800 && cp <= 0xDBFF && p->i + 6 <= p->n && p->s[p->i] == '\\' && p->s[p->i + 1] == 'u' && is_hex4(p->s, p->n, p->i + 2)) {
                    U32 lo = read_hex4(p->s, p->i + 2);
                    if (lo >= 0xDC00 && lo <= 0xDFFF) {
                        p->i += 6;
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                }
                emit_utf8(out, &o, cp);
                continue;
            } else c = e;
        }
        if (raw_wtf8_surrogate(p->s, p->n, p->i - 1)) {
            emit_replacement(out, &o);
            emit_replacement(out, &o);
            emit_replacement(out, &o);
            p->i += 2;
            continue;
        }
        out[o++] = (char)c;
    }
    if (p->i < p->n && p->s[p->i] == '"') p->i++;
    out[o] = 0;
    JsonValue* v = make(p, JsonKind::String);
    v->str = out;
    v->str_len = o;
    return v;
}

static JsonValue* parse_number(Parser* p) {
    I64 sign = 1;
    if (p->s[p->i] == '-') {
        sign = -1;
        p->i++;
    }
    I64 n = 0;
    while (p->i < p->n && p->s[p->i] >= '0' && p->s[p->i] <= '9') {
        n = n * 10 + (p->s[p->i] - '0');
        p->i++;
    }
    if (p->i < p->n && p->s[p->i] == '.') {
        p->i++;
        while (p->i < p->n && p->s[p->i] >= '0' && p->s[p->i] <= '9') p->i++;
    }
    if (p->i < p->n && (p->s[p->i] == 'e' || p->s[p->i] == 'E')) {
        p->i++;
        if (p->i < p->n && (p->s[p->i] == '+' || p->s[p->i] == '-')) p->i++;
        while (p->i < p->n && p->s[p->i] >= '0' && p->s[p->i] <= '9') p->i++;
    }
    JsonValue* v = make(p, JsonKind::Number);
    v->num = sign * n;
    return v;
}

static JsonValue* parse_array(Parser* p) {
    p->i++;
    JsonValue* v = make(p, JsonKind::Array);
    U32 cap = 16;
    U32 count = 0;
    JsonValue** tmp = (JsonValue**)arena_alloc(p->arena, sizeof(JsonValue*) * cap, 8);
    skip(p);
    if (p->i < p->n && p->s[p->i] == ']') {
        p->i++;
        v->items = tmp;
        v->item_count = 0;
        return v;
    }
    while (p->i < p->n) {
        if (count == cap) {
            U32 next_cap = cap * 2;
            JsonValue** next = (JsonValue**)arena_alloc(p->arena, sizeof(JsonValue*) * next_cap, 8);
            memcpy(next, tmp, sizeof(JsonValue*) * count);
            tmp = next;
            cap = next_cap;
        }
        tmp[count++] = parse_value(p);
        skip(p);
        if (p->i < p->n && p->s[p->i] == ',') {
            p->i++;
            skip(p);
            continue;
        }
        if (p->i < p->n && p->s[p->i] == ']') {
            p->i++;
            break;
        }
        break;
    }
    v->items = tmp;
    v->item_count = count;
    return v;
}

static JsonValue* parse_object(Parser* p) {
    p->i++;
    JsonValue* v = make(p, JsonKind::Object);
    JsonMember tmp[64];
    U32 count = 0;
    skip(p);
    if (p->i < p->n && p->s[p->i] == '}') {
        p->i++;
        return v;
    }
    while (p->i < p->n) {
        skip(p);
        JsonValue* key = parse_string(p);
        skip(p);
        if (p->i < p->n && p->s[p->i] == ':') p->i++;
        skip(p);
        tmp[count].key = key->str;
        tmp[count].value = parse_value(p);
        count++;
        skip(p);
        if (p->i < p->n && p->s[p->i] == ',') {
            p->i++;
            continue;
        }
        if (p->i < p->n && p->s[p->i] == '}') {
            p->i++;
            break;
        }
        break;
    }
    v->members = (JsonMember*)arena_alloc(p->arena, sizeof(JsonMember) * (count ? count : 1), 8);
    v->member_count = count;
    for (U32 i = 0; i < count; i++) v->members[i] = tmp[i];
    return v;
}

static JsonValue* parse_value(Parser* p) {
    skip(p);
    if (p->i >= p->n) return make(p, JsonKind::Null);
    U8 c = p->s[p->i];
    if (c == '"') return parse_string(p);
    if (c == '{') return parse_object(p);
    if (c == '[') return parse_array(p);
    if (c == '-' || (c >= '0' && c <= '9')) return parse_number(p);
    if (c == 't') {
        p->i += 4;
        JsonValue* v = make(p, JsonKind::Bool);
        v->b = true;
        return v;
    }
    if (c == 'f') {
        p->i += 5;
        JsonValue* v = make(p, JsonKind::Bool);
        v->b = false;
        return v;
    }
    p->i += 4;
    return make(p, JsonKind::Null);
}

JsonValue* json_parse(Arena* arena, const U8* text, U64 n) {
    Parser p{arena, text, n, 0};
    return parse_value(&p);
}

JsonValue* json_get(JsonValue* obj, const char* key) {
    if (!obj || obj->kind != JsonKind::Object) return nullptr;
    for (U32 i = 0; i < obj->member_count; i++) {
        if (strcmp(obj->members[i].key, key) == 0) return obj->members[i].value;
    }
    return nullptr;
}

const char* json_str(JsonValue* obj, const char* key, const char* fallback) {
    JsonValue* v = json_get(obj, key);
    if (!v || v->kind != JsonKind::String) return fallback;
    return v->str;
}

U32 json_str_len(JsonValue* obj, const char* key) {
    JsonValue* v = json_get(obj, key);
    if (!v || v->kind != JsonKind::String) return 0;
    return v->str_len;
}

I64 json_i64(JsonValue* obj, const char* key, I64 fallback) {
    JsonValue* v = json_get(obj, key);
    if (!v || v->kind != JsonKind::Number) return fallback;
    return v->num;
}

bool json_has(JsonValue* obj, const char* key) {
    return json_get(obj, key) != nullptr;
}

}
