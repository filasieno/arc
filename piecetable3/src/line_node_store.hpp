#pragma once

#include "piecetable3/line_node.hpp"
#include "text_node_hdl_pool_store.hpp"

namespace piecetable3 {

constexpr U32 kTextSliceBytes = 48u;
constexpr U32 kTextInlineBytes = 48u;
constexpr U32 kTextRopeBytes = 80u;
constexpr U32 kLineVec4Bytes = 128u;
constexpr U32 kLineVec8Bytes = 256u;
constexpr U32 kLineVec16Bytes = 512u;
constexpr U8 kTextRopeLeafFlag = 1u;
constexpr U32 kLineTreeMaxDepth = 64u;

struct TextSlice {
    TextNodeHeader header;
    TextRecId rec;
    U32 offset;
    U32 size;
    U32 units;
    U8 eol;
    U8 flags;
    U16 pad0;
    U32 refs;
    U32 pad1;
};

struct TextInline {
    TextNodeHeader header;
    U8 eol;
    U8 len;
    U16 units;
    U8 bytes[16];
    U32 refs;
    U8 pad[8];
};

struct TextLeafNode {
    TextNodeHeader header;
    U32 units;
    U32 height;
    LineLink child[3];
    U8 pad[8];
};

struct TextInternalNode {
    TextNodeHeader header;
    U32 units;
    U32 height;
    LineLink child[3];
    U8 pad[8];
};

struct LineVec4Node {
    TextNodeHeader header;
    U8 cls;
    U8 count;
    U16 pad0;
    U32 units;
    U32 lines;
    U32 pad1;
    LineLink links[4];
    U8 pad2[32];
};

struct LineVec8Node {
    TextNodeHeader header;
    U8 cls;
    U8 count;
    U16 pad0;
    U32 units;
    U32 lines;
    U32 pad1;
    LineLink links[8];
    U8 pad2[96];
};

struct LineVec16Node {
    TextNodeHeader header;
    U8 cls;
    U8 count;
    U16 pad0;
    U32 units;
    U32 lines;
    U32 pad1;
    LineLink links[16];
    U8 pad2[224];
};

struct LineVec4InnerNode {
    TextNodeHeader header;
    U8 cls;
    U8 count;
    U16 pad0;
    U32 units;
    U32 lines;
    U32 pad1;
    LineLink links[4];
    U8 pad2[32];
};

struct LineVec8InnerNode {
    TextNodeHeader header;
    U8 cls;
    U8 count;
    U16 pad0;
    U32 units;
    U32 lines;
    U32 pad1;
    LineLink links[8];
    U8 pad2[96];
};

struct LineVec16InnerNode {
    TextNodeHeader header;
    U8 cls;
    U8 count;
    U16 pad0;
    U32 units;
    U32 lines;
    U32 pad1;
    LineLink links[16];
    U8 pad2[224];
};

static_assert(sizeof(TextNodeHeader) == 16u);
static_assert(sizeof(LineLink) == 16u);
static_assert(sizeof(TextSlice) == 48u);
static_assert(sizeof(TextInline) == 48u);
static_assert(sizeof(TextLeafNode) == 80u);
static_assert(sizeof(TextInternalNode) == 80u);
static_assert(sizeof(LineVec4Node) == 128u);
static_assert(sizeof(LineVec8Node) == 256u);
static_assert(sizeof(LineVec16Node) == 512u);
static_assert(sizeof(LineVec4InnerNode) == 128u);
static_assert(sizeof(LineVec8InnerNode) == 256u);
static_assert(sizeof(LineVec16InnerNode) == 512u);

}
