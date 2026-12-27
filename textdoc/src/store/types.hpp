#pragma once

#include "textdoc/state.hpp"
#include "textdoc/store.hpp"

namespace textdoc {

constexpr U32 kPieceLeafCap = 15;
constexpr U32 kPieceFan = 40;
constexpr U32 kLineLeafCap = 30;
constexpr U32 kLineFan = 31;
constexpr U32 kPathMax = 32;
constexpr U32 kPieceLeafMin = 7;
constexpr U32 kPieceFanMin = 20;
constexpr U32 kLineLeafMin = 15;
constexpr U32 kLineFanMin = 15;

struct PathFrame {
    NodeId node;
    U32 child;
};

struct Path {
    PathFrame frames[kPathMax];
    U32 depth;
};

struct LineLeaf {
    U64 content;
    U8 eol_len;
    U8 eol0;
    U8 eol1;
    U8 pad[5];
};

struct Node {
    U8 bytes[kNodeBytes];
};

struct Page {
    Version version;
    U32 cap;
    U64 bytes;
    RecordId record;
    U32 refs;
    U8 live;
};

struct Record {
    U8* data;
    U32* line_starts;
    U64 bytes;
    U64 units;
    U32 line_count;
    U32 refs;
    Version version;
    SegmentId segment;
    TextDocId doc;
};

struct Segment {
    U8* data;
    U32 used;
    U32 live_records;
    U8 free;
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

struct Store {
    ArcState* state;
    Arena* arena;
    Node* nodes;
    U32 node_count;
    U32 node_cap;
    U32* node_free;
    U32 node_free_count;
    U32 node_free_cap;
    Record* records;
    U32 record_count;
    U32 record_cap;
    Segment* segments;
    U32 segment_count;
    U32 segment_cap;
    U32* segment_free;
    U32 segment_free_count;
    Page* pages;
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
    U32 sweep_record;
    U32 sweep_segment;
    Version write_version;
    Version last_version;
    U32 write_gen;
    U8 persist;
    Root* roots;
    U32 root_count;
    U32 root_cap;
    Root* root_free;
    U8** piece_data;
    U64* piece_bytes;
    U32 piece_count;
    U32 piece_cap;
};

}
