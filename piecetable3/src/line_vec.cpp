#include "line_node.hpp"
#include "segment_record.hpp"

namespace piecetable3 {

static LineVecId none_vec() {
    LineVecId none{};
    return none;
}

static U8 cap_for_count(U32 count) {
    if (count <= 2u) return 2;
    if (count <= 4u) return 4;
    if (count <= 8u) return 8;
    return 16;
}

static bool vec_is_leaf(TextDocumentSystem* sys, LineVecId id) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return false;
    SegmentRecord kind = segment_record_kind(body);
    return kind >= SegmentRecordLineVecLeaf2 && kind <= SegmentRecordLineVecLeaf16;
}

LineVecId line_vec_build(TextDocumentSystem* sys, const LineLink* links, U32 count) {
    if (sys == nullptr || count == 0 || count > 16u || links == nullptr) return none_vec();
    return line_vec_leaf_create(sys, cap_for_count(count), links, count);
}

bool line_vec_line_at(TextDocumentSystem* sys, LineVecId id, U32 line, LineLink* out, U32* start_units) {
    if (out == nullptr || !vec_is_leaf(sys, id)) return false;
    LineLink links[16];
    U32 count = 0;
    if (!line_vec_leaf_read(sys, id, links, 16, &count) || line >= count) return false;
    U32 units = 0;
    for (U32 i = 0; i < line; i++) units += links[i].units;
    *out = links[line];
    if (start_units != nullptr) *start_units = units;
    return true;
}

U32 line_vec_line_of_units(TextDocumentSystem* sys, LineVecId id, U32 units, U32* line_start) {
    LineLink links[16];
    U32 count = 0;
    if (!vec_is_leaf(sys, id) || !line_vec_leaf_read(sys, id, links, 16, &count) || count == 0) {
        if (line_start != nullptr) *line_start = 0;
        return 0;
    }
    U32 start = 0;
    for (U32 i = 0; i < count; i++) {
        if (i + 1u == count || units < start + links[i].units) {
            if (line_start != nullptr) *line_start = start;
            return i;
        }
        start += links[i].units;
    }
    if (line_start != nullptr) *line_start = start;
    return count - 1u;
}

U32 line_vec_collect(TextDocumentSystem* sys, LineVecId id, LineLink* out, U32 cap) {
    LineLink links[16];
    U32 count = 0;
    if (!vec_is_leaf(sys, id) || !line_vec_leaf_read(sys, id, links, 16, &count)) return 0;
    for (U32 i = 0; i < count; i++) {
        if (out != nullptr && i < cap) out[i] = links[i];
    }
    return count;
}

bool line_vec_split(TextDocumentSystem* sys, LineVecId root, U32 line, LineVecId* left, LineVecId* right) {
    if (left == nullptr || right == nullptr) return false;
    *left = none_vec();
    *right = none_vec();
    if (root.v == 0) return true;
    LineLink links[16];
    U32 count = 0;
    if (!vec_is_leaf(sys, root) || !line_vec_leaf_read(sys, root, links, 16, &count)) return false;
    if (line == 0) {
        *right = root;
        return true;
    }
    if (line >= count) {
        *left = root;
        return true;
    }
    *left = line_vec_build(sys, links, line);
    *right = line_vec_build(sys, links + line, count - line);
    return left->v != 0 && right->v != 0;
}

LineVecId line_vec_concat(TextDocumentSystem* sys, LineVecId left, LineVecId right) {
    if (left.v == 0) return right;
    if (right.v == 0) return left;
    LineLink links[16];
    U32 na = line_vec_collect(sys, left, links, 16);
    U32 nb = line_vec_collect(sys, right, links + na, 16 - na);
    if (na + nb == 0 || na + nb > 16u) return none_vec();
    return line_vec_build(sys, links, na + nb);
}

LineVecId line_vec_replace_span(TextDocumentSystem* sys, LineVecId root, U32 start_line, U32 end_line, const LineLink* links, U32 count) {
    if (sys == nullptr) return none_vec();
    if (root.v == 0) return line_vec_build(sys, links, count);
    LineLink old[16];
    U32 n = line_vec_collect(sys, root, old, 16);
    if (n == 0) return line_vec_build(sys, links, count);
    if (start_line > n) start_line = n;
    if (end_line >= n) end_line = n - 1u;
    LineLink next[16];
    U32 m = 0;
    for (U32 i = 0; i < start_line; i++) next[m++] = old[i];
    for (U32 i = 0; i < count; i++) {
        if (m >= 16u) return none_vec();
        next[m++] = links[i];
    }
    for (U32 i = end_line + 1u; i < n; i++) {
        if (m >= 16u) return none_vec();
        next[m++] = old[i];
    }
    if (m == 0) return none_vec();
    return line_vec_build(sys, next, m);
}

}
