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

static void sort_samples(U64* samples, U64 n) {
    for (U64 a = 1; a < n; a++) {
        U64 key = samples[a];
        U64 b = a;
        while (b > 0 && samples[b - 1] > key) {
            samples[b] = samples[b - 1];
            b--;
        }
        samples[b] = key;
    }
}

static void print_latency(const char* name, U64* samples, U64 n) {
    sort_samples(samples, n);
    U64 sum = 0;
    for (U64 i = 0; i < n; i++) sum += samples[i];
    printf("\"%s\":{\"ops\":%llu,\"avg_ns\":%llu,\"median_ns\":%llu}", name, (unsigned long long)n,
           (unsigned long long)(n ? sum / n : 0), (unsigned long long)(n ? samples[n / 2] : 0));
}

static U64 run_query(ArcState* state, JsonValue* query, U8* out, U64 cap, FILE* answers) {
    JsonValue* op = json_get(query, "op");
    const char* name = op && op->kind == JsonKind::String ? op->str : "";
    if (strcmp(name, "offsetAt") == 0) {
        Position p{json_i64(query, "line", 0), json_i64(query, "character", 0)};
        I64 offset = store_offset_at(state, TextDocId{1}, p);
        if (answers) fprintf(answers, "offset %lld\n", (long long)offset);
        return (U64)offset;
    }
    if (strcmp(name, "positionAt") == 0) {
        I64 offset = json_i64(query, "offset", 0);
        Position p = store_position_at(state, TextDocId{1}, offset);
        if (answers) fprintf(answers, "position %lld %lld\n", (long long)p.line, (long long)p.character);
        return (U64)(p.line + p.character);
    }
    Range range = edit_range(query);
    U64 n = store_get_text_range(state, TextDocId{1}, range, out, cap);
    if (answers) {
        fprintf(answers, "read %llu ", (unsigned long long)n);
        for (U64 i = 0; i < n; i++) fprintf(answers, "%02x", out[i]);
        fprintf(answers, "\n");
    }
    return n;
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
    if (argc > 3) {
        FILE* out = fopen(argv[3], "wb");
        if (!out) return 1;
        if (wrote) fwrite(text, 1, wrote, out);
        fclose(out);
    }
    printf("{\"mode\":\"%s\",", collect ? "commit" : "nocommit");
    print_latency("edit", samples, n);

    JsonValue* queries = json_get(root, "queries");
    if (queries && queries->kind == JsonKind::Array && queries->item_count > 0) {
        U64 qn = (U64)queries->item_count * reps;
        U64* offset_samples = (U64*)arena_alloc(parse, sizeof(U64) * qn, 8);
        U64* position_samples = (U64*)arena_alloc(parse, sizeof(U64) * qn, 8);
        U64* read_samples = (U64*)arena_alloc(parse, sizeof(U64) * qn, 8);
        U64 offset_n = 0, position_n = 0, read_n = 0;
        U8* slice = (U8*)arena_alloc(parse, 4096, 1);
        FILE* answers = argc > 4 ? fopen(argv[4], "w") : nullptr;
        for (U32 r = 0; r < reps; r++) {
            ArcState* state = arc_state_create_cap(kArenaBytes);
            arc_state_prefault(state);
            store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, (const U8*)initial->str, initial->str_len, initial->str_len);
            for (U32 i = 0; i < edits->item_count; i++) apply_edit(state, edits->items[i], i, collect);
            for (U32 i = 0; i < queries->item_count; i++) {
                JsonValue* query = queries->items[i];
                JsonValue* op = json_get(query, "op");
                const char* name = op && op->kind == JsonKind::String ? op->str : "";
                arc_state_reset_scratch(state);
                U64 t0 = now_ns();
                run_query(state, query, slice, 4096, r == 0 ? answers : nullptr);
                U64 t1 = now_ns();
                if (strcmp(name, "offsetAt") == 0) offset_samples[offset_n++] = t1 - t0;
                else if (strcmp(name, "positionAt") == 0) position_samples[position_n++] = t1 - t0;
                else read_samples[read_n++] = t1 - t0;
            }
            arc_state_destroy(state);
        }
        if (answers) fclose(answers);
        printf(",");
        print_latency("offsetAt", offset_samples, offset_n);
        printf(",");
        print_latency("positionAt", position_samples, position_n);
        printf(",");
        print_latency("read", read_samples, read_n);
    }
    printf(",\"final_bytes\":%llu}\n", (unsigned long long)wrote);
    return 0;
}
