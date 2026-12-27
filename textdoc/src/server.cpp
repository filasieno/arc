#include "textdoc/json.hpp"
#include "textdoc/messages.hpp"
#include "textdoc/state.hpp"
#include "textdoc/store.hpp"
#include "textdoc/types.hpp"
#include "textdoc/utf8.hpp"

#include <liburing.h>
#include <string.h>
#include <unistd.h>

using namespace textdoc;

struct Io {
    io_uring ring;
    U8* in;
    U32 in_len;
    U32 in_cap;
    U8* out;
    U32 out_len;
    U32 out_sent;
};

static int submit_read(Io* io) {
    io_uring_sqe* sqe = io_uring_get_sqe(&io->ring);
    io_uring_prep_read(sqe, STDIN_FILENO, io->in + io->in_len, io->in_cap - io->in_len, 0);
    return io_uring_submit(&io->ring);
}

static int submit_write(Io* io) {
    io_uring_sqe* sqe = io_uring_get_sqe(&io->ring);
    io_uring_prep_write(sqe, STDOUT_FILENO, io->out + io->out_sent, io->out_len - io->out_sent, 0);
    return io_uring_submit(&io->ring);
}

static void append_char(U8* out, U32* n, char c) { out[(*n)++] = (U8)c; }

static void append_str(U8* out, U32* n, const char* s) {
    while (*s) out[(*n)++] = (U8)*s++;
}

static void append_i64(U8* out, U32* n, I64 v) {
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

static void append_json_string(U8* out, U32* n, const U8* s, U32 len) {
    append_char(out, n, '"');
    for (U32 i = 0; i < len; i++) {
        U8 c = s[i];
        if (c == '"' || c == '\\') {
            append_char(out, n, '\\');
            append_char(out, n, (char)c);
        } else if (c == '\n') {
            append_str(out, n, "\\n");
        } else if (c == '\r') {
            append_str(out, n, "\\r");
        } else if (c == '\t') {
            append_str(out, n, "\\t");
        } else if (c < 0x20) {
            char hex[7];
            hex[0] = '\\';
            hex[1] = 'u';
            const char* digits = "0123456789abcdef";
            hex[2] = '0';
            hex[3] = '0';
            hex[4] = digits[(c >> 4) & 0xF];
            hex[5] = digits[c & 0xF];
            hex[6] = 0;
            append_str(out, n, hex);
        } else if (utf8_is_wtf8_surrogate(s, i, len)) {
            U32 unit = 0xD800 + (((s[i + 1] & 0x3F) - 0x20) << 6) + (s[i + 2] & 0x3F);
            char hex[7];
            hex[0] = '\\';
            hex[1] = 'u';
            const char* digits = "0123456789abcdef";
            hex[2] = digits[(unit >> 12) & 0xF];
            hex[3] = digits[(unit >> 8) & 0xF];
            hex[4] = digits[(unit >> 4) & 0xF];
            hex[5] = digits[unit & 0xF];
            hex[6] = 0;
            append_str(out, n, hex);
            i += 2;
        } else {
            out[(*n)++] = c;
        }
    }
    append_char(out, n, '"');
}

static Position read_pos(JsonValue* obj) {
    Position p{0, 0};
    if (!obj) return p;
    p.line = json_i64(obj, "line", 0);
    p.character = json_i64(obj, "character", 0);
    return p;
}

static Range read_range(JsonValue* obj) {
    Range r{{0, 0}, {0, 0}};
    if (!obj) return r;
    r.start = read_pos(json_get(obj, "start"));
    r.end = read_pos(json_get(obj, "end"));
    return r;
}

static Encoding read_encoding(JsonValue* req) {
    const char* encoding = json_str(req, "encoding", "utf-16");
    if (strcmp(encoding, "utf-8") == 0) return Encoding::Utf8;
    if (strcmp(encoding, "utf-32") == 0) return Encoding::Utf32;
    return Encoding::Utf16;
}

static void handle(ArcState* state, Arena* scratch, JsonValue* req, U8* body, U32* body_len) {
    const char* op = json_str(req, "op", "");
    TextDocId id{(U32)json_i64(req, "id", 1)};
    U32 n = 0;
    auto fail = [&](const char* err) {
        append_str(body, &n, "{\"ok\":false,\"error\":\"");
        append_str(body, &n, err);
        append_str(body, &n, "\"}");
        *body_len = n;
    };
    if (strcmp(op, "create") == 0 || strcmp(op, "didOpen") == 0) {
        const char* text = json_str(req, "text", "");
        U64 bytes = json_has(req, "text") ? json_str_len(req, "text") : 0;
        U64 declared = (U64)json_i64(req, "declaredSize", (I64)bytes);
        Encoding enc = read_encoding(req);
        if (enc != Encoding::Utf16) {
            fail("unimplemented");
            return;
        }
        DidOpenTextDocumentParams params{};
        params.text_document.id = id;
        params.text_document.version = Version{(I32)json_i64(req, "version", 0)};
        params.text_document.encoding = enc;
        params.text_document.text = (const U8*)text;
        params.text_document.bytes = bytes;
        if (declared > kMaxDocBytes) {
            fail("too_large");
            return;
        }
        if (!did_open(state, params)) {
            fail("open_failed");
            return;
        }
        append_str(body, &n, "{\"ok\":true,\"version\":");
        append_i64(body, &n, store_version(state, id).v);
        append_str(body, &n, ",\"lineCount\":");
        append_i64(body, &n, (I64)store_line_count(state, id));
        append_char(body, &n, '}');
        *body_len = n;
        return;
    }
    if (!store_has(state, id) && strcmp(op, "didClose") != 0) {
        fail("missing");
        return;
    }
    if (strcmp(op, "update") == 0 || strcmp(op, "didChange") == 0) {
        JsonValue* changes = json_get(req, "changes");
        Version version{(I32)json_i64(req, "version", store_version(state, id).v)};
        if (changes && changes->kind == JsonKind::Array) {
            TextDocumentContentChangeEvent* ev = (TextDocumentContentChangeEvent*)arena_alloc(scratch, sizeof(TextDocumentContentChangeEvent) * (changes->item_count ? changes->item_count : 1), 8);
            for (U32 i = 0; i < changes->item_count; i++) {
                JsonValue* ch = changes->items[i];
                const char* text = json_str(ch, "text", "");
                ev[i].text = (const U8*)text;
                ev[i].bytes = json_has(ch, "text") ? json_str_len(ch, "text") : 0;
                ev[i].has_range = json_has(ch, "range") ? 1 : 0;
                ev[i].range = ev[i].has_range ? read_range(json_get(ch, "range")) : Range{};
            }
            DidChangeTextDocumentParams params{};
            params.text_document.id = id;
            params.text_document.version = version;
            params.changes = ev;
            params.change_count = changes->item_count;
            did_change(state, params);
        }
        U64 cap = store_units(state, id) * 3 + 4;
        U8* text = (U8*)arena_alloc(scratch, cap, 1);
        U64 tn = store_get_text(state, id, text, cap);
        append_str(body, &n, "{\"ok\":true,\"version\":");
        append_i64(body, &n, store_version(state, id).v);
        append_str(body, &n, ",\"lineCount\":");
        append_i64(body, &n, (I64)store_line_count(state, id));
        append_str(body, &n, ",\"text\":");
        append_json_string(body, &n, text, (U32)tn);
        append_char(body, &n, '}');
        *body_len = n;
        return;
    }
    if (strcmp(op, "getText") == 0) {
        U64 cap = store_units(state, id) * 3 + 4;
        U8* text = (U8*)arena_alloc(scratch, cap, 1);
        U64 tn = 0;
        if (json_has(req, "range")) tn = store_get_text_range(state, id, read_range(json_get(req, "range")), text, cap);
        else tn = store_get_text(state, id, text, cap);
        append_str(body, &n, "{\"ok\":true,\"text\":");
        append_json_string(body, &n, text, (U32)tn);
        append_char(body, &n, '}');
        *body_len = n;
        return;
    }
    if (strcmp(op, "positionAt") == 0) {
        Position p = store_position_at(state, id, json_i64(req, "offset", 0));
        append_str(body, &n, "{\"ok\":true,\"line\":");
        append_i64(body, &n, p.line);
        append_str(body, &n, ",\"character\":");
        append_i64(body, &n, p.character);
        append_char(body, &n, '}');
        *body_len = n;
        return;
    }
    if (strcmp(op, "offsetAt") == 0) {
        Position p{json_i64(req, "line", 0), json_i64(req, "character", 0)};
        append_str(body, &n, "{\"ok\":true,\"offset\":");
        append_i64(body, &n, store_offset_at(state, id, p));
        append_char(body, &n, '}');
        *body_len = n;
        return;
    }
    if (strcmp(op, "lineCount") == 0) {
        append_str(body, &n, "{\"ok\":true,\"lineCount\":");
        append_i64(body, &n, (I64)store_line_count(state, id));
        append_char(body, &n, '}');
        *body_len = n;
        return;
    }
    if (strcmp(op, "getLineRange") == 0) {
        Range r = store_line_range(state, id, json_i64(req, "line", 0));
        append_str(body, &n, "{\"ok\":true,\"start\":{\"line\":");
        append_i64(body, &n, r.start.line);
        append_str(body, &n, ",\"character\":");
        append_i64(body, &n, r.start.character);
        append_str(body, &n, "},\"end\":{\"line\":");
        append_i64(body, &n, r.end.line);
        append_str(body, &n, ",\"character\":");
        append_i64(body, &n, r.end.character);
        append_str(body, &n, "}}");
        *body_len = n;
        return;
    }
    if (strcmp(op, "getEOLCharacters") == 0) {
        U8 eol[2];
        U64 en = store_eol(state, id, json_i64(req, "line", 0), eol, 2);
        append_str(body, &n, "{\"ok\":true,\"eol\":");
        append_json_string(body, &n, eol, (U32)en);
        append_char(body, &n, '}');
        *body_len = n;
        return;
    }
    if (strcmp(op, "collect") == 0) {
        if (json_has(req, "version")) store_collect(state, id, Version{(I32)json_i64(req, "version", 0)});
        else store_collect_all(state, id);
        append_str(body, &n, "{\"ok\":true}");
        *body_len = n;
        return;
    }
    if (strcmp(op, "didClose") == 0) {
        DidCloseTextDocumentParams params{};
        params.text_document.id = id;
        did_close(state, params);
        append_str(body, &n, "{\"ok\":true}");
        *body_len = n;
        return;
    }
    if (strcmp(op, "invariants") == 0) {
        char err[128];
        err[0] = 0;
        if (!store_check_invariants(state, id, err, 128)) {
            fail(err[0] ? err : "invariant");
            return;
        }
        append_str(body, &n, "{\"ok\":true}");
        *body_len = n;
        return;
    }
    if (strcmp(op, "didSave") == 0) {
        DidSaveTextDocumentParams params{};
        params.text_document.id = id;
        params.has_text = json_has(req, "text") ? 1 : 0;
        did_save(state, params);
        append_str(body, &n, "{\"ok\":true}");
        *body_len = n;
        return;
    }
    fail("unknown");
}

static void frame_response(Io* io, const U8* body, U32 body_len) {
    io->out[0] = (U8)(body_len & 0xFF);
    io->out[1] = (U8)((body_len >> 8) & 0xFF);
    io->out[2] = (U8)((body_len >> 16) & 0xFF);
    io->out[3] = (U8)((body_len >> 24) & 0xFF);
    memcpy(io->out + 4, body, body_len);
    io->out_len = 4 + body_len;
    io->out_sent = 0;
}

int main() {
    ArcState* state = arc_state_create();
    Io io{};
    io_uring_queue_init(8, &io.ring, 0);
    io.in_cap = 8 * 1024 * 1024;
    io.in = (U8*)arena_alloc(arc_state_arena(state), io.in_cap, 1);
    io.out = (U8*)arena_alloc(arc_state_arena(state), io.in_cap, 1);
    submit_read(&io);
    for (;;) {
        io_uring_cqe* cqe = nullptr;
        if (io_uring_wait_cqe(&io.ring, &cqe) < 0) break;
        int res = cqe->res;
        io_uring_cqe_seen(&io.ring, cqe);
        if (io.out_len > io.out_sent) {
            if (res <= 0) break;
            io.out_sent += (U32)res;
            if (io.out_sent < io.out_len) {
                submit_write(&io);
                continue;
            }
            io.out_len = 0;
            io.out_sent = 0;
            submit_read(&io);
            continue;
        }
        if (res <= 0) break;
        io.in_len += (U32)res;
        while (io.in_len >= 4) {
            U32 len = (U32)io.in[0] | ((U32)io.in[1] << 8) | ((U32)io.in[2] << 16) | ((U32)io.in[3] << 24);
            if (io.in_len < 4 + len) break;
            arc_state_reset_scratch(state);
            Arena* scratch = arc_state_scratch(state);
            JsonValue* req = json_parse(scratch, io.in + 4, len);
            U64 body_cap = 2 * 1024 * 1024;
            if (store_has(state, TextDocId{1})) {
                U64 need = store_units(state, TextDocId{1}) * 8 + 4096;
                if (need > body_cap) body_cap = need;
            }
            U8* body = (U8*)arena_alloc(scratch, body_cap, 1);
            U32 body_len = 0;
            handle(state, scratch, req, body, &body_len);
            frame_response(&io, body, body_len);
            memmove(io.in, io.in + 4 + len, io.in_len - 4 - len);
            io.in_len -= 4 + len;
            submit_write(&io);
            goto wait_write;
        }
        submit_read(&io);
        continue;
    wait_write:
        continue;
    }
    io_uring_queue_exit(&io.ring);
    arc_state_destroy(state);
    return 0;
}
