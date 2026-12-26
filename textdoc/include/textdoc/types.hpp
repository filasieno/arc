#pragma once

#include <stdint.h>

namespace textdoc {

using U8 = uint8_t;
using U16 = uint16_t;
using U32 = uint32_t;
using U64 = uint64_t;
using I32 = int32_t;
using I64 = int64_t;

static constexpr U64 kMaxDocBytes = 4ull * 1024ull * 1024ull * 1024ull;
static constexpr U32 kNodeBytes = 512;
static constexpr U32 kSegmentBytes = 64 * 1024;

struct TextDocId { U32 v; };
struct Version { I32 v; };
struct NodeId { U32 v; };
struct RecordId { U32 v; };
struct SegmentId { U32 v; };

enum class Encoding : U8 { Utf16 = 0, Utf8 = 1, Utf32 = 2 };

struct Position { I64 line; I64 character; };
struct Range { Position start; Position end; };

}