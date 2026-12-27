#pragma once

#include "textdoc/arena.hpp"
#include "textdoc/types.hpp"

namespace textdoc {

enum class JsonKind : U8 { Null, Bool, Number, String, Array, Object };

struct JsonValue;

struct JsonMember {
    const char* key;
    JsonValue* value;
};

struct JsonValue {
    JsonKind kind;
    bool b;
    I64 num;
    const char* str;
    U32 str_len;
    JsonValue** items;
    U32 item_count;
    JsonMember* members;
    U32 member_count;
};

JsonValue* json_parse(Arena* arena, const U8* text, U64 n);
JsonValue* json_get(JsonValue* obj, const char* key);
const char* json_str(JsonValue* obj, const char* key, const char* fallback);
U32 json_str_len(JsonValue* obj, const char* key);
I64 json_i64(JsonValue* obj, const char* key, I64 fallback);
bool json_has(JsonValue* obj, const char* key);

}
