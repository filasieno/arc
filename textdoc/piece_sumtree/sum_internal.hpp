#pragma once

#include "piece_sumtree/config.hpp"
#include "textdoc/state.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"

namespace textdoc {

struct LineMark {
    U32 breaks;
    U8 starts_lf;
    U8 ends_cr;
    U8 present;
};

struct SumPiece {
    U32 buf;
    U32 start;
    U32 end;
    U32 units;
    U8 embed_len;
    U8 embed[9];
};

struct TextBuf {
    U8* data;
    U32* line_starts;
    U32* line_units;
    U64 bytes;
    U64 units;
    U32 line_count;
    U32 refs;
    Version version;
    TextDocId doc;
    U8 indexed;
};

struct PageSlot {
    Version version;
    U32 cap;
    U64 bytes;
    U32 buf;
    U32 refs;
    U8 live;
};

struct DocVer {
    Version version;
    DocForm form;
    U32 page_cap;
    PageId page;
    NodeId piece_root;
    NodeId line_root;
    U64 units;
    U64 bytes;
    U64 line_count;
    U8 live;
};

struct Root {
    Root* prev;
    Root* next;
    DocVer ver;
};

struct Doc {
    TextDocId id;
    Encoding encoding;
    Root sentinel;
    U32 ver_count;
    U8 open;
    U8 saved;
};

struct SumPathFrame {
    NodeId node;
    U32 child;
};

struct SumPath {
    SumPathFrame frames[kSumPathMax];
    U32 depth;
};

struct Store {
    ArcState* state;
    Arena* arena;
    U8* nodes;
    U32 node_count;
    U32 node_cap;
    U32* node_free;
    U32 node_free_count;
    U32 node_free_cap;
    TextBuf* bufs;
    U32 buf_count;
    U32 buf_cap;
    PageSlot* pages;
    U32 page_count;
    U32 page_cap;
    Doc* docs;
    U32 doc_count;
    U32 doc_cap;
    EditReport* reports;
    U32 report_count;
    U32 report_cap;
    U8* node_color;
    U8* node_mutable;
    U32 node_color_cap;
    U32* grey;
    U32 grey_count;
    U32 grey_cap;
    U32* node_version;
    U32 node_version_cap;
    GcPhase gc_phase;
    U32 sweep_node;
    U32 sweep_buf;
    Version write_version;
    Version last_version;
    U32 write_gen;
    U8 persist;
    Root* root_free;
    U32 add_buf;
    U32 add_used;
};

inline void set_u16(U8* p, U16 v) { __builtin_memcpy(p, &v, 2); }
inline U16 get_u16(const U8* p) { U16 v; __builtin_memcpy(&v, p, 2); return v; }
inline void set_u32(U8* p, U32 v) { __builtin_memcpy(p, &v, 4); }
inline U32 get_u32(const U8* p) { U32 v; __builtin_memcpy(&v, p, 4); return v; }
inline void set_u64(U8* p, U64 v) { __builtin_memcpy(p, &v, 8); }
inline U64 get_u64(const U8* p) { U64 v; __builtin_memcpy(&v, p, 8); return v; }

Store* S(ArcState* state);
Arena* temp_arena(Store* store);
U8* sum_node_bytes(Store* store, NodeId id);
NodeId sum_alloc_node(Store* store);
NodeId sum_writable(Store* store, NodeId id);
void sum_path_writable(Store* store, SumPath* path);
Doc* find_doc(Store* store, TextDocId id);
void doc_init_roots(Doc* doc);
Root* doc_head(Doc* doc);
Root* doc_tail(Doc* doc);
DocVer* current(Doc* doc);
DocVer* find_ver(Doc* doc, Version version);
DocVer* append_root(Store* store, Doc* doc);
void clear_roots(Store* store, Doc* doc);
bool doc_current_is_last(Doc* doc);
U32 buf_alloc(Store* store, TextDocId doc, const U8* data, U64 bytes, Version version);
U32 buf_alloc_empty(Store* store, TextDocId doc, U64 bytes, Version version);
void buf_index(Store* store, U32 id);
bool publish_from_buf(Store* store, Doc* doc, Version version, U32 buf);
void buf_retain(Store* store, U32 id);
void buf_release(Store* store, U32 id);
const U8* buf_bytes(Store* store, U32 id, U64* bytes);
void fill_line_starts(Store* store, TextBuf* buf);
U8 utf8_needs_replace(const U8* text, U64 bytes);
U64 buf_units_at_byte(Store* store, U32 buf, U32 byte);
U32 sum_piece_break_count(Store* store, const SumPiece& piece);
U8 sum_piece_break_at(Store* store, const SumPiece& piece, U32 index, U64* local_units, U8* eol_len, U8* eol0, U8* eol1);
SumPiece make_buf_piece(Store* store, U32 buf, U32 start, U32 end);
SumPiece make_embed_piece(const U8* text, U32 bytes);
const U8* sum_piece_text(Store* store, const SumPiece& piece, U64* bytes);
SumPiece slice_sum_piece(Store* store, SumPiece piece, U32 start, U32 end);
SumPiece piece_prefix_units(Store* store, TextDocId doc, Version version, SumPiece piece, U64 units);
SumPiece piece_suffix_units(Store* store, TextDocId doc, Version version, SumPiece piece, U64 units);
U32 merge_embed_pieces(Store* store, TextDocId doc, Version version, const SumPiece* pieces, U32 count, SumPiece* out);
LineMark mark_combine(LineMark a, LineMark b);
LineMark text_mark(const U8* s, U64 n);
LineMark piece_mark(Store* store, const SumPiece& piece);
LineMark node_mark(const U8* n);
void node_mark_write(U8* n, LineMark m);
void leaf_write(Store* store, NodeId id, const SumPiece* pieces, U32 count);
U32 leaf_read(Store* store, NodeId id, SumPiece* out, U32 cap);
SumPiece leaf_piece(Store* store, NodeId id, U32 index);
NodeId make_leaf(Store* store, const SumPiece* pieces, U32 count);
NodeId make_internal(Store* store, const NodeId* children, U32 count);
void refresh_internal(Store* store, NodeId id);
U32 internal_child_id(Store* store, NodeId id, U32 index);
U64 internal_child_units(Store* store, NodeId id, U32 index);
void internal_set_child(Store* store, NodeId id, U32 index, NodeId child);
void release_leaf_bufs(Store* store, NodeId id);
void retain_leaf_bufs(Store* store, NodeId id);
NodeId build_tree_from_pieces(Store* store, const SumPiece* pieces, U32 count);
U32 piece_count_of(Store* store, NodeId root);
U64 piece_units_of(Store* store, NodeId root);
U64 piece_bytes_of(Store* store, NodeId root);
U32 piece_breaks_of(Store* store, NodeId root);
U64 piece_line_count_of(Store* store, NodeId root);
NodeId piece_replace_units(Store* store, TextDocId doc, NodeId root, U64 start, U64 end, const SumPiece* added, U32 added_count);
bool piece_iter_first(Store* store, NodeId root, PieceCursor* cursor, PieceView* view);
bool piece_iter_next(Store* store, PieceCursor* cursor, PieceView* view);
bool piece_iter_seek(Store* store, NodeId root, U64 units, PieceCursor* cursor, PieceView* view);
bool piece_at_index(Store* store, NodeId root, U32 index, SumPiece* out);
const U8* piece_bytes_at(Store* store, NodeId root, U32 index, U64* bytes);
bool line_at(Store* store, NodeId root, U64 line, U64* start, U64* content, U8* eol_len, U8* eol0, U8* eol1);
U64 line_of_offset(Store* store, NodeId root, U64 offset, U64* line_start);
U64 copy_units(Store* store, DocVer* ver, U64 start_u, U64 end_u, U8* out, U64 cap);
U8 unit_byte_at(Store* store, DocVer* ver, U64 offset, U8* out);
I64 clamp_offset_ver(Store* store, DocVer* ver, Position position);
U32 page_cap_for(U64 bytes);
PageId alloc_page(Store* store, TextDocId doc, Version version, const U8* text, U64 bytes);
void retain_page(Store* store, PageId id);
void release_page(Store* store, PageId id);
const U8* page_bytes(Store* store, DocVer* ver, U64* bytes);
bool publish_from_text(Store* store, Doc* doc, Version version, const U8* text, U64 bytes);
void add_report(Store* store, EditReport report);
void retain_tree_bufs(Store* store, NodeId root);
const U8* leaf_piece_bytes(Store* store, NodeId id, U32 index, U64* bytes);
U32 sum_make_insert_pieces(Store* store, TextDocId doc, Version version, const U8* text, U64 bytes, SumPiece* out, U32 cap);
#ifdef TEXTDOC_DEBUG_SLOW
void debug_slow_check(ArcState* state, TextDocId id, const char* when);
#endif

}
