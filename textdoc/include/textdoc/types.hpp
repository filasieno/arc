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
static constexpr U32 kPageCaps[7] = {128, 256, 512, 1024, 2048, 4096, 4096};

struct TextDocId { U32 v; };
struct Version { I32 v; };
struct NodeId { U32 v; };
struct RecordId { U32 v; };
struct SegmentId { U32 v; };
struct TextRootId { U32 v; };
struct PieceId { U32 v; };
struct PageId { U32 v; };

enum class Encoding : U8 { Utf16 = 0, Utf8 = 1, Utf32 = 2 };
enum class Status : U8 { Ok = 0, Failed = 1 };
enum class TextDocumentSyncKind : I32 { None = 0, Full = 1, Incremental = 2 };
enum class DocForm : U8 { Empty = 0, Page = 1, Tree = 2 };

struct Position { I64 line; I64 character; };
struct Range { Position start; Position end; };

struct TextDocumentIdentifier { TextDocId id; };
struct VersionedTextDocumentIdentifier { TextDocId id; Version version; };

struct TextDocumentItem {
    TextDocId id;
    Version version;
    Encoding encoding;
    const U8* text;
    U64 bytes;
    const char* language_id;
};

struct TextDocumentContentChangeEvent {
    Range range;
    U8 has_range;
    const U8* text;
    U64 bytes;
};

struct DidOpenTextDocumentParams { TextDocumentItem text_document; };
struct DidChangeTextDocumentParams {
    VersionedTextDocumentIdentifier text_document;
    TextDocumentContentChangeEvent* changes;
    U32 change_count;
};
struct DidCloseTextDocumentParams { TextDocumentIdentifier text_document; };
struct DidSaveTextDocumentParams {
    TextDocumentIdentifier text_document;
    const U8* text;
    U64 bytes;
    U8 has_text;
};

struct Cursor {
    U32 line;
    U32 column;
    U32 byte;
};

struct Piece {
    RecordId record;
    Cursor start;
    Cursor end;
    U64 unit_len;
    U32 line_feed_cnt;
    U8 inline_size;
    U8 inline_text[9];
};

struct PieceCursor {
    U32 index;
    U64 unit_offset;
    U32 depth;
    U32 node[32];
    U32 slot[32];
    U8 live;
};

struct LineCursor {
    U32 line;
    U64 unit_offset;
    U32 depth;
    U32 node[32];
    U32 slot[32];
    U8 live;
};

struct PieceView {
    Piece piece;
    const U8* bytes;
    U64 len;
    U64 unit_offset;
};

struct LineView {
    U64 content;
    U64 unit_offset;
    U8 eol_len;
    U8 eol0;
    U8 eol1;
};

struct Chunk {
    RecordId record;
    const U8* bytes;
    U64 len;
    Cursor start;
    Cursor end;
};

struct EditReport {
    Range range;
    U64 old_units;
    U64 new_units;
    I64 line_feed_delta;
};

struct StoreStats {
    Version version;
    DocForm form;
    U32 page_cap;
    U64 bytes;
    U64 units;
    U64 line_count;
    U64 lf_lf;
    U64 lf_cr;
    U64 lf_crlf;
    U64 max_line_units;
    U64 piece_count;
    U64 piece_units;
    U64 line_units;
    U64 line_nodes;
    PageId page;
    Version page_version;
    TextRootId piece_root;
    TextRootId line_root;
    U32 live_versions;
    U32 record_count;
    U32 live_records;
    U32 segment_count;
    U32 empty_segments;
    U32 collectible_records;
    U32 gc_white;
    U32 gc_grey;
    U32 gc_black;
    U32 mutable_nodes;
};

enum class GcColor : U8 { White = 0, Grey = 1, Black = 2 };
enum class GcPhase : U8 { Idle = 0, Mark = 1, SweepNodes = 2, SweepRecords = 3 };

}
