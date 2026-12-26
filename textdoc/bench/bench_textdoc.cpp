#include "textdoc/json.hpp"
#include "textdoc/state.hpp"
#include "textdoc/store.hpp"

#include <benchmark/benchmark.h>
#include <fcntl.h>
#include <stdio.h>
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

static constexpr U64 kTestArenaBytes = 10ull * 1024ull * 1024ull;

static ArcState* bench_state() {
    ArcState* state = arc_state_create_cap(kTestArenaBytes);
    arc_state_prefault(state);
    return state;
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

int main(int argc, char** argv) {
    BenchData thousand{};
    BenchData twenty{};
    if (load_named(&thousand, "bench/edits-1000.json")) report_memory("textdoc-1000-edits", &thousand);
    if (load_named(&twenty, "bench/edits-20k-multiline-deletes.json")) report_memory("textdoc-20k-multiline-deletes", &twenty);
    ::benchmark::Initialize(&argc, argv);
    if (::benchmark::ReportUnrecognizedArguments(argc, argv)) return 1;
    ::benchmark::RunSpecifiedBenchmarks();
    ::benchmark::Shutdown();
    return 0;
}
