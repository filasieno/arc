#pragma once

#include "textdoc/arena.hpp"
#include "textdoc/types.hpp"

namespace textdoc {

struct Store;

Store* store_create(Arena* arena);
bool store_open(Store* store, TextDocId id, Version version, Encoding encoding, const U8* text, U64 bytes, U64 declared_size);
bool store_change_full(Store* store, TextDocId id, Version version, const U8* text, U64 bytes);
bool store_change_range(Store* store, TextDocId id, Version version, Range range, const U8* text, U64 bytes);
bool store_close(Store* store, TextDocId id);
bool store_has(Store* store, TextDocId id);
Version store_version(Store* store, TextDocId id);
U64 store_line_count(Store* store, TextDocId id);
U64 store_get_text(Store* store, TextDocId id, U8* out, U64 cap);
U64 store_get_text_range(Store* store, TextDocId id, Range range, U8* out, U64 cap);
Position store_position_at(Store* store, TextDocId id, I64 offset);
I64 store_offset_at(Store* store, TextDocId id, Position position);
Range store_line_range(Store* store, TextDocId id, I64 line);
U64 store_eol(Store* store, TextDocId id, I64 line, U8* out, U64 cap);
void store_collect(Store* store, TextDocId id, Version version);
void store_collect_all(Store* store, TextDocId id);

}
