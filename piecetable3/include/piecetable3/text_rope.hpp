#pragma once

#include "piecetable3/state.hpp"
#include "piecetable3/text_rec.hpp"
#include "piecetable3/types.hpp"

namespace piecetable3 {

TextRopeId text_system_rope_none();
bool text_system_rope_is_none(TextRopeId id);
TextRopeId text_system_rope_create(TextSystem* sys);
TextRopeId text_system_rope_from_bytes(TextSystem* sys, const void* bytes, U32 len);
TextRopeId text_system_rope_from_slice(TextSystem* sys, TextRecId rec, U32 start, U32 len);
bool text_system_rope_free(TextSystem* sys, TextRopeId id);
bool text_system_rope_live(TextSystem* sys, TextRopeId id);
U32 text_system_rope_units(TextSystem* sys, TextRopeId id);
U32 text_system_rope_leaves(TextSystem* sys, TextRopeId id);
U32 text_system_rope_height(TextSystem* sys, TextRopeId id);
U32 text_system_rope_read(TextSystem* sys, TextRopeId id, U32 off, void* out, U32 out_size);
bool text_system_rope_insert(TextSystem* sys, TextRopeId id, U32 off, const void* bytes, U32 len);
bool text_system_rope_delete(TextSystem* sys, TextRopeId id, U32 off, U32 len);
bool text_system_rope_insert_leaf(TextSystem* sys, TextRopeId id, U32 leaf_index, const void* bytes, U32 len);
bool text_system_rope_delete_leaf(TextSystem* sys, TextRopeId id, U32 leaf_index);
bool text_system_rope_check(TextSystem* sys, TextRopeId id, char* err, U32 err_cap);
bool text_system_rope_set_persist(TextSystem* sys, TextRopeId id);
U32 text_system_rope_version(TextSystem* sys, TextRopeId id);
U32 text_system_rope_versions(TextSystem* sys, TextRopeId id);
bool text_system_rope_publish(TextSystem* sys, TextRopeId id);
U32 text_system_rope_version_units(TextSystem* sys, TextRopeId id, U32 version);
U32 text_system_rope_version_read(TextSystem* sys, TextRopeId id, U32 version, U32 off, void* out, U32 out_size);
TextNodeHdl text_system_rope_root(TextSystem* sys, TextRopeId id);
TextNodeHdl text_system_rope_version_root(TextSystem* sys, TextRopeId id, U32 version);
TextRecId text_system_rec_alloc(TextSystem* sys, U64 size);
U64 text_system_rec_write(TextSystem* sys, TextRecId id, U64 off, const void* in, U64 in_size);
U64 text_system_rec_read(TextSystem* sys, TextRecId id, U64 off, void* out, U64 out_size);
U64 text_system_rec_size(TextSystem* sys, TextRecId id);

}
