#pragma once

#include "piecetable3/state.hpp"
#include "piecetable3/text_doc.hpp"
#include "piecetable3/text_document_system.hpp"
#include "piecetable3/text_rec.hpp"
#include "piecetable3/text_node_hdl_pool.hpp"
#include "piecetable3/types.hpp"

namespace piecetable3 {

struct TextRange {
    I64 start_line;
    I64 start_char;
    I64 end_line;
    I64 end_char;
};

struct TextPos {
    I64 line;
    I64 character;
};

U32 text_system_max_lines(ArcState* state);
TextDocId text_system_open(ArcState* state, const U8* text, U64 bytes, U32 version);
bool text_system_close(ArcState* state, TextDocId id);
bool text_system_change_full(ArcState* state, TextDocId id, const U8* text, U64 bytes, U32 version);
bool text_system_change_range(ArcState* state, TextDocId id, TextRange range, const U8* text, U64 bytes, U32 version);
bool text_system_commit(ArcState* state, TextDocId id);
bool text_system_has(ArcState* state, TextDocId id);
U32 text_system_lsp_version(ArcState* state, TextDocId id);
U32 text_system_line_count(ArcState* state, TextDocId id);
U32 text_system_units(ArcState* state, TextDocId id);
U64 text_system_bytes(ArcState* state, TextDocId id);
U64 text_system_get_text(ArcState* state, TextDocId id, U8* out, U64 cap);
U64 text_system_get_text_version(ArcState* state, TextDocId id, U32 version, U8* out, U64 cap);
U64 text_system_get_range(ArcState* state, TextDocId id, TextRange range, U8* out, U64 cap);
TextPos text_system_position_at(ArcState* state, TextDocId id, I64 offset);
I64 text_system_offset_at(ArcState* state, TextDocId id, TextPos pos);
TextRange text_system_line_range(ArcState* state, TextDocId id, I64 line);
U32 text_system_eol(ArcState* state, TextDocId id, I64 line, U8* out, U32 cap);
TextNodeHdl text_system_tree(ArcState* state, TextDocId id);
TextRecId text_system_record(ArcState* state, TextDocId id);
bool text_system_tree_check(ArcState* state, TextDocId id, char* err, U32 err_cap);
void text_system_gc_begin(ArcState* state);
U32 text_system_gc_step(ArcState* state, U32 budget);
bool text_system_gc_pending(ArcState* state);
void text_system_collect(ArcState* state);
bool text_system_drop_old_versions(ArcState* state, TextDocId id);

}
