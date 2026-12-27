#include "textdoc/json.hpp"
#include "textdoc/state.hpp"
#include "textdoc/store.hpp"

#include <benchmark/benchmark.h>
#include <fcntl.h>
#include <stdio.h>
#include <time.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string.h>

using namespace textdoc;

struct BenchEdit {
    U8 full;
    Range range;
    const U8* text;
    U64 bytes;
};

struct BenchData {
    const U8* initial;
    U64 initial_bytes;
    BenchEdit* edits;
    U32 edit_count;
    U8* map;
    U64 map_bytes;
    Arena* arena;
    const char* path;
};

struct MemSample {
    U64 arena_bytes;
    U64 rss_bytes;
    U64 peak_rss_bytes;
    U64 doc_bytes;
    U64 line_count;
};

static Position read_pos(JsonValue* obj) {
    Position p{0, 0};
    if (!obj) return p;
    p.line = json_i64(obj, "line", 0);
    p.character = json_i64(obj, "character", 0);
    return p;
}

static U64 rss_bytes() {
    FILE* f = fopen("/proc/self/statm", "r");
    if (!f) return 0;
    unsigned long pages = 0;
    unsigned long rss = 0;
    if (fscanf(f, "%lu %lu", &pages, &rss) != 2) rss = 0;
    fclose(f);
    return (U64)rss * (U64)sysconf(_SC_PAGESIZE);
}

static U64 peak_rss_bytes() {
    struct rusage ru {};
    if (getrusage(RUSAGE_SELF, &ru) != 0) return 0;
    return (U64)ru.ru_maxrss * 1024ull;
}

static U64 state_memory(ArcState* state) {
    return arena_used(arc_state_arena(state)) + arena_used(arc_state_scratch(state));
}

static bool load_edits(BenchData* data, const char* path) {
    memset(data, 0, sizeof(BenchData));
    int fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    struct stat st {};
    if (fstat(fd, &st) != 0) {
        close(fd);
        return false;
    }
    void* mem = mmap(nullptr, (U64)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (mem == MAP_FAILED) return false;
    data->map = (U8*)mem;
    data->map_bytes = (U64)st.st_size;
    data->arena = arena_create();
    data->path = path;
    JsonValue* root = json_parse(data->arena, data->map, data->map_bytes);
    if (!root) return false;
    JsonValue* initial = json_get(root, "initial");
    JsonValue* edits = json_get(root, "edits");
    if (!initial || initial->kind != JsonKind::String || !edits || edits->kind != JsonKind::Array) return false;
    data->initial = (const U8*)initial->str;
    data->initial_bytes = initial->str_len;
    data->edit_count = edits->item_count;
    data->edits = (BenchEdit*)arena_alloc(data->arena, sizeof(BenchEdit) * (data->edit_count ? data->edit_count : 1), 8);
    for (U32 i = 0; i < edits->item_count; i++) {
        JsonValue* item = edits->items[i];
        BenchEdit* edit = &data->edits[i];
        memset(edit, 0, sizeof(BenchEdit));
        JsonValue* text = json_get(item, "text");
        edit->text = text && text->kind == JsonKind::String ? (const U8*)text->str : (const U8*)"";
        edit->bytes = text && text->kind == JsonKind::String ? text->str_len : 0;
        JsonValue* range = json_get(item, "range");
        if (!range) {
            edit->full = 1;
        } else {
            edit->range.start = read_pos(json_get(range, "start"));
            edit->range.end = read_pos(json_get(range, "end"));
        }
    }
    return data->edit_count > 0;
}

static bool load_named(BenchData* data, const char* name) {
    if (load_edits(data, name)) return true;
    char alt[256];
    snprintf(alt, sizeof(alt), "../%s", name);
    return load_edits(data, alt);
}

static void apply_edits(ArcState* state, const BenchData* data) {
    for (U32 i = 0; i < data->edit_count; i++) {
        const BenchEdit* edit = &data->edits[i];
        if (edit->full) store_change_full(state, TextDocId{1}, Version{(I32)i + 1}, edit->text, edit->bytes);
        else store_change_range(state, TextDocId{1}, Version{(I32)i + 1}, edit->range, edit->text, edit->bytes);
    }
}

static constexpr U64 kTestArenaBytes = 16ull * 1024ull * 1024ull;

static ArcState* bench_state() {
    return arc_state_create_cap(kTestArenaBytes);
}

static void apply_edit(ArcState* state, const BenchEdit* edit, U32 index) {
    if (edit->full) store_change_full(state, TextDocId{1}, Version{(I32)index + 1}, edit->text, edit->bytes);
    else store_change_range(state, TextDocId{1}, Version{(I32)index + 1}, edit->range, edit->text, edit->bytes);
}

static void warm_store(ArcState* state, const BenchData* data) {
    for (U32 pass = 0; pass < 2; pass++) {
        store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, data->initial, data->initial_bytes, data->initial_bytes);
        for (U32 i = 0; i < data->edit_count; i++) apply_edit(state, &data->edits[i], i);
        arc_state_reset_scratch(state);
    }
    store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, data->initial, data->initial_bytes, data->initial_bytes);
    arc_state_reset_scratch(state);
}

static MemSample measure_memory(const BenchData* data) {
    MemSample sample{};
    ArcState* state = bench_state();
    store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, data->initial, data->initial_bytes, data->initial_bytes);
    apply_edits(state, data);
    sample.arena_bytes = state_memory(state);
    sample.rss_bytes = rss_bytes();
    sample.peak_rss_bytes = peak_rss_bytes();
    sample.doc_bytes = store_bytes(state, TextDocId{1});
    sample.line_count = store_line_count(state, TextDocId{1});
    arc_state_destroy(state);
    return sample;
}

static void report_memory(const char* name, const BenchData* data) {
    ArcState* state = bench_state();
    store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, data->initial, data->initial_bytes, data->initial_bytes);
    U64 open_arena = state_memory(state);
    U64 open_rss = rss_bytes();
    U64 open_bytes = store_bytes(state, TextDocId{1});
    U64 open_lines = store_line_count(state, TextDocId{1});
    apply_edits(state, data);
    MemSample after{};
    after.arena_bytes = state_memory(state);
    after.rss_bytes = rss_bytes();
    after.peak_rss_bytes = peak_rss_bytes();
    after.doc_bytes = store_bytes(state, TextDocId{1});
    after.line_count = store_line_count(state, TextDocId{1});
    arc_state_destroy(state);
    printf("{\"name\":\"%s\",\"phase\":\"after_open\",\"doc_bytes\":%llu,\"line_count\":%llu,\"arena_bytes\":%llu,\"rss_bytes\":%llu}\n",
           name,
           (unsigned long long)open_bytes,
           (unsigned long long)open_lines,
           (unsigned long long)open_arena,
           (unsigned long long)open_rss);
    printf("{\"name\":\"%s\",\"phase\":\"after_edits\",\"edits\":%u,\"doc_bytes\":%llu,\"line_count\":%llu,\"arena_bytes\":%llu,\"rss_bytes\":%llu,\"peak_rss_bytes\":%llu}\n",
           name,
           data->edit_count,
           (unsigned long long)after.doc_bytes,
           (unsigned long long)after.line_count,
           (unsigned long long)after.arena_bytes,
           (unsigned long long)after.rss_bytes,
           (unsigned long long)after.peak_rss_bytes);
}

class TextdocBench : public benchmark::Fixture {
public:
    BenchData data{};
    const char* fixture;
    explicit TextdocBench(const char* fixture_name) : fixture(fixture_name) {}
    void SetUp(const benchmark::State&) override {
        if (data.edit_count > 0) return;
        load_named(&data, fixture);
    }
};

class ThousandEditsBench : public TextdocBench {
public:
    ThousandEditsBench() : TextdocBench("bench/edits-1000.json") {}
};

class TwentyKDeletesBench : public TextdocBench {
public:
    TwentyKDeletesBench() : TextdocBench("bench/edits-20k-multiline-deletes.json") {}
};

static void run_fixture(benchmark::State& state, BenchData* data) {
    if (data->edit_count == 0) {
        state.SkipWithError("missing benchmark fixture");
        return;
    }
    U64 checksum = 0;
    for (auto _ : state) {
        state.PauseTiming();
        ArcState* doc = bench_state();
        state.ResumeTiming();
        store_open(doc, TextDocId{1}, Version{0}, Encoding::Utf16, data->initial, data->initial_bytes, data->initial_bytes);
        apply_edits(doc, data);
        checksum += store_bytes(doc, TextDocId{1});
        state.PauseTiming();
        arc_state_destroy(doc);
        state.ResumeTiming();
    }
    MemSample mem = measure_memory(data);
    state.SetItemsProcessed(state.iterations() * (I64)data->edit_count);
    state.counters["arena_bytes"] = (double)mem.arena_bytes;
    state.counters["rss_bytes"] = (double)mem.rss_bytes;
    state.counters["peak_rss_bytes"] = (double)mem.peak_rss_bytes;
    benchmark::DoNotOptimize(checksum);
}

BENCHMARK_DEFINE_F(ThousandEditsBench, ThousandEdits)(benchmark::State& state) {
    run_fixture(state, &data);
}

BENCHMARK_DEFINE_F(TwentyKDeletesBench, MultilineDeletes)(benchmark::State& state) {
    run_fixture(state, &data);
}

BENCHMARK_REGISTER_F(ThousandEditsBench, ThousandEdits)->Unit(benchmark::kMillisecond);
BENCHMARK_REGISTER_F(TwentyKDeletesBench, MultilineDeletes)->Unit(benchmark::kMillisecond);

static U64 now_ns() {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (U64)ts.tv_sec * 1000000000ull + (U64)ts.tv_nsec;
}

static void dump_latencies(const char* name, const char* path, const BenchData* data) {
    const U32 reps = 21;
    U64* samples = (U64*)arena_alloc(data->arena, sizeof(U64) * (U64)data->edit_count * reps, 8);
    for (U32 r = 0; r < reps; r++) {
        ArcState* state = bench_state();
        warm_store(state, data);
        for (U32 i = 0; i < data->edit_count; i++) {
            const BenchEdit* edit = &data->edits[i];
            arc_state_reset_scratch(state);
            U64 t0 = now_ns();
            apply_edit(state, edit, i);
            U64 t1 = now_ns();
            samples[(U64)r * data->edit_count + i] = t1 - t0;
        }
        arc_state_destroy(state);
    }
    FILE* out = fopen(path, "w");
    printf("{\"name\":\"%s\",\"unit\":\"ns\",\"repetitions\":%u,\"ops\":%u,\"samples_ns\":[", name, reps, data->edit_count);
    if (out) fprintf(out, "{\"name\":\"%s\",\"unit\":\"ns\",\"repetitions\":%u,\"ops\":%u,\"samples_ns\":[", name, reps, data->edit_count);
    for (U32 i = 0; i < data->edit_count; i++) {
        U64 vals[21];
        for (U32 r = 0; r < reps; r++) vals[r] = samples[(U64)r * data->edit_count + i];
        for (U32 a = 1; a < reps; a++) {
            U64 key = vals[a];
            U32 b = a;
            while (b > 0 && vals[b - 1] > key) {
                vals[b] = vals[b - 1];
                b--;
            }
            vals[b] = key;
        }
        if (i) {
            printf(",");
            if (out) fprintf(out, ",");
        }
        printf("[");
        if (out) fprintf(out, "[");
        for (U32 r = 0; r < reps; r++) {
            if (r) {
                printf(",");
                if (out) fprintf(out, ",");
            }
            printf("%llu", (unsigned long long)vals[r]);
            if (out) fprintf(out, "%llu", (unsigned long long)vals[r]);
        }
        printf("]");
        if (out) fprintf(out, "]");
    }
    printf("]}\n");
    if (out) {
        fprintf(out, "]}\n");
        fclose(out);
    }
}

static const char* take_fixture_arg(int* argc, char** argv) {
    for (int i = 1; i < *argc; i++) {
        const char* arg = argv[i];
        U64 n = (U64)strlen(arg);
        if (n > 5 && strcmp(arg + n - 5, ".json") == 0) {
            for (int j = i; j + 1 < *argc; j++) argv[j] = argv[j + 1];
            (*argc)--;
            return arg;
        }
    }
    return nullptr;
}

int main(int argc, char** argv) {
    const char* fixture = take_fixture_arg(&argc, argv);
    BenchData thousand{};
    BenchData twenty{};
    bool want_thousand = !fixture || strstr(fixture, "edits-1000.json");
    bool want_twenty = !fixture || strstr(fixture, "edits-20k-multiline-deletes.json");
    if (want_thousand && load_named(&thousand, fixture && want_thousand ? fixture : "bench/edits-1000.json")) report_memory("textdoc-1000-edits", &thousand);
    if (want_twenty && load_named(&twenty, fixture && want_twenty ? fixture : "bench/edits-20k-multiline-deletes.json")) report_memory("textdoc-20k-multiline-deletes", &twenty);
    ::benchmark::Initialize(&argc, argv);
    if (::benchmark::ReportUnrecognizedArguments(argc, argv)) return 1;
    ::benchmark::RunSpecifiedBenchmarks();
    ::benchmark::Shutdown();
    if (thousand.edit_count) dump_latencies("textdoc-1000-edits", "bench/latency-textdoc-1000.json", &thousand);
    if (twenty.edit_count) dump_latencies("textdoc-20k-multiline-deletes", "bench/latency-textdoc-20k.json", &twenty);
    return 0;
}
