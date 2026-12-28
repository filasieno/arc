#include "line_node.hpp"
#include "line_node_store.hpp"
#include "segment_record.hpp"
#include "segment_record_store.hpp"

namespace piecetable3 {

struct LineVecPath {
    U32 node[kLineTreeMaxDepth];
    U32 child[kLineTreeMaxDepth];
    U32 depth;
};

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

static U32 balanced_groups(U32 count, U32 cap, U32 min) {
    if (count <= cap) return 1;
    U32 groups = (count + cap - 1u) / cap;
    while (groups > 1u && count < groups * min) groups -= 1u;
    return groups;
}

static bool vec_is_leaf(TextDocumentSystem* sys, LineVecId id) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return false;
    SegmentRecord kind = segment_record_kind(body);
    return kind >= SegmentRecordLineVecLeaf2 && kind <= SegmentRecordLineVecLeaf16;
}

static bool vec_is_inner(TextDocumentSystem* sys, LineVecId id) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return false;
    SegmentRecord kind = segment_record_kind(body);
    return kind >= SegmentRecordLineVecInner2 && kind <= SegmentRecordLineVecInner16;
}

static U32 vec_height(TextDocumentSystem* sys, LineVecId id) {
    U32 height = 0;
    U32 cur = id.v;
    while (cur != 0 && height < kLineTreeMaxDepth) {
        height += 1u;
        LineVecId node{};
        node.v = cur;
        if (vec_is_leaf(sys, node)) return height;
        if (!vec_is_inner(sys, node)) return 0;
        LineVecId kids[16];
        U32 n = 0;
        if (!line_vec_inner_read(sys, node, kids, 16, &n, nullptr, nullptr, nullptr) || n == 0) return height;
        cur = kids[0].v;
    }
    return height;
}

static LineVecId make_leaf(TextDocumentSystem* sys, const LineLink* links, U32 count) {
    if (count == 0) return none_vec();
    U8 cap = cap_for_count(count);
    if (count > cap) return none_vec();
    return line_vec_leaf_create(sys, cap, links, count);
}

static LineVecId make_inner(TextDocumentSystem* sys, const LineVecId* kids, U32 count) {
    if (count == 0) return none_vec();
    if (count == 1u) return kids[0];
    U8 cap = cap_for_count(count);
    if (count > cap) return none_vec();
    U32 size = 0;
    U32 units = 0;
    U32 lines = 0;
    for (U32 i = 0; i < count; i++) {
        size += line_vec_size(sys, kids[i]);
        units += line_vec_units(sys, kids[i]);
        lines += line_vec_lines(sys, kids[i]);
    }
    return line_vec_inner_create(sys, cap, kids, count, size, units, lines);
}

static LineVecId build_nodes(TextDocumentSystem* sys, LineVecId* nodes, U32 count) {
    LineVecId parents[256];
    LineVecId* cur = nodes;
    U32 n = count;
    U32 guard = 0;
    while (n > 1u && guard < kLineTreeMaxDepth) {
        guard += 1u;
        if (n <= 16u) return make_inner(sys, cur, n);
        U32 groups = balanced_groups(n, 16, 8);
        if (groups > 256u) return none_vec();
        U32 begin = 0;
        for (U32 g = 0; g < groups; g++) {
            U32 take = (n - begin) / (groups - g);
            if (take < 8u) take = 8u;
            if (take > 16u) take = 16u;
            parents[g] = make_inner(sys, cur + begin, take);
            if (parents[g].v == 0) return none_vec();
            begin += take;
        }
        for (U32 i = 0; i < groups; i++) cur[i] = parents[i];
        n = groups;
        cur = nodes;
        for (U32 i = 0; i < n; i++) nodes[i] = parents[i];
    }
    if (n == 1u) return cur[0];
    return none_vec();
}

LineVecId line_vec_build(TextDocumentSystem* sys, const LineLink* links, U32 count) {
    if (sys == nullptr || count == 0 || links == nullptr) return none_vec();
    if (count <= 16u) return make_leaf(sys, links, count);
    U32 groups = balanced_groups(count, 16, 8);
    LineVecId leaves[256];
    if (groups > 256u) return none_vec();
    U32 begin = 0;
    for (U32 g = 0; g < groups; g++) {
        U32 n = (count - begin) / (groups - g);
        if (n < 8u) n = 8u;
        if (n > 16u) n = 16u;
        leaves[g] = make_leaf(sys, links + begin, n);
        if (leaves[g].v == 0) return none_vec();
        begin += n;
    }
    return build_nodes(sys, leaves, groups);
}

static bool seek_line(TextDocumentSystem* sys, LineVecId root, U32 line, LineVecPath* path) {
    if (root.v == 0 || path == nullptr) return false;
    path->depth = 0;
    U32 cur = root.v;
    U32 left = line;
    while (path->depth < kLineTreeMaxDepth) {
        path->node[path->depth] = cur;
        LineVecId node{};
        node.v = cur;
        if (vec_is_leaf(sys, node)) {
            U32 count = line_vec_count(sys, node);
            path->child[path->depth] = left < count ? left : (count == 0 ? 0 : count - 1u);
            path->depth += 1u;
            return true;
        }
        if (!vec_is_inner(sys, node)) return false;
        LineVecId kids[16];
        U32 n = 0;
        if (!line_vec_inner_read(sys, node, kids, 16, &n, nullptr, nullptr, nullptr) || n == 0) return false;
        U32 seen = 0;
        U32 pick = n - 1u;
        for (U32 i = 0; i < n; i++) {
            U32 ls = line_vec_lines(sys, kids[i]);
            if (i + 1u == n || left < seen + ls) {
                pick = i;
                left -= seen;
                break;
            }
            seen += ls;
        }
        path->child[path->depth] = pick;
        cur = kids[pick].v;
        path->depth += 1u;
    }
    return false;
}

bool line_vec_line_at(TextDocumentSystem* sys, LineVecId id, U32 line, LineLink* out, U32* start_units) {
    if (out == nullptr) return false;
    LineVecPath path{};
    if (!seek_line(sys, id, line, &path)) return false;
    LineVecId leaf{};
    leaf.v = path.node[path.depth - 1u];
    LineLink links[16];
    U32 count = 0;
    if (!line_vec_leaf_read(sys, leaf, links, 16, &count)) return false;
    U32 idx = path.child[path.depth - 1u];
    if (idx >= count) return false;
    U32 units = 0;
    for (U32 d = 0; d + 1u < path.depth; d++) {
        LineVecId node{};
        node.v = path.node[d];
        LineVecId kids[16];
        U32 n = 0;
        if (!line_vec_inner_read(sys, node, kids, 16, &n, nullptr, nullptr, nullptr)) return false;
        for (U32 i = 0; i < path.child[d]; i++) units += line_vec_units(sys, kids[i]);
    }
    for (U32 i = 0; i < idx; i++) units += links[i].units;
    *out = links[idx];
    if (start_units != nullptr) *start_units = units;
    return true;
}

U32 line_vec_line_of_units(TextDocumentSystem* sys, LineVecId id, U32 units, U32* line_start) {
    U32 lines = line_vec_lines(sys, id);
    if (lines == 0) {
        if (line_start != nullptr) *line_start = 0;
        return 0;
    }
    U32 last_start = 0;
    for (U32 i = 0; i < lines; i++) {
        LineLink link{};
        U32 start = 0;
        if (!line_vec_line_at(sys, id, i, &link, &start)) break;
        last_start = start;
        if (i + 1u == lines || units < start + link.units) {
            if (line_start != nullptr) *line_start = start;
            return i;
        }
    }
    if (line_start != nullptr) *line_start = last_start;
    return lines - 1u;
}

U32 line_vec_collect(TextDocumentSystem* sys, LineVecId id, LineLink* out, U32 cap) {
    U32 lines = line_vec_lines(sys, id);
    U32 n = 0;
    for (U32 i = 0; i < lines; i++) {
        LineLink link{};
        if (!line_vec_line_at(sys, id, i, &link, nullptr)) break;
        if (out != nullptr && n < cap) out[n] = link;
        n += 1u;
    }
    return n;
}

static LineVecId rebuild_from_tree(TextDocumentSystem* sys, LineVecId id) {
    if (id.v == 0) return id;
    LineLink links[4096];
    U32 n = line_vec_collect(sys, id, links, 4096);
    if (n == 0) return none_vec();
    if (n > 4096u) return none_vec();
    return line_vec_build(sys, links, n);
}

static LineVecId rebuild_or_keep(TextDocumentSystem* sys, LineVecId id) {
    if (id.v == 0) return id;
    char err[80];
    if (line_vec_check(sys, id, true, err, 80)) return id;
    return rebuild_from_tree(sys, id);
}

static LineVecId concat_same(TextDocumentSystem* sys, LineVecId left, LineVecId right) {
    if (vec_is_leaf(sys, left) && vec_is_leaf(sys, right)) {
        LineLink links[32];
        U32 na = 0;
        U32 nb = 0;
        if (!line_vec_leaf_read(sys, left, links, 16, &na)) return none_vec();
        if (!line_vec_leaf_read(sys, right, links + na, 16, &nb)) return none_vec();
        return line_vec_build(sys, links, na + nb);
    }
    if (vec_is_inner(sys, left) && vec_is_inner(sys, right)) {
        LineVecId kids[32];
        U32 na = 0;
        U32 nb = 0;
        if (!line_vec_inner_read(sys, left, kids, 16, &na, nullptr, nullptr, nullptr)) return none_vec();
        if (!line_vec_inner_read(sys, right, kids + na, 16, &nb, nullptr, nullptr, nullptr)) return none_vec();
        return build_nodes(sys, kids, na + nb);
    }
    return none_vec();
}

LineVecId line_vec_concat(TextDocumentSystem* sys, LineVecId left, LineVecId right) {
    if (left.v == 0) return right;
    if (right.v == 0) return left;
    U32 hl = vec_height(sys, left);
    U32 hr = vec_height(sys, right);
    if (hl == 0 || hr == 0) return none_vec();
    if (hl == hr) return rebuild_or_keep(sys, concat_same(sys, left, right));
    LineVecId spine[kLineTreeMaxDepth];
    U32 spine_child[kLineTreeMaxDepth];
    U32 depth = 0;
    LineVecId tall = hl > hr ? left : right;
    LineVecId join = hl > hr ? right : left;
    U32 tall_h = hl > hr ? hl : hr;
    U32 join_h = hl > hr ? hr : hl;
    LineVecId cur = tall;
    while (depth + 1u < tall_h - join_h + 1u && depth < kLineTreeMaxDepth) {
        LineVecId kids[16];
        U32 n = 0;
        if (!line_vec_inner_read(sys, cur, kids, 16, &n, nullptr, nullptr, nullptr) || n == 0) return none_vec();
        spine[depth] = cur;
        spine_child[depth] = hl > hr ? n - 1u : 0;
        cur = kids[spine_child[depth]];
        depth += 1u;
        if (vec_height(sys, cur) == join_h) break;
    }
    LineVecId joined = concat_same(sys, hl > hr ? cur : join, hl > hr ? join : cur);
    if (vec_height(sys, cur) != join_h) {
        joined = rebuild_from_tree(sys, hl > hr ? left : right);
        LineLink extra[4096];
        U32 na = line_vec_collect(sys, left, extra, 4096);
        U32 nb = line_vec_collect(sys, right, extra + na, 4096 - na);
        return line_vec_build(sys, extra, na + nb);
    }
    while (depth > 0) {
        depth -= 1u;
        LineVecId kids[16];
        U32 n = 0;
        if (!line_vec_inner_read(sys, spine[depth], kids, 16, &n, nullptr, nullptr, nullptr)) return none_vec();
        kids[spine_child[depth]] = joined;
        if (vec_height(sys, joined) == vec_height(sys, spine[depth]) - 1u) {
            joined = make_inner(sys, kids, n);
        } else {
            LineVecId extra[32];
            U32 m = 0;
            U32 at = spine_child[depth];
            for (U32 i = 0; i < at; i++) extra[m++] = kids[i];
            if (vec_is_inner(sys, joined) && vec_height(sys, joined) == vec_height(sys, spine[depth])) {
                LineVecId more[16];
                U32 k = 0;
                if (!line_vec_inner_read(sys, joined, more, 16, &k, nullptr, nullptr, nullptr)) return none_vec();
                for (U32 i = 0; i < k; i++) extra[m++] = more[i];
            } else {
                extra[m++] = joined;
            }
            for (U32 i = at + 1u; i < n; i++) extra[m++] = kids[i];
            joined = build_nodes(sys, extra, m);
        }
        if (joined.v == 0) return none_vec();
    }
    return rebuild_or_keep(sys, joined);
}

bool line_vec_split(TextDocumentSystem* sys, LineVecId root, U32 line, LineVecId* left, LineVecId* right) {
    if (left == nullptr || right == nullptr) return false;
    *left = none_vec();
    *right = none_vec();
    if (root.v == 0) return true;
    U32 lines = line_vec_lines(sys, root);
    if (line == 0) {
        *right = root;
        return true;
    }
    if (line >= lines) {
        *left = root;
        return true;
    }
    LineVecPath path{};
    if (!seek_line(sys, root, line, &path)) return false;
    LineVecId leaf{};
    leaf.v = path.node[path.depth - 1u];
    LineLink links[16];
    U32 count = 0;
    if (!line_vec_leaf_read(sys, leaf, links, 16, &count)) return false;
    U32 idx = path.child[path.depth - 1u];
    LineVecId left_acc = idx == 0 ? none_vec() : make_leaf(sys, links, idx);
    LineVecId right_acc = idx >= count ? none_vec() : make_leaf(sys, links + idx, count - idx);
    U32 d = path.depth - 1u;
    while (d > 0) {
        d -= 1u;
        LineVecId parent{};
        parent.v = path.node[d];
        LineVecId kids[16];
        U32 n = 0;
        if (!line_vec_inner_read(sys, parent, kids, 16, &n, nullptr, nullptr, nullptr)) return false;
        U32 child = path.child[d];
        LineVecId left_side = none_vec();
        LineVecId right_side = none_vec();
        if (child > 0) {
            LineVecId copy[16];
            for (U32 i = 0; i < child; i++) copy[i] = kids[i];
            left_side = child == 1u ? copy[0] : build_nodes(sys, copy, child);
        }
        if (child + 1u < n) {
            LineVecId copy[16];
            U32 m = n - child - 1u;
            for (U32 i = 0; i < m; i++) copy[i] = kids[child + 1u + i];
            right_side = m == 1u ? copy[0] : build_nodes(sys, copy, m);
        }
        left_acc = line_vec_concat(sys, left_side, left_acc);
        right_acc = line_vec_concat(sys, right_acc, right_side);
    }
    *left = rebuild_or_keep(sys, left_acc);
    *right = rebuild_or_keep(sys, right_acc);
    return true;
}

LineVecId line_vec_replace_span(TextDocumentSystem* sys, LineVecId root, U32 start_line, U32 end_line, const LineLink* links, U32 count) {
    if (sys == nullptr) return none_vec();
    if (root.v == 0) return line_vec_build(sys, links, count);
    U32 lines = line_vec_lines(sys, root);
    if (lines == 0) return line_vec_build(sys, links, count);
    if (start_line > lines) start_line = lines;
    if (end_line >= lines) end_line = lines - 1u;
    LineLink all[4096];
    U32 n = line_vec_collect(sys, root, all, 4096);
    if (n == 0 || n > 4096u) return none_vec();
    LineLink next[4096];
    U32 m = 0;
    for (U32 i = 0; i < start_line && i < n; i++) next[m++] = all[i];
    for (U32 i = 0; i < count && m < 4096u; i++) next[m++] = links[i];
    U32 skip = end_line + 1u;
    for (U32 i = skip; i < n && m < 4096u; i++) next[m++] = all[i];
    if (m == 0) return none_vec();
    LineVecId left{};
    LineVecId rest{};
    LineVecId mid{};
    LineVecId right{};
    if (line_vec_split(sys, root, start_line, &left, &rest) && line_vec_split(sys, rest, end_line >= start_line ? end_line - start_line + 1u : 0, &mid, &right)) {
        LineVecId inserted = count == 0 ? none_vec() : line_vec_build(sys, links, count);
        LineVecId joined = line_vec_concat(sys, left, inserted);
        LineVecId built = line_vec_concat(sys, joined, right);
        char err[80];
        if (built.v != 0 && line_vec_check(sys, built, true, err, 80) && line_vec_lines(sys, built) == m) return built;
    }
    return line_vec_build(sys, next, m);
}

}
