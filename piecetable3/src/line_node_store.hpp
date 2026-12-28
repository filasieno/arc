#pragma once

#include "line_node.hpp"
#include "segment_record_store.hpp"

namespace piecetable3 {

constexpr U32 kLineTreeMaxDepth = 64u;
constexpr U32 kLineRopeMaxSlices = 4096u;
constexpr U32 kLineVecMaxLines = 16384u;
constexpr U32 kLineVecCap = 16u;
constexpr U32 kLineSliceBytes = 16u;

struct LineHeightFrame {
    U32 node;
    U32 depth;
};

struct LineRopePath {
    U32 node[kLineTreeMaxDepth];
    U32 child[kLineTreeMaxDepth];
    U32 depth;
};

struct LineRopeCheckFrame {
    U32 node;
    U32 depth;
};

struct LineVecCheckFrame {
    U32 node;
    U32 depth;
    U8 is_root;
    U8 next;
    U8 entered;
};

struct LineVecPath {
    U32 node[kLineTreeMaxDepth];
    U32 child[kLineTreeMaxDepth];
    U32 depth;
};

}
