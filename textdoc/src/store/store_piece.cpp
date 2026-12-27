#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"

#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

namespace textdoc {

PieceId store_piece_alloc(ArcState* state, TextDocId id, U64 bytes) {
    (void)id;
    if (bytes > kMaxDocBytes) return PieceId{0xFFFFFFFFu};
    Store* store = S(state);
    if (store->piece_count == store->piece_cap) {
        U32 cap = store->piece_cap ? store->piece_cap * 2 : 8;
        U8** data = (U8**)arena_alloc(store->arena, sizeof(U8*) * cap, 8);
        U64* sizes = (U64*)arena_alloc(store->arena, sizeof(U64) * cap, 8);
        if (store->piece_data) {
            memcpy(data, store->piece_data, sizeof(U8*) * store->piece_count);
            memcpy(sizes, store->piece_bytes, sizeof(U64) * store->piece_count);
        }
        store->piece_data = data;
        store->piece_bytes = sizes;
        store->piece_cap = cap;
    }
    U32 piece = store->piece_count++;
    store->piece_data[piece] = (U8*)arena_alloc(store->arena, bytes ? bytes : 1, 1);
    if (bytes) memset(store->piece_data[piece], 0, bytes);
    store->piece_bytes[piece] = bytes;
    return PieceId{piece};
}

U8* store_piece_data(ArcState* state, PieceId piece, U64* bytes) {
    Store* store = S(state);
    if (piece.v >= store->piece_count) {
        if (bytes) *bytes = 0;
        return nullptr;
    }
    if (bytes) *bytes = store->piece_bytes[piece.v];
    return store->piece_data[piece.v];
}

bool store_change_piece(ArcState* state, TextDocId id, Version version, Range range, PieceId piece) {
    U64 bytes = 0;
    U8* data = store_piece_data(state, piece, &bytes);
    if (!data) return false;
    Doc* doc = find_doc(S(state), id);
    if (!doc) return false;
    DocVer* ver = current(doc);
    if (!ver) return false;
    if (range.start.line == 0 && range.start.character == 0 && range.end.line == 0 && range.end.character == 0 && ver->units == 0) {
        return store_change_full(state, id, version, data, bytes);
    }
    return store_change_range(state, id, version, range, data, bytes);
}

bool store_load_file(ArcState* state, TextDocId id, Version version, Encoding encoding, const char* path) {
    if (!path || encoding != Encoding::Utf16) return false;
    int fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    struct stat st {};
    if (fstat(fd, &st) != 0 || st.st_size < 0) {
        close(fd);
        return false;
    }
    U64 bytes = (U64)st.st_size;
    if (!store_open(state, id, version, encoding, (const U8*)"", 0, 0)) {
        close(fd);
        return false;
    }
    PieceId piece = store_piece_alloc(state, id, bytes);
    U64 cap = 0;
    U8* data = store_piece_data(state, piece, &cap);
    if (!data || cap != bytes) {
        close(fd);
        return false;
    }
    U64 got = 0;
    while (got < bytes) {
        ssize_t n = read(fd, data + got, bytes - got);
        if (n <= 0) {
            close(fd);
            return false;
        }
        got += (U64)n;
    }
    close(fd);
    return store_change_piece(state, id, version, Range{{0, 0}, {0, 0}}, piece);
}

}
