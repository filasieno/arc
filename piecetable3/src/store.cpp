#include "piecetable3/state.hpp"
#include "text_rec_store.hpp"

#include "pe/mem.hpp"

#include <stdio.h>
#include <string.h>
#include <sys/sysinfo.h>

namespace piecetable3 {

#if defined(TEXTDOC_DEBUG_SLOW)
extern U32 piecetable3_test_fail_cover_grow;
extern U32 piecetable3_test_fail_commit;
extern U32 piecetable3_test_fail_meminfo;
extern U32 piecetable3_test_fail_grow_target;
#endif

bool text_store_round(U64 size, U64* out) {
    if (out == nullptr) return false;
    if (size < pe::ecs_arena_min()) size = pe::ecs_arena_min();
    U64 align = pe::ecs_arena_min();
    if (size > ~0ull - (align - 1u)) return false;
    *out = pe::ecs_arena_align(size, align);
    return true;
}

bool text_store_grow_target(U64 current, U64 need, U64 extent, U64* out) {
#if defined(TEXTDOC_DEBUG_SLOW)
    if (piecetable3_test_fail_grow_target != 0) return false;
#endif
    if (out == nullptr || extent < pe::ecs_arena_min() || (extent & (pe::ecs_arena_min() - 1u)) != 0) return false;
    if (need <= current) {
        *out = need;
        return true;
    }
    U64 missing = need - current;
    U64 n = missing / extent;
    if ((missing % extent) != 0) n += 1u;
    if (n > (~0ull - current) / extent) return false;
    *out = current + n * extent;
    return true;
}

static int store_sysinfo(struct sysinfo* info) {
#if defined(TEXTDOC_DEBUG_SLOW)
    if (piecetable3_test_fail_meminfo == 3) return -1;
#endif
    return sysinfo(info);
}

static bool store_sys_available(U64* out) {
    struct sysinfo info;
    if (store_sysinfo(&info) != 0) return false;
    *out = (U64)info.freeram * (U64)info.mem_unit;
    return true;
}

static bool store_mem_available(U64* out) {
#if defined(TEXTDOC_DEBUG_SLOW)
    if (piecetable3_test_fail_meminfo == 1 || piecetable3_test_fail_meminfo == 3) return store_sys_available(out);
#endif
    const char* path = "/proc/meminfo";
#if defined(TEXTDOC_DEBUG_SLOW)
    if (piecetable3_test_fail_meminfo == 2) path = "/proc/meminfo.missing";
    if (piecetable3_test_fail_meminfo == 4) path = "/proc/cpuinfo";
#endif
    FILE* file = fopen(path, "r");
    if (file == nullptr) return store_sys_available(out);
    char line[128];
    bool found = false;
    while (fgets(line, 128, file) != nullptr) {
        unsigned long kb = 0;
        if (sscanf(line, "MemAvailable: %lu", &kb) == 1) {
            *out = (U64)kb * 1024u;
            found = true;
        }
    }
    fclose(file);
    if (found) return true;
    return store_sys_available(out);
}

bool text_store_can_alloc(U64 bytes) {
    U64 avail = 0;
    if (!store_mem_available(&avail)) return true;
    return bytes <= avail;
}

bool text_store_commit_pages(void* ptr, U64 off, U64 bytes) {
    if (bytes == 0) return true;
    if (ptr == nullptr) return false;
#if defined(TEXTDOC_DEBUG_SLOW)
    if (piecetable3_test_fail_commit != 0) {
        piecetable3_test_fail_commit -= 1u;
        if (piecetable3_test_fail_commit == 0) return false;
    }
#endif
    return pe::ecs_arena_commit(ptr, off, bytes);
}

bool text_store_probe_alloc(U64 bytes) {
    if (bytes == 0) return true;
    if (!text_store_can_alloc(bytes)) return false;
    pe::EcsArena arena{};
    if (pe::ecs_arena_create(&arena, bytes) != pe::Status::Ok) return false;
    bool ok = text_store_commit_pages(arena.ptr, 0, arena.cap);
    pe::ecs_arena_destroy(&arena);
    return ok;
}

bool text_store_ready_grow(ArcState* state, U64 need, U64* target) {
    U64 rounded = 0;
    if (state == nullptr || target == nullptr) return false;
    if (!text_store_round(need, &rounded)) return false;
    if (!text_store_grow_target(state->text.size, rounded, state->text.extent, target)) return false;
    if (*target <= state->text.size) return false;
    if (!text_rec_table_can_cover_grow(state, *target)) return false;
    return text_store_probe_alloc(*target - state->text.size);
}

static bool store_resize_bytes(ArcState* state, U64 rounded) {
    U64 old_used = state->text.bytes.used;
    if (rounded < state->text.bytes.used) state->text.bytes.used = rounded;
    if (pe::ecs_arena_resize(&state->text.bytes, rounded) != pe::Status::Ok) {
        state->text.bytes.used = old_used;
        return false;
    }
    state->text.bytes.used = state->text.bytes.cap;
    return true;
}

U64 textdoc_doc_store_size(ArcState* state) {
    text_rec_debug_check(state, "before");
    U64 size = state == nullptr ? 0 : state->text.size;
    text_rec_debug_check(state, "after");
    return size;
}

U64 textdoc_doc_store_read(ArcState* state, U64 off, void* out, U64 out_size) {
    text_rec_debug_check(state, "before");
    U64 n = 0;
    if (state != nullptr && out != nullptr && out_size != 0 && off < state->text.size) {
        U64 avail = state->text.size - off;
        n = out_size;
        if (n > avail) n = avail;
        pe::mem_copy(out, state->text.bytes.ptr + off, n);
    }
    text_rec_debug_check(state, "after");
    return n;
}

U64 textdoc_doc_store_write(ArcState* state, U64 off, const void* in, U64 in_size) {
    text_rec_debug_check(state, "before");
    U64 n = 0;
    if (state != nullptr && in != nullptr && in_size != 0 && off < state->text.size) {
        U64 avail = state->text.size - off;
        n = in_size;
        if (n > avail) n = avail;
        pe::mem_copy(state->text.bytes.ptr + off, in, n);
    }
    text_rec_debug_check(state, "after");
    return n;
}

bool textdoc_doc_store_truncate(ArcState* state, U64 size) {
    text_rec_debug_check(state, "before");
    bool ok = false;
    if (state != nullptr) {
        U64 rounded = 0;
        if (!text_store_round(size, &rounded)) ok = false;
        else if (rounded == state->text.size) ok = true;
        else if (rounded > state->text.size) {
            U64 target = 0;
            U64 old = state->text.size;
            if (text_store_ready_grow(state, rounded, &target) && store_resize_bytes(state, target) && text_rec_table_cover_grow(state, state->text.bytes.cap) && text_store_commit_pages(state->text.bytes.ptr, old, target - old)) ok = true;
        } else if (text_rec_table_cover_shrink(state, rounded)) {
            if (store_resize_bytes(state, rounded)) {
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
