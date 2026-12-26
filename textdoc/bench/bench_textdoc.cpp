#include "textdoc/json.hpp"
#include "textdoc/state.hpp"
#include "textdoc/store.hpp"

#include <benchmark/benchmark.h>
#include <fcntl.h>
#include <sys/mman.h>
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
};

static Position read_pos(JsonValue* obj) {
    Position p{0, 0};
    if (!obj) return p;
    p.line = json_i64(obj, "line", 0);
    p.character = json_i64(obj, "character", 0);
    return p;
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
    return data->edit_count == 1000;
}

static U64 apply_once(const BenchData* data) {
    ArcState* state = arc_state_create();
    store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, data->initial, data->initial_bytes, data->initial_bytes);
    for (U32 i = 0; i < data->edit_count; i++) {
        const BenchEdit* edit = &data->edits[i];
        if (edit->full) store_change_full(state, TextDocId{1}, Version{(I32)i + 1}, edit->text, edit->bytes);
        else store_change_range(state, TextDocId{1}, Version{(I32)i + 1}, edit->range, edit->text, edit->bytes);
    }
    U64 n = store_bytes(state, TextDocId{1});
    arc_state_destroy(state);
    return n;
}

class TextdocBench : public benchmark::Fixture {
public:
    BenchData data{};
    void SetUp(const benchmark::State&) override {
        if (data.edit_count == 1000) return;
        if (!load_edits(&data, "bench/edits-1000.json")) load_edits(&data, "../bench/edits-1000.json");
    }
};

BENCHMARK_DEFINE_F(TextdocBench, ThousandEdits)(benchmark::State& state) {
    if (data.edit_count != 1000) {
        state.SkipWithError("missing bench/edits-1000.json");
        return;
    }
    U64 checksum = 0;
    for (auto _ : state) checksum += apply_once(&data);
    state.SetItemsProcessed(state.iterations() * (I64)data.edit_count);
    benchmark::DoNotOptimize(checksum);
}

BENCHMARK_REGISTER_F(TextdocBench, ThousandEdits)->Unit(benchmark::kMillisecond);

int main(int argc, char** argv) {
    ::benchmark::Initialize(&argc, argv);
    if (::benchmark::ReportUnrecognizedArguments(argc, argv)) return 1;
    ::benchmark::RunSpecifiedBenchmarks();
    ::benchmark::Shutdown();
    return 0;
}
