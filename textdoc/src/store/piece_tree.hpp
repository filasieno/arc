#pragma once

#include "store/types.hpp"

namespace textdoc {

NodeId make_piece_leaf(Store* store, const Piece* pieces, U32 count);
U32 piece_count_of(Store* store, NodeId root);
U64 piece_units_of(Store* store, NodeId root);
NodeId piece_at_index(Store* store, NodeId root, U32 index, Piece* out);
const U8* piece_bytes_at(Store* store, NodeId root, U32 index, U64* bytes);
NodeId build_piece_tree_from_pieces(Store* store, const Piece* pieces, U32 count);
NodeId piece_replace_units(Store* store, TextDocId doc, NodeId root, U64 start, U64 end, const Piece* added, U32 added_count);

}
