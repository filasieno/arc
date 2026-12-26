#include "textdoc/arena.hpp"
#include "textdoc/json.hpp"
#include "textdoc/store.hpp"
#include "textdoc/types.hpp"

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

static void handle(Store* store, Arena* scratch, JsonValue* req, U8* body, U32* body_len) {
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
        U64 bytes = strlen(text);
        U64 declared = (U64)json_i64(req, "declaredSize", (I64)bytes);
        Encoding enc = Encoding::Utf16;
        const char* encoding = json_str(req, "encoding", "utf-16");
        if (strcmp(encoding, "utf-8") == 0) enc = Encoding::Utf8;
        if (strcmp(encoding, "utf-32") == 0) enc = Encoding::Utf32;
        if (enc != Encoding::Utf16) {
            fail("unimplemented");
            return;
        }
        if (!store_open(store, id, Version{(I32)json_i64(req, "version", 0)}, enc, (const U8*)text, bytes, declared)) {
            fail(declared > kMaxDocBytes || bytes > kMaxDocBytes ? "too_large" : "open_failed");
            return;
        }
        append_str(body, &n, "{\"ok\":true,\"version\":");
        append_i64(body, &n, store_version(store, id).v);
        append_str(body, &n, ",\"lineCount\":");
        append_i64(body, &n, (I64)store_line_count(store, id));
        append_char(body, &n, '}');
        *body_len = n;
        return;
    }
    if (!store_has(store, id)) {
        fail("missing");
        return;
    }
    if (strcmp(op, "update") == 0 || strcmp(op, "didChange") == 0) {
        JsonValue* changes = json_get(req, "changes");
        Version version{(I32)json_i64(req, "version", store_version(store, id).v)};
        if (changes && changes->kind == JsonKind::Array) {
            for (U32 i = 0; i < changes->item_count; i++) {
                JsonValue* ch = changes->items[i];
                const char* text = json_str(ch, "text", "");
                if (json_has(ch, "range")) {
                    store_change_range(store, id, version, read_range(json_get(ch, "range")), (const U8*)text, strlen(text));
                } else {
                    store_change_full(store, id, version, (const U8*)text, strlen(text));
                }
            }
        }
        U8* text = (U8*)arena_alloc(scratch, 1024 * 1024, 1);
        U64 tn = store_get_text(store, id, text, 1024 * 1024);
        append_str(body, &n, "{\"ok\":true,\"version\":");
        append_i64(body, &n, store_version(store, id).v);
        append_str(body, &n, ",\"lineCount\":");
        append_i64(body, &n, (I64)store_line_count(store, id));
        append_str(body, &n, ",\"text\":");
        append_json_string(body, &n, text, (U32)tn);
        append_char(body, &n, '}');
        *body_len = n;
        return;
    }
    if (strcmp(op, "getText") == 0) {
        U8* text = (U8*)arena_alloc(scratch, 1024 * 1024, 1);
        U64 tn = 0;
        if (json_has(req, "range")) tn = store_get_text_range(store, id, read_range(json_get(req, "range")), text, 1024 * 1024);
        else tn = store_get_text(store, id, text, 1024 * 1024);
        append_str(body, &n, "{\"ok\":true,\"text\":");
        append_json_string(body, &n, text, (U32)tn);
        append_char(body, &n, '}');
        *body_len = n;
        return;
    }
    if (strcmp(op, "positionAt") == 0) {
        Position p = store_position_at(store, id, json_i64(req, "offset", 0));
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
        append_i64(body, &n, store_offset_at(store, id, p));
        append_char(body, &n, '}');
        *body_len = n;
        return;
    }
    if (strcmp(op, "lineCount") == 0) {
        append_str(body, &n, "{\"ok\":true,\"lineCount\":");
        append_i64(body, &n, (I64)store_line_count(store, id));
        append_char(body, &n, '}');
        *body_len = n;
        return;
    }
    if (strcmp(op, "getLineRange") == 0) {
        Range r = store_line_range(store, id, json_i64(req, "line", 0));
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
        U64 en = store_eol(store, id, json_i64(req, "line", 0), eol, 2);
        append_str(body, &n, "{\"ok\":true,\"eol\":");
        append_json_string(body, &n, eol, (U32)en);
        append_char(body, &n, '}');
        *body_len = n;
        return;
    }
    if (strcmp(op, "collect") == 0) {
        store_collect_all(store, id);
        append_str(body, &n, "{\"ok\":true}");
        *body_len = n;
        return;
    }
    if (strcmp(op, "didClose") == 0) {
        store_close(store, id);
        append_str(body, &n, "{\"ok\":true}");
        *body_len = n;
        return;
    }
    if (strcmp(op, "didSave") == 0) {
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
    Arena* arena = arena_create();
    Arena* scratch = arena_create();
    Store* store = store_create(arena);
    Io io{};
    io_uring_queue_init(8, &io.ring, 0);
    io.in_cap = 8 * 1024 * 1024;
    io.in = (U8*)arena_alloc(arena, io.in_cap, 1);
    io.out = (U8*)arena_alloc(arena, io.in_cap, 1);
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
            arena_reset(scratch);
            JsonValue* req = json_parse(scratch, io.in + 4, len);
            U8* body = (U8*)arena_alloc(scratch, 2 * 1024 * 1024, 1);
            U32 body_len = 0;
            handle(store, scratch, req, body, &body_len);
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
    arena_destroy(scratch);
    arena_destroy(arena);
    return 0;
}
