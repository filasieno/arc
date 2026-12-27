#pragma once

#include "textdoc/state.hpp"
#include "textdoc/types.hpp"

namespace textdoc {

struct Store;

Store* store_create(ArcState* state);
bool store_open(ArcState* state, TextDocId id, Version version, Encoding encoding, const U8* text, U64 bytes, U64 declared_size);
PieceId store_piece_alloc(ArcState* state, TextDocId id, U64 bytes);
U8* store_piece_data(ArcState* state, PieceId piece, U64* bytes);
bool store_change_piece(ArcState* state, TextDocId id, Version version, Range range, PieceId piece);
bool store_load_file(ArcState* state, TextDocId id, Version version, Encoding encoding, const char* path);
bool store_change_full(ArcState* state, TextDocId id, Version version, const U8* text, U64 bytes);
bool store_change_range(ArcState* state, TextDocId id, Version version, Range range, const U8* text, U64 bytes);
bool store_close(ArcState* state, TextDocId id);
bool store_save(ArcState* state, TextDocId id);
Status store_commit(ArcState* state, TextDocId id);
bool store_has(ArcState* state, TextDocId id);
Version store_version(ArcState* state, TextDocId id);
U64 store_line_count(ArcState* state, TextDocId id);
U64 store_get_text(ArcState* state, TextDocId id, U8* out, U64 cap);
U64 store_get_text_range(ArcState* state, TextDocId id, Range range, U8* out, U64 cap);
Position store_position_at(ArcState* state, TextDocId id, I64 offset);
I64 store_offset_at(ArcState* state, TextDocId id, Position position);
Range store_line_range(ArcState* state, TextDocId id, I64 line);
U64 store_eol(ArcState* state, TextDocId id, I64 line, U8* out, U64 cap);
void store_collect(ArcState* state, TextDocId id, Version version);
void store_collect_all(ArcState* state, TextDocId id);
void store_gc_begin(ArcState* state);
U32 store_gc_step(ArcState* state, U32 budget);
bool store_gc_pending(ArcState* state);
bool store_current_nodes_mutable(ArcState* state, TextDocId id);
DocForm store_form(ArcState* state, TextDocId id);
U64 store_bytes(ArcState* state, TextDocId id);
U64 store_units(ArcState* state, TextDocId id);
bool store_snapshot_first(ArcState* state, TextDocId id, Version version, Chunk* chunk, PieceId* cursor);
bool store_snapshot_next(ArcState* state, TextDocId id, Version version, Chunk* chunk, PieceId* cursor);
bool store_piece_first(ArcState* state, TextDocId id, Version version, PieceCursor* cursor, PieceView* view);
bool store_piece_next(ArcState* state, TextDocId id, Version version, PieceCursor* cursor, PieceView* view);
bool store_piece_seek(ArcState* state, TextDocId id, Version version, U64 units, PieceCursor* cursor, PieceView* view);
bool store_line_first(ArcState* state, TextDocId id, Version version, LineCursor* cursor, LineView* view);
bool store_line_next(ArcState* state, TextDocId id, Version version, LineCursor* cursor, LineView* view);
bool store_line_seek(ArcState* state, TextDocId id, Version version, U64 line, LineCursor* cursor, LineView* view);
U32 store_edit_report_count(ArcState* state);
EditReport store_edit_report(ArcState* state, U32 index);
bool store_version_text_eq(ArcState* state, TextDocId id, Version version, const U8* text, U64 bytes);
PageId store_page_id(ArcState* state, TextDocId id, Version version);
Version store_page_version(ArcState* state, TextDocId id, Version version);
TextRootId store_piece_root(ArcState* state, TextDocId id, Version version);
TextRootId store_line_root(ArcState* state, TextDocId id, Version version);
bool store_stats(ArcState* state, TextDocId id, StoreStats* stats);
bool store_check_invariants(ArcState* state, TextDocId id, char* err, U64 err_cap);
bool store_check_tree_invariants(ArcState* state, TextDocId id, char* err, U64 err_cap);
TextDocId store_record_doc(ArcState* state, RecordId record);

}
