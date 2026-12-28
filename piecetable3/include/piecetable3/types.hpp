#pragma once

#include <stdint.h>

namespace piecetable3 {

using U8 = uint8_t;
using U16 = uint16_t;
using U32 = uint32_t;
using U64 = uint64_t;
using I32 = int32_t;
using I64 = int64_t;

struct TextRecId {
    U32 v;
    U32 gen;
};

struct TextDocId {
    U32 v;
    U32 gen;
};

struct SegmentId {
    U32 v;
};

struct TextNodeHdl {
    U32 v;
    U32 gen;
};

struct LineVecId {
    U32 v;
    U32 gen;
};

struct LineRopeId {
    U32 v;
    U32 gen;
};

struct TextRopeId {
    U32 v;
    U32 gen;
};

struct ArcState;
struct TextDocumentSystem;

}
