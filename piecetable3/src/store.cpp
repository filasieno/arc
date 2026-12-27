#include "piecetable3/state.hpp"
#include "text_rec_store.hpp"

#include "pe/mem.hpp"

namespace piecetable3 {

static U64 store_round(U64 size) {
    if (size < pe::ecs_arena_min()) size = pe::ecs_arena_min();
    return pe::ecs_arena_align(size, pe::ecs_arena_min());
}

static bool store_resize_bytes(ArcState* state, U64 size) {
    U64 rounded = store_round(size);
    if (rounded < state->bytes.used) state->bytes.used = rounded;
    if (pe::ecs_arena_resize(&state->bytes, rounded) != pe::Status::Ok) return false;
    state->bytes.used = state->bytes.cap;
    return true;
}

U64 textdoc_doc_store_size(ArcState* state) {
    return state == nullptr ? 0 : state->size;
}

U32 textdoc_doc_store_read(ArcState* state, U64 off, void* out, U32 out_size) {
    if (state == nullptr || out == nullptr || out_size == 0) return 0;
    if (off >= state->size) return 0;
    U64 avail = state->size - off;
    U32 n = out_size;
    if ((U64)n > avail) n = (U32)avail;
    pe::mem_copy(out, state->bytes.ptr + off, n);
    return n;
}

U32 textdoc_doc_store_write(ArcState* state, U64 off, const void* in, U32 in_size) {
    if (state == nullptr || in == nullptr || in_size == 0) return 0;
    if (off >= state->size) return 0;
    U64 avail = state->size - off;
    U32 n = in_size;
    if ((U64)n > avail) n = (U32)avail;
    pe::mem_copy(state->bytes.ptr + off, in, n);
    return n;
}

bool textdoc_doc_store_truncate(ArcState* state, U64 size) {
    if (state == nullptr) return false;
    U64 rounded = store_round(size);
    if (rounded == state->size) return true;
    if (rounded > state->size) {
        if (!store_resize_bytes(state, rounded)) return false;
        return text_rec_table_cover_grow(state, state->bytes.cap);
    }
    if (!text_rec_table_cover_shrink(state, rounded)) return false;
    return store_resize_bytes(state, rounded);
}

}
