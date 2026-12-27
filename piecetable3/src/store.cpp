#include "piecetable3/state.hpp"
#include "text_rec_store.hpp"

#include "pe/mem.hpp"

namespace piecetable3 {

static bool store_round(U64 size, U64* out) {
    if (size < pe::ecs_arena_min()) size = pe::ecs_arena_min();
    U64 align = pe::ecs_arena_min();
    if (size > ~0ull - (align - 1u)) return false;
    *out = pe::ecs_arena_align(size, align);
    return true;
}

static bool store_resize_bytes(ArcState* state, U64 size) {
    U64 rounded = 0;
    store_round(size, &rounded);
    U64 old_used = state->bytes.used;
    if (rounded < state->bytes.used) state->bytes.used = rounded;
    if (pe::ecs_arena_resize(&state->bytes, rounded) != pe::Status::Ok) {
        state->bytes.used = old_used;
        return false;
    }
    state->bytes.used = state->bytes.cap;
    return true;
}

U64 textdoc_doc_store_size(ArcState* state) {
    text_rec_debug_check(state, "before");
    U64 size = state == nullptr ? 0 : state->size;
    text_rec_debug_check(state, "after");
    return size;
}

U64 textdoc_doc_store_read(ArcState* state, U64 off, void* out, U64 out_size) {
    text_rec_debug_check(state, "before");
    U64 n = 0;
    if (state != nullptr && out != nullptr && out_size != 0 && off < state->size) {
        U64 avail = state->size - off;
        n = out_size;
        if (n > avail) n = avail;
        pe::mem_copy(out, state->bytes.ptr + off, n);
    }
    text_rec_debug_check(state, "after");
    return n;
}

U64 textdoc_doc_store_write(ArcState* state, U64 off, const void* in, U64 in_size) {
    text_rec_debug_check(state, "before");
    U64 n = 0;
    if (state != nullptr && in != nullptr && in_size != 0 && off < state->size) {
        U64 avail = state->size - off;
        n = in_size;
        if (n > avail) n = avail;
        pe::mem_copy(state->bytes.ptr + off, in, n);
    }
    text_rec_debug_check(state, "after");
    return n;
}

bool textdoc_doc_store_truncate(ArcState* state, U64 size) {
    text_rec_debug_check(state, "before");
    bool ok = false;
    if (state != nullptr) {
        U64 rounded = 0;
        if (!store_round(size, &rounded)) ok = false;
        else if (rounded == state->size) ok = true;
        else if (rounded > state->extent) ok = false;
        else if (rounded > state->size) {
            U64 old = state->size;
            if (store_resize_bytes(state, size)) {
                if (text_rec_table_cover_grow(state, state->bytes.cap)) ok = true;
                else store_resize_bytes(state, old);
            }
        } else if (text_rec_table_cover_shrink(state, rounded)) {
            if (store_resize_bytes(state, size)) {
                text_rec_table_cover_shrink_commit(state);
                ok = true;
            } else {
                text_rec_table_cover_shrink_abort(state);
            }
        }
    }
    text_rec_debug_check(state, "after");
    return ok;
}

}
