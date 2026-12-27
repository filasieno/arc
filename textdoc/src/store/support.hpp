#pragma once

#include "store/types.hpp"

namespace textdoc {

Store* S(ArcState* state);
Arena* temp_arena(Store* store);
inline void set_u32(U8* p, U32 v) { __builtin_memcpy(p, &v, 4); }
inline U32 get_u32(const U8* p) { U32 v; __builtin_memcpy(&v, p, 4); return v; }
inline void set_u64(U8* p, U64 v) { __builtin_memcpy(p, &v, 8); }
inline U64 get_u64(const U8* p) { U64 v; __builtin_memcpy(&v, p, 8); return v; }
U8* node_bytes(Store* store, NodeId id);
void ensure_node_gc(Store* store, U32 cap);
void shade_node(Store* store, NodeId id);
NodeId alloc_node(Store* store);
NodeId writable(Store* store, NodeId id);
Doc* find_doc(Store* store, TextDocId id);
void doc_init_roots(Doc* doc);
Root* doc_head(Doc* doc);
Root* doc_tail(Doc* doc);
DocVer* current(Doc* doc);
DocVer* find_ver(Doc* doc, Version version);
void free_root(Store* store, Root* root);
DocVer* append_root(Store* store, Doc* doc);
void clear_roots(Store* store, Doc* doc);
void write_piece(U8* e, const Piece& p);
Piece read_piece(const U8* e);
Piece make_piece(Store* store, RecordId rec, U32 start, U32 end);
Piece make_inline_piece(const U8* text, U32 bytes);
Piece slice_piece(Store* store, Piece piece, U32 start, U32 end);
Piece piece_prefix_units(Store* store, TextDocId doc, Version version, Piece piece, U64 units);
Piece piece_suffix_units(Store* store, TextDocId doc, Version version, Piece piece, U64 units);
const U8* piece_text(Store* store, const Piece& piece, U64* bytes);
U32 merge_inline_pieces(Store* store, TextDocId doc, Version version, const Piece* pieces, U32 count, Piece* out);
void scan_text_lines(const U8* text, U64 bytes, LineLeaf* lines, U64* line_count, U64* units_out);
U32 balanced_groups(U32 count, U32 cap, U32 min);
void path_writable(Store* store, Path* path);
U64 copy_units(Store* store, DocVer* ver, U64 start_u, U64 end_u, U8* out, U64 cap);
U8 unit_byte_at(Store* store, DocVer* ver, U64 offset, U8* out);
U64 ver_bytes_of_pieces(Store* store, NodeId root);
void retain_tree_records(Store* store, NodeId root);
void retain_tree_records_unique(Store* store, NodeId root, U8* seen);
void release_tree_records(Store* store, NodeId root);
void retain_page(Store* store, PageId id);
void release_page(Store* store, PageId id);
void release_record_ref(Store* store, RecordId id);
const U8* page_bytes(Store* store, DocVer* ver, U64* bytes);
U32 page_cap_for(U64 bytes);
PageId alloc_page_for_demote(Store* store, TextDocId doc, Version version, const U8* text, U64 bytes);
U32 make_records_from_text(Store* store, TextDocId doc, Version version, const U8* text, U64 bytes, Piece* pieces, U32 piece_cap);
bool publish_from_text(Store* store, Doc* doc, Version version, const U8* text, U64 bytes);
I64 clamp_offset_ver(Store* store, DocVer* ver, Position position);
void add_report(Store* store, EditReport report);
#ifdef TEXTDOC_DEBUG_SLOW
void debug_slow_check(ArcState* state, TextDocId id, const char* when);
#endif
bool doc_current_is_last(Doc* doc);

}
