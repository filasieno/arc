#include "piecetable3/document.hpp"
#include "piecetable3/messages.hpp"
#include "piecetable3/text_document_system.hpp"
#include "text_doc.hpp"

#include "ecs/arena.hpp"

#include <unistd.h>

using namespace piecetable3;

static bool streq(const char* a, const char* b);

struct Json {
    const char* s;
    U32 n;
    U32 i;
};

static void skip(Json* j) {
    while (j->i < j->n && (j->s[j->i] == ' ' || j->s[j->i] == '\n' || j->s[j->i] == '\r' || j->s[j->i] == '\t')) j->i += 1u;
}

static bool eat(Json* j, char c) {
    skip(j);
    if (j->i < j->n && j->s[j->i] == c) {
        j->i += 1u;
        return true;
    }
    return false;
}

static void put_byte(char* out, U32 cap, U32* n, U8 c) {
    if (out != nullptr && cap != 0 && *n + 1u < cap) out[*n] = (char)c;
    *n += 1u;
}

static int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static bool parse_u16(Json* j, U32* out) {
    if (j->i + 4u > j->n) return false;
    U32 v = 0;
    for (U32 k = 0; k < 4u; k++) {
        int d = hex_digit(j->s[j->i + k]);
        if (d < 0) return false;
        v = (v << 4) | (U32)d;
    }
    j->i += 4u;
    *out = v;
    return true;
}

static void put_utf8_cp(char* out, U32 cap, U32* n, U32 cp) {
    if (cp < 0x80u) {
        put_byte(out, cap, n, (U8)cp);
        return;
    }
    if (cp < 0x800u) {
        put_byte(out, cap, n, (U8)(0xC0u | (cp >> 6)));
        put_byte(out, cap, n, (U8)(0x80u | (cp & 0x3Fu)));
        return;
    }
    if (cp < 0x10000u) {
        put_byte(out, cap, n, (U8)(0xE0u | (cp >> 12)));
        put_byte(out, cap, n, (U8)(0x80u | ((cp >> 6) & 0x3Fu)));
        put_byte(out, cap, n, (U8)(0x80u | (cp & 0x3Fu)));
        return;
    }
    put_byte(out, cap, n, (U8)(0xF0u | (cp >> 18)));
    put_byte(out, cap, n, (U8)(0x80u | ((cp >> 12) & 0x3Fu)));
    put_byte(out, cap, n, (U8)(0x80u | ((cp >> 6) & 0x3Fu)));
    put_byte(out, cap, n, (U8)(0x80u | (cp & 0x3Fu)));
}

static void put_wtf8_unit(char* out, U32 cap, U32* n, U32 unit) {
    put_byte(out, cap, n, 0xEDu);
    put_byte(out, cap, n, (U8)(0x80u | ((unit >> 6) & 0x3Fu)));
    put_byte(out, cap, n, (U8)(0x80u | (unit & 0x3Fu)));
}

static bool parse_string(Json* j, char* out, U32 cap, U32* len) {
    skip(j);
    if (j->i >= j->n || j->s[j->i] != '"') return false;
    j->i += 1u;
    U32 n = 0;
    while (j->i < j->n && j->s[j->i] != '"') {
        char c = j->s[j->i++];
        if (c != '\\' || j->i >= j->n) {
            put_byte(out, cap, &n, (U8)c);
            continue;
        }
        char e = j->s[j->i++];
        if (e == 'n') put_byte(out, cap, &n, (U8)'\n');
        else if (e == 'r') put_byte(out, cap, &n, (U8)'\r');
        else if (e == 't') put_byte(out, cap, &n, (U8)'\t');
        else if (e == 'b') put_byte(out, cap, &n, 0x08u);
        else if (e == 'f') put_byte(out, cap, &n, 0x0Cu);
        else if (e == 'u') {
            U32 unit = 0;
            if (!parse_u16(j, &unit)) put_byte(out, cap, &n, (U8)'u');
            else if (unit >= 0xD800u && unit <= 0xDBFFu && j->i + 6u <= j->n && j->s[j->i] == '\\' && j->s[j->i + 1u] == 'u') {
                U32 save = j->i;
                j->i += 2u;
                U32 low = 0;
                if (parse_u16(j, &low) && low >= 0xDC00u && low <= 0xDFFFu) {
                    U32 cp = 0x10000u + ((unit - 0xD800u) << 10) + (low - 0xDC00u);
                    put_utf8_cp(out, cap, &n, cp);
                } else {
                    j->i = save;
                    put_wtf8_unit(out, cap, &n, unit);
                }
            } else if (unit >= 0xD800u && unit <= 0xDFFFu) {
                put_wtf8_unit(out, cap, &n, unit);
            } else {
                put_utf8_cp(out, cap, &n, unit);
            }
        } else {
            put_byte(out, cap, &n, (U8)e);
        }
    }
    if (j->i >= j->n || j->s[j->i] != '"') return false;
    j->i += 1u;
    if (len != nullptr) *len = n < cap ? n : (cap == 0 ? 0 : cap - 1u);
    if (cap != 0) out[n < cap ? n : cap - 1u] = 0;
    return true;
}

static I64 parse_i64(Json* j) {
    skip(j);
    I64 sign = 1;
    if (j->i < j->n && j->s[j->i] == '-') {
        sign = -1;
        j->i += 1u;
    }
    I64 v = 0;
    while (j->i < j->n && j->s[j->i] >= '0' && j->s[j->i] <= '9') {
        v = v * 10 + (j->s[j->i] - '0');
        j->i += 1u;
    }
    return sign * v;
}

static bool skip_value(Json* j);

static bool skip_object(Json* j) {
    if (!eat(j, '{')) return false;
    skip(j);
    if (eat(j, '}')) return true;
    for (;;) {
        char key[64];
        if (!parse_string(j, key, 64, nullptr) || !eat(j, ':') || !skip_value(j)) return false;
        if (eat(j, '}')) return true;
        if (!eat(j, ',')) return false;
    }
}

static bool skip_array(Json* j) {
    if (!eat(j, '[')) return false;
    skip(j);
    if (eat(j, ']')) return true;
    for (;;) {
        if (!skip_value(j)) return false;
        if (eat(j, ']')) return true;
        if (!eat(j, ',')) return false;
    }
}

static bool skip_value(Json* j) {
    skip(j);
    if (j->i >= j->n) return false;
    char c = j->s[j->i];
    if (c == '"') {
        char tmp[8];
        U32 len = 0;
        U32 save = j->i;
        if (!parse_string(j, tmp, 8, &len)) {
            j->i = save;
            j->i += 1u;
            while (j->i < j->n && j->s[j->i] != '"') {
                if (j->s[j->i] == '\\') j->i += 1u;
                j->i += 1u;
            }
            if (j->i < j->n) j->i += 1u;
        }
        return true;
    }
    if (c == '{') return skip_object(j);
    if (c == '[') return skip_array(j);
    if (c == 't') {
        j->i += 4u;
        return true;
    }
    if (c == 'f') {
        j->i += 5u;
        return true;
    }
    if (c == 'n') {
        j->i += 4u;
        return true;
    }
    parse_i64(j);
    return true;
}

struct Req {
    char op[32];
    I64 id;
    I64 version;
    I64 offset;
    I64 line;
    I64 character;
    I64 declared;
    char text[16384];
    U32 text_len;
    U8 has_text;
    U8 has_range;
    U8 has_version;
    U8 has_changes;
    U32 changes_at;
    TextRange range;
    TextDocumentContentChangeEvent changes[1];
    char change_text[1][4096];
    U32 change_count;
};

static bool parse_pos_range(Json* j, TextRange* range) {
    if (!eat(j, '{')) return false;
    for (;;) {
        char key[32];
        if (!parse_string(j, key, 32, nullptr) || !eat(j, ':')) return false;
        if (key[0] == 's') {
            if (!eat(j, '{')) return false;
            for (;;) {
                char pk[32];
                if (!parse_string(j, pk, 32, nullptr) || !eat(j, ':')) return false;
                I64 v = parse_i64(j);
                if (pk[0] == 'l') range->start_line = v;
                else range->start_char = v;
                if (eat(j, '}')) break;
                if (!eat(j, ',')) return false;
            }
        } else if (key[0] == 'e') {
            if (!eat(j, '{')) return false;
            for (;;) {
                char pk[32];
                if (!parse_string(j, pk, 32, nullptr) || !eat(j, ':')) return false;
                I64 v = parse_i64(j);
                if (pk[0] == 'l') range->end_line = v;
                else range->end_char = v;
                if (eat(j, '}')) break;
                if (!eat(j, ',')) return false;
            }
        } else if (!skip_value(j)) {
            return false;
        }
        if (eat(j, '}')) return true;
        if (!eat(j, ',')) return false;
    }
}

static bool parse_change(Json* j, Req* req, U32 idx) {
    if (!eat(j, '{')) return false;
    req->changes[idx].has_range = 0;
    req->changes[idx].has_range_length = 0;
    req->changes[idx].range_length = 0;
    req->changes[idx].bytes = 0;
    req->changes[idx].text = (const U8*)req->change_text[idx];
    for (;;) {
        char key[32];
        if (!parse_string(j, key, 32, nullptr) || !eat(j, ':')) return false;
        if (streq(key, "text")) {
            U32 len = 0;
            parse_string(j, req->change_text[idx], 4096, &len);
            req->changes[idx].bytes = len;
        } else if (streq(key, "range")) {
            req->changes[idx].has_range = 1;
            parse_pos_range(j, &req->changes[idx].range);
        } else if (streq(key, "rangeLength")) {
            req->changes[idx].has_range_length = 1;
            req->changes[idx].range_length = parse_i64(j);
        } else if (!skip_value(j)) {
            return false;
        }
        if (eat(j, '}')) return true;
        if (!eat(j, ',')) return false;
    }
}

static bool parse_req(const char* body, U32 n, Req* req) {
    Json j{body, n, 0};
    req->op[0] = 0;
    req->id = 1;
    req->version = 0;
    req->has_text = 0;
    req->has_range = 0;
    req->has_version = 0;
    req->has_changes = 0;
    req->changes_at = 0;
    req->change_count = 0;
    req->text_len = 0;
    req->declared = -1;
    if (!eat(&j, '{')) return false;
    for (;;) {
        char key[32];
        if (!parse_string(&j, key, 32, nullptr) || !eat(&j, ':')) return false;
        if (streq(key, "op")) parse_string(&j, req->op, 32, nullptr);
        else if (streq(key, "id")) req->id = parse_i64(&j);
        else if (streq(key, "version")) {
            req->version = parse_i64(&j);
            req->has_version = 1;
        }
        else if (streq(key, "offset")) req->offset = parse_i64(&j);
        else if (streq(key, "line")) req->line = parse_i64(&j);
        else if (streq(key, "character")) req->character = parse_i64(&j);
        else if (streq(key, "declaredSize")) req->declared = parse_i64(&j);
        else if (streq(key, "text")) {
            parse_string(&j, req->text, 16384, &req->text_len);
            req->has_text = 1;
        } else if (streq(key, "range")) {
            req->has_range = 1;
            parse_pos_range(&j, &req->range);
        } else if (streq(key, "changes")) {
            req->has_changes = 1;
            req->changes_at = j.i;
            if (!skip_value(&j)) return false;
        } else if (!skip_value(&j)) {
            return false;
        }
        skip(&j);
        if (eat(&j, '}')) return true;
        if (!eat(&j, ',')) return false;
    }
}

static bool apply_changes(ArcState* state, TextDocId id, U32 version, const char* body, U32 n, const Req* req) {
    if (!req->has_changes) {
        DidChangeTextDocumentParams params{};
        params.text_document.id = id;
        params.text_document.version = version;
        params.change_count = 0;
        return text_system_did_change(state, params);
    }
    Json j{body, n, req->changes_at};
    if (!eat(&j, '[')) return false;
    skip(&j);
    if (eat(&j, ']')) {
        DidChangeTextDocumentParams params{};
        params.text_document.id = id;
        params.text_document.version = version;
        params.change_count = 0;
        return text_system_did_change(state, params);
    }
    Req one{};
    for (;;) {
        if (!parse_change(&j, &one, 0)) return false;
        DidChangeTextDocumentParams params{};
        params.text_document.id = id;
        params.text_document.version = version;
        params.changes = &one.changes[0];
        params.change_count = 1;
        if (!text_system_did_change(state, params)) return false;
        if (eat(&j, ']')) return true;
        if (!eat(&j, ',')) return false;
    }
}

static bool streq(const char* a, const char* b) {
    U32 i = 0;
    while (a[i] != 0 && b[i] != 0 && a[i] == b[i]) i += 1u;
    return a[i] == 0 && b[i] == 0;
}

static bool read_exact(int fd, U8* out, U32 n) {
    U32 got = 0;
    while (got < n) {
        ssize_t r = read(fd, out + got, n - got);
        if (r <= 0) return false;
        got += (U32)r;
    }
    return true;
}

static bool write_exact(int fd, const U8* in, U32 n) {
    U32 sent = 0;
    while (sent < n) {
        ssize_t w = write(fd, in + sent, n - sent);
        if (w <= 0) return false;
        sent += (U32)w;
    }
    return true;
}

static void append_char(char* out, U32* n, char c) { out[(*n)++] = c; }

static void append_str(char* out, U32* n, const char* s) {
    while (*s) out[(*n)++] = *s++;
}

static void append_i64(char* out, U32* n, I64 v) {
    char buf[32];
    int i = 0;
    if (v < 0) {
        append_char(out, n, '-');
        v = -v;
    }
    if (v == 0) buf[i++] = '0';
    while (v > 0) {
        buf[i++] = (char)('0' + (v % 10));
        v /= 10;
    }
    while (i > 0) append_char(out, n, buf[--i]);
}

static void append_json_u16(char* out, U32* n, U32 unit) {
    const char* digits = "0123456789abcdef";
    append_str(out, n, "\\u");
    append_char(out, n, digits[(unit >> 12) & 0xF]);
    append_char(out, n, digits[(unit >> 8) & 0xF]);
    append_char(out, n, digits[(unit >> 4) & 0xF]);
    append_char(out, n, digits[unit & 0xF]);
}

static void append_json_string(char* out, U32* n, const U8* s, U32 len) {
    append_char(out, n, '"');
    for (U32 i = 0; i < len; i++) {
        U8 c = s[i];
        if (c == 0xEDu && i + 2u < len && s[i + 1u] >= 0xA0u && s[i + 1u] <= 0xBFu && (s[i + 2u] & 0xC0u) == 0x80u) {
            U32 unit = 0xD800u + (((s[i + 1u] & 0x3Fu) - 0x20u) << 6) + (s[i + 2u] & 0x3Fu);
            append_json_u16(out, n, unit);
            i += 2u;
        } else if (c == '"' || c == '\\') {
            append_char(out, n, '\\');
            append_char(out, n, (char)c);
        } else if (c == '\n') append_str(out, n, "\\n");
        else if (c == '\r') append_str(out, n, "\\r");
        else if (c == '\t') append_str(out, n, "\\t");
        else if (c == 0x08u) append_str(out, n, "\\b");
        else if (c == 0x0Cu) append_str(out, n, "\\f");
        else if (c < 0x20) {
            append_json_u16(out, n, c);
        } else append_char(out, n, (char)c);
    }
    append_char(out, n, '"');
}

int main() {
    ArcState* state = arc_state_create();
    if (state == nullptr) return 1;
    TextDocId ids[64];
    for (U32 i = 0; i < 64u; i++) ids[i] = text_doc_none();
    U8 header[4];
    char body[65536];
    char out[65536];
    for (;;) {
        if (!read_exact(STDIN_FILENO, header, 4)) break;
        U32 len = (U32)header[0] | ((U32)header[1] << 8) | ((U32)header[2] << 16) | ((U32)header[3] << 24);
        if (len >= sizeof(body) || !read_exact(STDIN_FILENO, (U8*)body, len)) break;
        body[len] = 0;
        Req req{};
        parse_req(body, len, &req);
        U32 n = 0;
        U32 slot = req.id >= 0 && req.id < 64 ? (U32)req.id : 1u;
        auto fail = [&](const char* err) {
            n = 0;
            append_str(out, &n, "{\"ok\":false,\"error\":\"");
            append_str(out, &n, err);
            append_str(out, &n, "\"}");
        };
        if (streq(req.op, "create") || streq(req.op, "didOpen")) {
            if (req.declared > 4ll * 1024 * 1024 * 1024) fail("too_large");
            else {
                if (!text_doc_is_none(ids[slot])) text_system_close(state, ids[slot]);
                DidOpenTextDocumentParams params{};
                params.text_document.version = (U32)req.version;
                params.text_document.text = (const U8*)req.text;
                params.text_document.bytes = req.has_text ? req.text_len : 0;
                ids[slot] = text_system_did_open(state, params);
                if (text_doc_is_none(ids[slot])) fail("too_many_lines");
                else {
                    append_str(out, &n, "{\"ok\":true,\"version\":");
                    append_i64(out, &n, text_system_lsp_version(state, ids[slot]));
                    append_str(out, &n, ",\"lineCount\":");
                    append_i64(out, &n, text_system_line_count(state, ids[slot]));
                    append_char(out, &n, '}');
                }
            }
        } else if (streq(req.op, "didClose")) {
            DidCloseTextDocumentParams params{};
            params.text_document.id = ids[slot];
            if (!text_doc_is_none(ids[slot])) text_system_did_close(state, params);
            ids[slot] = text_doc_none();
            append_str(out, &n, "{\"ok\":true}");
        } else if (text_doc_is_none(ids[slot])) {
            fail("missing");
        } else if (streq(req.op, "update") || streq(req.op, "didChange")) {
            U32 version = req.has_version ? (U32)req.version : text_system_lsp_version(state, ids[slot]);
            if (!apply_changes(state, ids[slot], version, body, len, &req)) {
                fail("change_failed");
            } else {
                U8 text[16384];
                U64 tn = text_system_get_text(state, ids[slot], text, sizeof(text));
                append_str(out, &n, "{\"ok\":true,\"version\":");
                append_i64(out, &n, text_system_lsp_version(state, ids[slot]));
                append_str(out, &n, ",\"lineCount\":");
                append_i64(out, &n, text_system_line_count(state, ids[slot]));
                append_str(out, &n, ",\"text\":");
                append_json_string(out, &n, text, (U32)tn);
                append_char(out, &n, '}');
            }
        } else if (streq(req.op, "getText")) {
            U8 text[16384];
            U64 tn = req.has_range ? text_system_get_range(state, ids[slot], req.range, text, sizeof(text)) : text_system_get_text(state, ids[slot], text, sizeof(text));
            append_str(out, &n, "{\"ok\":true,\"text\":");
            append_json_string(out, &n, text, (U32)tn);
            append_char(out, &n, '}');
        } else if (streq(req.op, "positionAt")) {
            TextPos p = text_system_position_at(state, ids[slot], req.offset);
            append_str(out, &n, "{\"ok\":true,\"line\":");
            append_i64(out, &n, p.line);
            append_str(out, &n, ",\"character\":");
            append_i64(out, &n, p.character);
            append_char(out, &n, '}');
        } else if (streq(req.op, "offsetAt")) {
            append_str(out, &n, "{\"ok\":true,\"offset\":");
            append_i64(out, &n, text_system_offset_at(state, ids[slot], TextPos{req.line, req.character}));
            append_char(out, &n, '}');
        } else if (streq(req.op, "lineCount")) {
            append_str(out, &n, "{\"ok\":true,\"lineCount\":");
            append_i64(out, &n, text_system_line_count(state, ids[slot]));
            append_char(out, &n, '}');
        } else if (streq(req.op, "getLineRange")) {
            TextRange r = text_system_line_range(state, ids[slot], req.line);
            append_str(out, &n, "{\"ok\":true,\"start\":{\"line\":");
            append_i64(out, &n, r.start_line);
            append_str(out, &n, ",\"character\":");
            append_i64(out, &n, r.start_char);
            append_str(out, &n, "},\"end\":{\"line\":");
            append_i64(out, &n, r.end_line);
            append_str(out, &n, ",\"character\":");
            append_i64(out, &n, r.end_char);
            append_str(out, &n, "}}");
        } else if (streq(req.op, "getEOLCharacters")) {
            U8 eol[2];
            U32 en = text_system_eol(state, ids[slot], req.line, eol, 2);
            append_str(out, &n, "{\"ok\":true,\"eol\":");
            append_json_string(out, &n, eol, en);
            append_char(out, &n, '}');
        } else if (streq(req.op, "collect")) {
            text_system_collect(state);
            append_str(out, &n, "{\"ok\":true}");
        } else if (streq(req.op, "commit")) {
            text_system_commit(state, ids[slot]);
            append_str(out, &n, "{\"ok\":true}");
        } else if (streq(req.op, "didSave")) {
            DidSaveTextDocumentParams params{};
            params.text_document.id = ids[slot];
            params.has_text = req.has_text;
            params.text = (const U8*)req.text;
            params.bytes = req.has_text ? req.text_len : 0;
            text_system_did_save(state, params);
            append_str(out, &n, "{\"ok\":true}");
        } else if (streq(req.op, "willSave")) {
            WillSaveTextDocumentParams params{};
            params.text_document.id = ids[slot];
            params.reason = TextDocumentSaveManual;
            text_system_will_save(state, params);
            append_str(out, &n, "{\"ok\":true}");
        } else if (streq(req.op, "willSaveWaitUntil")) {
            WillSaveTextDocumentParams params{};
            params.text_document.id = ids[slot];
            params.reason = TextDocumentSaveManual;
            TextEdit edits[1];
            text_system_will_save_wait_until(state, params, edits, 1);
            append_str(out, &n, "{\"ok\":true,\"edits\":[]}");
        } else if (streq(req.op, "invariants")) {
            char err[80];
            err[0] = 0;
            if (!text_system_tree_check(state, ids[slot], err, 80)) fail(err[0] ? err : "invariant");
            else append_str(out, &n, "{\"ok\":true}");
        } else fail("unknown");
        U8 out_header[4];
        out_header[0] = (U8)(n);
        out_header[1] = (U8)(n >> 8);
        out_header[2] = (U8)(n >> 16);
        out_header[3] = (U8)(n >> 24);
        if (!write_exact(STDOUT_FILENO, out_header, 4) || !write_exact(STDOUT_FILENO, (U8*)out, n)) break;
    }
    arc_state_destroy(state);
    return 0;
}
