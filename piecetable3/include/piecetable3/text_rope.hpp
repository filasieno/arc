#pragma once

#include "piecetable3/state.hpp"
#include "piecetable3/text_rec.hpp"
#include "piecetable3/types.hpp"

namespace piecetable3 {

TextRopeId text_system_rope_none();
bool text_system_rope_is_none(TextRopeId id);
TextRopeId text_system_rope_create(TextDocumentSystem* sys);
TextRecId text_system_rope_build_rec(TextDocumentSystem* sys, const void* bytes, U32 len);
TextRopeId text_system_rope_from_rec(TextDocumentSystem* sys, TextRecId rec);
TextRopeId text_system_rope_from_slice(TextDocumentSystem* sys, TextRecId rec, U32 start, U32 len);
bool text_system_rope_free(TextDocumentSystem* sys, TextRopeId id);
bool text_system_rope_live(TextDocumentSystem* sys, TextRopeId id);
U32 text_system_rope_units(TextDocumentSystem* sys, TextRopeId id);
U32 text_system_rope_leaves(TextDocumentSystem* sys, TextRopeId id);
U32 text_system_rope_height(TextDocumentSystem* sys, TextRopeId id);
U32 text_system_rope_read(TextDocumentSystem* sys, TextRopeId id, U32 off, void* out, U32 out_size);
bool text_system_rope_insert(TextDocumentSystem* sys, TextRopeId id, U32 off, TextRecId rec);
bool text_system_rope_update(TextDocumentSystem* sys, TextRopeId id, U32 off, U32 len, TextRecId rec);
bool text_system_rope_delete(TextDocumentSystem* sys, TextRopeId id, U32 off, U32 len);
bool text_system_rope_insert_leaf(TextDocumentSystem* sys, TextRopeId id, U32 leaf_index, TextRecId rec, U32 start, U32 len);
bool text_system_rope_delete_leaf(TextDocumentSystem* sys, TextRopeId id, U32 leaf_index);
bool text_system_rope_check(TextDocumentSystem* sys, TextRopeId id, char* err, U32 err_cap);
bool text_system_rope_set_persist(TextDocumentSystem* sys, TextRopeId id);
U32 text_system_rope_version(TextDocumentSystem* sys, TextRopeId id);
U32 text_system_rope_versions(TextDocumentSystem* sys, TextRopeId id);
bool text_system_rope_publish(TextDocumentSystem* sys, TextRopeId id);
U32 text_system_rope_version_units(TextDocumentSystem* sys, TextRopeId id, U32 version);
U32 text_system_rope_version_read(TextDocumentSystem* sys, TextRopeId id, U32 version, U32 off, void* out, U32 out_size);
TextNodeHdl text_system_rope_root(TextDocumentSystem* sys, TextRopeId id);
TextNodeHdl text_system_rope_version_root(TextDocumentSystem* sys, TextRopeId id, U32 version);
TextRecId text_system_rec_alloc(TextDocumentSystem* sys, U64 size);
U64 text_system_rec_write(TextDocumentSystem* sys, TextRecId id, U64 off, const void* in, U64 in_size);
U64 text_system_rec_read(TextDocumentSystem* sys, TextRecId id, U64 off, void* out, U64 out_size);
U64 text_system_rec_size(TextDocumentSystem* sys, TextRecId id);

}
