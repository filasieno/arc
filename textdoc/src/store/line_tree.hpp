#pragma once

#include "store/types.hpp"

namespace textdoc {

NodeId make_line_leaf(Store* store, const LineLeaf* lines, U32 count);
bool line_leaf_at(Store* store, NodeId id, U64 line, LineLeaf* out, U64* start_units);
U64 line_tree_count(Store* store, NodeId id);
U64 line_of_offset(Store* store, NodeId id, U64 offset, U64* line_start);
NodeId build_line_tree_from_leaves(Store* store, const LineLeaf* lines, U32 count);
NodeId line_replace_span(Store* store, NodeId root, U32 start_line, U32 end_line, const LineLeaf* lines, U32 count);
U32 splice_lines(Store* store, DocVer* ver, U64 start_u, U64 end_u, const U8* ins, U64 ins_bytes, LineLeaf* out, U32* start_line, U32* end_line);
bool line_iter_first(Store* store, NodeId root, LineCursor* cursor, LineView* view);
bool line_iter_next(Store* store, LineCursor* cursor, LineView* view);
bool line_iter_seek(Store* store, NodeId root, U64 line, LineCursor* cursor, LineView* view);

}
