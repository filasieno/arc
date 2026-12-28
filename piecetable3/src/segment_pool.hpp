#pragma once

#include "piecetable3/types.hpp"

namespace piecetable3 {

struct SegmentPool;

bool segment_store_init(TextDocumentSystem* sys);
void segment_store_fini(TextDocumentSystem* sys);
SegmentId segment_first(TextDocumentSystem* sys);
SegmentId segment_next(TextDocumentSystem* sys, SegmentId seg);
bool segment_free(TextDocumentSystem* sys, SegmentId seg);
U8* segment_record_first(TextDocumentSystem* sys, SegmentId seg);
U8* segment_record_next(TextDocumentSystem* sys, SegmentId seg, U8* body);
U32 segment_record_end(TextDocumentSystem* sys, SegmentId seg, U32 rec_off);
bool segment_check(TextDocumentSystem* sys, char* err, U32 err_cap);
U8* segment_at(TextDocumentSystem* sys, SegmentId seg, U32 off);
U32 segment_count(TextDocumentSystem* sys);
U32 segment_used_count(TextDocumentSystem* sys);
U32 segment_free_count(TextDocumentSystem* sys);
SegmentId segment_current(TextDocumentSystem* sys);
bool segment_alloc_record(TextDocumentSystem* sys, U32 rec_bytes, SegmentId* seg, U32* body_off);
bool segment_alloc_record_except(TextDocumentSystem* sys, U32 rec_bytes, SegmentId avoid, SegmentId* seg, U32* body_off);
bool segment_release_record(TextDocumentSystem* sys, SegmentId seg, U32 body_off);

}
