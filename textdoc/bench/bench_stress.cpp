#include "textdoc/json.hpp"
#include "textdoc/state.hpp"
#include "textdoc/store.hpp"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

using namespace textdoc;

static constexpr U64 kArenaBytes = 256ull * 1024ull * 1024ull;

static U64 now_ns() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (U64)ts.tv_sec * 1000000000ull + (U64)ts.tv_nsec;
}

static Range edit_range(JsonValue* item) {
    JsonValue* range = json_get(item, "range");
    JsonValue* start = json_get(range, "start");
    JsonValue* end = json_get(range, "end");
    return Range{{json_i64(start, "line", 0), json_i64(start, "character", 0)}, {json_i64(end, "line", 0), json_i64(end, "character", 0)}};
}

static void apply_edit(ArcState* state, JsonValue* item, U32 index, U8 collect) {
    JsonValue* text = json_get(item, "text");
    const U8* bytes = text && text->kind == JsonKind::String ? (const U8*)text->str : (const U8*)"";
    U64 n = text && text->kind == JsonKind::String ? text->str_len : 0;
    store_change_range(state, TextDocId{1}, Version{(I32)index + 1}, edit_range(item), bytes, n);
    if (collect) store_collect_all(state, TextDocId{1});
}

int main(int argc, char** argv) {
    if (argc < 3) return 1;
    U8 collect = strcmp(argv[2], "commit") == 0;
    if (!collect && strcmp(argv[2], "nocommit") != 0) return 1;
    int fd = open(argv[1], O_RDONLY);
    if (fd < 0) return 1;
    struct stat st {};
    if (fstat(fd, &st) != 0) return 1;
    void* mem = mmap(nullptr, (U64)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (mem == MAP_FAILED) return 1;
    Arena* parse = arena_create_cap(128ull * 1024ull * 1024ull);
    JsonValue* root = json_parse(parse, (const U8*)mem, (U64)st.st_size);
    JsonValue* initial = json_get(root, "initial");
    JsonValue* edits = json_get(root, "edits");
    U64 reps_v = json_i64(root, "reps", 7);
    if (!initial || initial->kind != JsonKind::String || !edits || edits->kind != JsonKind::Array || reps_v < 1) return 1;
    U32 reps = (U32)reps_v;

    ArcState* warm = arc_state_create_cap(kArenaBytes);
    arc_state_prefault(warm);
    store_open(warm, TextDocId{1}, Version{0}, Encoding::Utf16, (const U8*)initial->str, initial->str_len, initial->str_len);
    for (U32 i = 0; i < edits->item_count; i++) apply_edit(warm, edits->items[i], i, collect);
    U64 final_bytes = store_bytes(warm, TextDocId{1});
    U8* text = (U8*)arena_alloc(parse, final_bytes + 1, 1);
    U64 wrote = store_get_text(warm, TextDocId{1}, text, final_bytes + 1);
    arc_state_destroy(warm);

    U64 count = (U64)edits->item_count * reps;
    U64* samples = (U64*)arena_alloc(parse, sizeof(U64) * (count ? count : 1), 8);
    U64 n = 0;
    for (U32 r = 0; r < reps; r++) {
        ArcState* state = arc_state_create_cap(kArenaBytes);
        arc_state_prefault(state);
        store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, (const U8*)initial->str, initial->str_len, initial->str_len);
        for (U32 i = 0; i < edits->item_count; i++) {
            arc_state_reset_scratch(state);
            U64 t0 = now_ns();
            apply_edit(state, edits->items[i], i, collect);
            U64 t1 = now_ns();
            samples[n++] = t1 - t0;
        }
        if (store_bytes(state, TextDocId{1}) != final_bytes) return 2;
        arc_state_destroy(state);
    }
    for (U64 a = 1; a < n; a++) {
        U64 key = samples[a];
        U64 b = a;
        while (b > 0 && samples[b - 1] > key) {
            samples[b] = samples[b - 1];
            b--;
        }
        samples[b] = key;
    }
    U64 sum = 0;
    for (U64 i = 0; i < n; i++) sum += samples[i];
    if (argc > 3) {
        FILE* out = fopen(argv[3], "wb");
        if (!out) return 1;
        if (wrote) fwrite(text, 1, wrote, out);
        fclose(out);
    }
    printf("{\"mode\":\"%s\",\"ops\":%llu,\"avg_ns\":%llu,\"median_ns\":%llu,\"final_bytes\":%llu}\n",
           collect ? "commit" : "nocommit", (unsigned long long)n,
           (unsigned long long)(n ? sum / n : 0), (unsigned long long)(n ? samples[n / 2] : 0),
           (unsigned long long)wrote);
    return 0;
}
