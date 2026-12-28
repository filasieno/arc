#pragma once

#include "ecs/arena.hpp"
#include "segment_pool.hpp"
#include "text_node_hdl_pool.hpp"
#include "piecetable3/types.hpp"
#include "text_node_hdl_pool_store.hpp"
#include "segment_record.hpp"

namespace piecetable3 {

struct TextDocumentSystem;

enum TextLinkKind : U8 {
    TextLinkNone = 0,
    TextLinkSlice = 2,
    TextLinkNode2 = 3,
    TextLinkNode3 = 4,
};

struct TextLink {
    U8 kind;
    U8 eol;
    U16 aux;
    U32 units;
    U32 leaves;
    TextNodeHdl target;
    U32 pad;
};

struct TextRopeRec {
    TextNodeHdl root;
    U32 gen;
    U32 live;
    U32 next_free;
    U32 units;
    U32 persist;
    U32 write_version;
    U32 versions;
    U32 ver_head;
};

struct TextRopeVer {
    TextNodeHdl root;
    U32 version;
    U32 units;
    U32 prev;
    U32 next;
    U32 next_free;
    U32 gen;
    U32 live;
};

struct TextRopeTable {
    pe::EcsArena* arena;
    U32 cap;
    U32 used;
    U32 free;
    U32 slots;
    U32 free_head;
};

struct TextRopeVerTable {
    pe::EcsArena* arena;
    U32 cap;
    U32 used;
    U32 free;
    U32 slots;
    U32 free_head;
};

struct FramePath {
    TextNodeHdl node;
    U32 child;
};

constexpr U32 kFramePathMax = 128;

struct TextRopePath {
    FramePath* frames;
    U32 depth;
};

constexpr U64 text_rope_default_extent() { return 4096; }

constexpr U64 text_rope_ver_default_extent() { return 4096; }

constexpr U32 text_rope_none_index() { return 0xffffffffu; }

constexpr U32 text_rope_reserved_index() { return 0; }

constexpr U32 text_rope_inline_max() { return 16; }

bool text_rope_table_init(TextRopeTable* table, pe::EcsArena* arena);
bool text_rope_ver_table_init(TextRopeVerTable* table, pe::EcsArena* arena);
bool text_rope_table_check_invariants(ArcState* state, char* err, U32 err_cap);
bool text_rope_ver_table_check_invariants(ArcState* state, char* err, U32 err_cap);
TextNodeHdl text_rope_hdl_from_v(TextDocumentSystem* sys, U32 v);
U8* text_rope_node_bytes(TextDocumentSystem* sys, TextNodeHdl hdl);
U32 text_rope_link_units(TextDocumentSystem* sys, TextLink link);
U32 text_rope_link_leaves(TextDocumentSystem* sys, TextLink link);
U32 text_rope_child_count(TextDocumentSystem* sys, TextNodeHdl node);
TextNodeHdl text_rope_child(TextDocumentSystem* sys, TextNodeHdl node, U32 index);
U8 text_rope_kind(TextDocumentSystem* sys, TextNodeHdl node);
bool text_rope_check_root(TextDocumentSystem* sys, TextNodeHdl root, U32 units, char* err, U32 err_cap);
bool text_document_system_boot(TextDocumentSystem* sys);
void text_document_system_shutdown(TextDocumentSystem* sys);

}
