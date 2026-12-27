#include "piece_sumtree/sum_internal.hpp"
#include "textdoc/store.hpp"
#include "textdoc/invariants.hpp"

#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

namespace textdoc {

Store* store_create(ArcState* state) {
    Arena* arena = arc_state_arena(state);
    Store* store = (Store*)arena_alloc(arena, sizeof(Store), 16);
    memset(store, 0, sizeof(Store));
    store->state = state;
    store->arena = arena;
    store->node_free = (U32*)arena_alloc(arena, sizeof(U32) * 1024, 4);
    store->node_free_cap = 1024;
    store->persist = 1;
    store->add_buf = 0xFFFFFFFFu;
    return store;
}

static Position page_position_at(Store* store, DocVer* ver, I64 offset) {
    U64 bytes = 0;
    const U8* text = page_bytes(store, ver, &bytes);
    Position zero{0, 0};
    if (!text) return zero;
    U64 line = 0;
    U64 col = 0;
    U64 seen = 0;
    U64 i = 0;
    while (i < bytes && seen < (U64)offset) {
        if (text[i] == '\r' || text[i] == '\n') {
            U64 eol = (text[i] == '\r' && i + 1 < bytes && text[i + 1] == '\n') ? 2 : 1;
            if (seen + eol > (U64)offset) break;
            seen += eol;
            i += eol;
            line++;
            col = 0;
        } else {
            U32 w = utf8_unit_width(text, i, bytes);
            if (seen + w > (U64)offset) {
                col += (U64)offset - seen;
                break;
            }
            seen += w;
            col += w;
            i += utf8_is_wtf8_surrogate(text, i, bytes) ? 3 : utf8_seq_len(text[i]);
        }
    }
    return Position{(I64)line, (I64)col};
}

bool store_open(ArcState* state, TextDocId id, Version version, Encoding encoding, const U8* text, U64 bytes, U64 declared_size) {
    if (encoding != Encoding::Utf16) {
        encoding_units(encoding, text, bytes);
        return false;
    }
    if (declared_size > kMaxDocBytes || bytes > kMaxDocBytes) return false;
    Store* store = S(state);
    const U8* src = text;
    U64 n = bytes;
    if (utf8_needs_replace(text, bytes)) {
        U8* decoded = (U8*)arena_alloc(temp_arena(store), bytes * 3 + 4, 1);
        n = utf8_decode_replace(text, bytes, decoded, bytes * 3 + 4);
        src = decoded;
    }
    if (n > kMaxDocBytes) return false;
    Doc* doc = find_doc(store, id);
    if (!doc) {
        if (store->doc_count == store->doc_cap) {
            U32 cap = store->doc_cap ? store->doc_cap * 2 : 8;
            Doc* next = (Doc*)arena_alloc(store->arena, sizeof(Doc) * cap, 8);
            if (store->docs) {
                memcpy(next, store->docs, sizeof(Doc) * store->doc_count);
                for (U32 i = 0; i < store->doc_count; i++) {
                    Doc* moved = &next[i];
                    Root* old_sentinel = &store->docs[i].sentinel;
                    if (moved->sentinel.next == old_sentinel) moved->sentinel.next = &moved->sentinel;
                    else if (moved->sentinel.next) moved->sentinel.next->prev = &moved->sentinel;
                    if (moved->sentinel.prev == old_sentinel) moved->sentinel.prev = &moved->sentinel;
                    else if (moved->sentinel.prev) moved->sentinel.prev->next = &moved->sentinel;
                }
            }
            store->docs = next;
            store->doc_cap = cap;
        }
        doc = &store->docs[store->doc_count++];
        memset(doc, 0, sizeof(Doc));
        doc->id = id;
        doc_init_roots(doc);
    }
    doc->encoding = encoding;
    doc->open = 1;
    clear_roots(store, doc);
    store->report_count = 0;
    return publish_from_text(store, doc, version, src, n);
}

static void finish_tree_ver(Store* store, Doc* doc, DocVer* ver, Version version, NodeId root);

static U32 seal_piece(Store* store, PieceId piece) {
    if (piece.v >= store->buf_count) return 0xFFFFFFFFu;
    TextBuf* buf = &store->bufs[piece.v];
    if (!buf->data) return 0xFFFFFFFFu;
    if (!utf8_needs_replace(buf->data, buf->bytes)) {
        buf_index(store, piece.v);
        return piece.v;
    }
    U8* decoded = (U8*)arena_alloc(temp_arena(store), buf->bytes * 3 + 4, 1);
    U64 n = utf8_decode_replace(buf->data, buf->bytes, decoded, buf->bytes * 3 + 4);
    return buf_alloc(store, buf->doc, decoded, n, buf->version);
}

PieceId store_piece_alloc(ArcState* state, TextDocId id, U64 bytes) {
    if (bytes > kMaxDocBytes || bytes > 0xFFFFFFFFull) return PieceId{0xFFFFFFFFu};
    Store* store = S(state);
    return PieceId{buf_alloc_empty(store, id, bytes, Version{0})};
}

U8* store_piece_data(ArcState* state, PieceId piece, U64* bytes) {
    Store* store = S(state);
    if (piece.v >= store->buf_count) {
        if (bytes) *bytes = 0;
        return nullptr;
    }
    TextBuf* buf = &store->bufs[piece.v];
    if (bytes) *bytes = buf->bytes;
    return buf->data;
}

bool store_change_piece(ArcState* state, TextDocId id, Version version, Range range, PieceId piece) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc) return false;
    U32 buf = seal_piece(store, piece);
    if (buf == 0xFFFFFFFFu) return false;
    TextBuf* held = &store->bufs[buf];
    DocVer* ver = current(doc);
    if (!ver) return false;
    I64 start_u = clamp_offset_ver(store, ver, range.start);
    I64 end_u = clamp_offset_ver(store, ver, range.end);
    if (start_u > end_u) {
        I64 tmp = start_u;
        start_u = end_u;
        end_u = tmp;
    }
    add_report(store, EditReport{range, (U64)(end_u - start_u), held->units, 0});
    if ((U64)start_u == 0 && (U64)end_u == ver->units) return publish_from_buf(store, doc, version, buf);
    if (ver->form != DocForm::Tree) return store_change_range(state, id, version, range, held->data, held->bytes);
    store->write_version = version;
    store->last_version = version;
    store->write_gen++;
    SumPiece added = make_buf_piece(store, buf, 0, (U32)held->bytes);
    NodeId root = piece_replace_units(store, doc->id, ver->piece_root, (U64)start_u, (U64)end_u, &added, held->bytes ? 1 : 0);
    if (store->persist) {
        DocVer* out = append_root(store, doc);
        memset(out, 0, sizeof(DocVer));
        ver = out;
    }
    finish_tree_ver(store, doc, ver, version, root);
    return true;
}

bool store_load_file(ArcState* state, TextDocId id, Version version, Encoding encoding, const char* path) {
    if (!path || encoding != Encoding::Utf16) return false;
    int fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    struct stat st {};
    if (fstat(fd, &st) != 0 || st.st_size < 0) {
        close(fd);
        return false;
    }
    U64 bytes = (U64)st.st_size;
    if (bytes > kMaxDocBytes) {
        close(fd);
        return false;
    }
    if (!store_open(state, id, version, encoding, (const U8*)"", 0, 0)) {
        close(fd);
        return false;
    }
    PieceId piece = store_piece_alloc(state, id, bytes);
    U64 cap = 0;
    U8* data = store_piece_data(state, piece, &cap);
    if (!data || cap != bytes) {
        close(fd);
        return false;
    }
    U64 got = 0;
    while (got < bytes) {
        ssize_t n = read(fd, data + got, bytes - got);
        if (n <= 0) {
            close(fd);
            return false;
        }
        got += (U64)n;
    }
    close(fd);
    return store_change_piece(state, id, version, Range{{0, 0}, {0, 0}}, piece);
}

bool store_change_full(ArcState* state, TextDocId id, Version version, const U8* text, U64 bytes) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc) return false;
    if (bytes > kMaxDocBytes) return false;
    U8* decoded = (U8*)arena_alloc(store->arena, bytes * 3 + 4, 1);
    U64 n = utf8_decode_replace(text, bytes, decoded, bytes * 3 + 4);
    DocVer* prev = current(doc);
    add_report(store, EditReport{{{0, 0}, store_position_at(state, id, (I64)prev->units)}, prev->units, utf16_units(decoded, n), 0});
    return publish_from_text(store, doc, version, decoded, n);
}

static void finish_tree_ver(Store* store, Doc* doc, DocVer* ver, Version version, NodeId root) {
    ver->version = version;
    ver->live = 1;
    ver->piece_root = root;
    ver->line_root = root;
    ver->units = piece_units_of(store, root);
    ver->bytes = piece_bytes_of(store, root);
    ver->line_count = ver->bytes == 0 ? 1 : piece_line_count_of(store, root);
    ver->form = ver->bytes == 0 ? DocForm::Empty : DocForm::Tree;
    if (ver->form == DocForm::Tree && ver->bytes <= 4096) {
        U8* text = (U8*)arena_alloc(temp_arena(store), ver->bytes * 3 + 4, 1);
        U64 n = copy_units(store, ver, 0, ver->units, text, ver->bytes * 3 + 4);
        ver->form = DocForm::Page;
        ver->page_cap = page_cap_for(n);
        ver->page = alloc_page(store, doc->id, version, text, n);
        retain_page(store, ver->page);
        ver->piece_root = NodeId{0};
        ver->line_root = NodeId{0};
    }
}

bool store_change_range(ArcState* state, TextDocId id, Version version, Range range, const U8* text, U64 bytes) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc) return false;
#ifdef TEXTDOC_DEBUG_SLOW
    debug_slow_check(state, id, "before");
#endif
    DocVer* ver = current(doc);
    I64 start_u = clamp_offset_ver(store, ver, range.start);
    I64 end_u = clamp_offset_ver(store, ver, range.end);
    if (start_u > end_u) {
        I64 tmp = start_u;
        start_u = end_u;
        end_u = tmp;
    }
    U8* decoded = (U8*)arena_alloc(store->arena, bytes * 3 + 4, 1);
    U64 ins = utf8_decode_replace(text, bytes, decoded, bytes * 3 + 4);
    add_report(store, EditReport{range, (U64)(end_u - start_u), utf16_units(decoded, ins), 0});
    if (start_u == end_u && ins == 0) {
        if (store->persist) {
            DocVer* out = append_root(store, doc);
            *out = *ver;
            out->version = version;
            out->live = 1;
        } else {
            ver->version = version;
        }
        return true;
    }
    if ((U64)start_u == 0 && (U64)end_u == ver->units) return publish_from_text(store, doc, version, decoded, ins);
    if (ver->form != DocForm::Tree) {
        U64 old_n = 0;
        U8* old = (U8*)arena_alloc(temp_arena(store), ver->bytes * 3 + 4, 1);
        if (ver->form == DocForm::Page) {
            const U8* page = page_bytes(store, ver, &old_n);
            if (page && old_n) memcpy(old, page, old_n);
        }
        U64 next_cap = old_n * 3 + ins * 3 + 8;
        U8* next = (U8*)arena_alloc(temp_arena(store), next_cap, 1);
        U64 next_n = utf16_replace_wtf8(old, old_n, (U64)start_u, (U64)end_u, decoded, ins, next, next_cap);
        return publish_from_text(store, doc, version, next, next_n);
    }
    store->write_version = version;
    store->last_version = version;
    store->write_gen++;
    SumPiece added[8];
    U32 added_count = sum_make_insert_pieces(store, doc->id, version, decoded, ins, added, 8);
    NodeId root = piece_replace_units(store, doc->id, ver->piece_root, (U64)start_u, (U64)end_u, added, added_count);
    if (store->persist) {
        DocVer* out = append_root(store, doc);
        memset(out, 0, sizeof(DocVer));
        ver = out;
    }
    finish_tree_ver(store, doc, ver, version, root);
#ifdef TEXTDOC_DEBUG_SLOW
    debug_slow_check(state, id, "after");
#endif
    return true;
}

bool store_close(ArcState* state, TextDocId id) {
    Doc* doc = find_doc(S(state), id);
    if (!doc) return false;
    doc->open = 0;
    return true;
}

bool store_save(ArcState* state, TextDocId id) {
    Doc* doc = find_doc(S(state), id);
    if (!doc) return false;
    doc->saved = 1;
    return true;
}

Status store_commit(ArcState* state, TextDocId id) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc || !store->persist) return Status::Failed;
    DocVer* ver = current(doc);
    if (!ver) return Status::Failed;
    store->last_version = ver->version;
    return Status::Ok;
}

bool store_has(ArcState* state, TextDocId id) { return find_doc(S(state), id) != nullptr; }

Version store_version(ArcState* state, TextDocId id) {
    DocVer* ver = current(find_doc(S(state), id));
    return ver ? ver->version : Version{0};
}

U64 store_line_count(ArcState* state, TextDocId id) {
    DocVer* ver = current(find_doc(S(state), id));
    return ver ? ver->line_count : 0;
}

U64 store_get_text(ArcState* state, TextDocId id, U8* out, U64 cap) {
    Store* store = S(state);
    DocVer* ver = current(find_doc(store, id));
    if (!ver) return 0;
    return copy_units(store, ver, 0, ver->units, out, cap);
}

U64 store_get_text_range(ArcState* state, TextDocId id, Range range, U8* out, U64 cap) {
    Store* store = S(state);
    DocVer* ver = current(find_doc(store, id));
    if (!ver) return 0;
    I64 start = clamp_offset_ver(store, ver, range.start);
    I64 end = clamp_offset_ver(store, ver, range.end);
    if (start > end) {
        I64 tmp = start;
        start = end;
        end = tmp;
    }
    return copy_units(store, ver, (U64)start, (U64)end, out, cap);
}

Position store_position_at(ArcState* state, TextDocId id, I64 offset) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    Position zero{0, 0};
    if (!doc) return zero;
    DocVer* ver = current(doc);
    if (offset < 0) offset = 0;
    if (offset > (I64)ver->units) offset = (I64)ver->units;
    if (ver->form == DocForm::Empty) return zero;
    if (ver->form == DocForm::Page) return page_position_at(store, ver, offset);
    U64 line_start = 0;
    U64 line = line_of_offset(store, ver->piece_root, (U64)offset, &line_start);
    U64 start = 0;
    U64 content = 0;
    U8 eol_len = 0;
    U8 eol0 = 0;
    U8 eol1 = 0;
    line_at(store, ver->piece_root, line, &start, &content, &eol_len, &eol0, &eol1);
    U64 adj = (U64)offset;
    while (adj > start && adj > start + content) adj--;
    return Position{(I64)line, (I64)(adj - start)};
}

I64 store_offset_at(ArcState* state, TextDocId id, Position position) {
    Store* store = S(state);
    DocVer* ver = current(find_doc(store, id));
    if (!ver) return 0;
    return clamp_offset_ver(store, ver, position);
}

Range store_line_range(ArcState* state, TextDocId id, I64 line) {
    Range empty{{0, 0}, {0, 0}};
    Store* store = S(state);
    DocVer* ver = current(find_doc(store, id));
    if (!ver) return empty;
    if (line < 0) return empty;
    if (ver->form == DocForm::Empty) return Range{{0, 0}, {0, 0}};
    if ((U64)line >= ver->line_count) line = (I64)ver->line_count - 1;
    if (ver->form == DocForm::Page) {
        I64 start = store_offset_at(state, id, Position{line, 0});
        U64 bytes = 0;
        const U8* text = page_bytes(store, ver, &bytes);
        U64 content = 0;
        if (text) {
            U64 i = (U64)utf16_to_byte(text, bytes, (U64)start);
            while (i < bytes && text[i] != '\r' && text[i] != '\n') {
                content += utf8_unit_width(text, i, bytes);
                i += utf8_is_wtf8_surrogate(text, i, bytes) ? 3 : utf8_seq_len(text[i]);
            }
        }
        return Range{{line, 0}, {line, (I64)content}};
    }
    U64 start = 0;
    U64 content = 0;
    U8 eol_len = 0;
    U8 eol0 = 0;
    U8 eol1 = 0;
    line_at(store, ver->piece_root, (U64)line, &start, &content, &eol_len, &eol0, &eol1);
    return Range{{line, 0}, {line, (I64)content}};
}

U64 store_eol(ArcState* state, TextDocId id, I64 line, U8* out, U64 cap) {
    Store* store = S(state);
    DocVer* ver = current(find_doc(store, id));
    if (!ver || ver->form == DocForm::Empty || line < 0 || (U64)line >= ver->line_count) return 0;
    if (ver->form == DocForm::Page) {
        U64 bytes = 0;
        const U8* text = page_bytes(store, ver, &bytes);
        if (!text) return 0;
        I64 start = store_offset_at(state, id, Position{line, 0});
        U64 i = (U64)utf16_to_byte(text, bytes, (U64)start);
        while (i < bytes && text[i] != '\r' && text[i] != '\n') i += utf8_is_wtf8_surrogate(text, i, bytes) ? 3 : utf8_seq_len(text[i]);
        if (i >= bytes) return 0;
        if (text[i] == '\r' && i + 1 < bytes && text[i + 1] == '\n') {
            if (cap < 2) return 0;
            out[0] = '\r';
            out[1] = '\n';
            return 2;
        }
        if (cap < 1) return 0;
        out[0] = text[i];
        return 1;
    }
    U64 start = 0;
    U64 content = 0;
    U8 eol_len = 0;
    U8 eol0 = 0;
    U8 eol1 = 0;
    line_at(store, ver->piece_root, (U64)line, &start, &content, &eol_len, &eol0, &eol1);
    if (eol_len == 0 || cap < eol_len) return 0;
    out[0] = eol0;
    if (eol_len == 2) out[1] = eol1;
    return eol_len;
}

DocForm store_form(ArcState* state, TextDocId id) {
    DocVer* ver = current(find_doc(S(state), id));
    return ver ? ver->form : DocForm::Empty;
}

U64 store_bytes(ArcState* state, TextDocId id) {
    DocVer* ver = current(find_doc(S(state), id));
    return ver ? ver->bytes : 0;
}

U64 store_units(ArcState* state, TextDocId id) {
    DocVer* ver = current(find_doc(S(state), id));
    return ver ? ver->units : 0;
}

bool store_version_text_eq(ArcState* state, TextDocId id, Version version, const U8* text, U64 bytes) {
    Store* store = S(state);
    DocVer* ver = find_ver(find_doc(store, id), version);
    if (!ver || ver->bytes != bytes) return false;
    U8* cur = (U8*)arena_alloc(temp_arena(store), bytes + 1, 1);
    U64 n = copy_units(store, ver, 0, ver->units, cur, bytes + 1);
    return n == bytes && memcmp(cur, text, bytes) == 0;
}

PageId store_page_id(ArcState* state, TextDocId id, Version version) {
    DocVer* ver = find_ver(find_doc(S(state), id), version);
    if (!ver || ver->form != DocForm::Page) return PageId{0xFFFFFFFFu};
    return ver->page;
}

Version store_page_version(ArcState* state, TextDocId id, Version version) {
    DocVer* ver = find_ver(find_doc(S(state), id), version);
    if (!ver || ver->form != DocForm::Page) return Version{0};
    return S(state)->pages[ver->page.v].version;
}

TextRootId store_piece_root(ArcState* state, TextDocId id, Version version) {
    DocVer* ver = find_ver(find_doc(S(state), id), version);
    if (!ver || ver->form != DocForm::Tree) return TextRootId{0xFFFFFFFFu};
    return TextRootId{ver->piece_root.v};
}

TextRootId store_line_root(ArcState* state, TextDocId id, Version version) {
    DocVer* ver = find_ver(find_doc(S(state), id), version);
    if (!ver || ver->form != DocForm::Tree) return TextRootId{0xFFFFFFFFu};
    return TextRootId{ver->line_root.v};
}

TextDocId store_record_doc(ArcState* state, RecordId record) {
    Store* store = S(state);
    if (record.v >= store->buf_count) return TextDocId{0xFFFFFFFFu};
    return store->bufs[record.v].doc;
}

U32 store_edit_report_count(ArcState* state) { return S(state)->report_count; }

EditReport store_edit_report(ArcState* state, U32 index) {
    Store* store = S(state);
    if (index >= store->report_count) return EditReport{};
    return store->reports[index];
}

bool store_snapshot_next(ArcState* state, TextDocId id, Version version, Chunk* chunk, PieceId* cursor);

bool store_snapshot_first(ArcState* state, TextDocId id, Version version, Chunk* chunk, PieceId* cursor) {
    DocVer* ver = find_ver(find_doc(S(state), id), version);
    if (!ver) return false;
    cursor->v = 0;
    return store_snapshot_next(state, id, version, chunk, cursor);
}

bool store_snapshot_next(ArcState* state, TextDocId id, Version version, Chunk* chunk, PieceId* cursor) {
    Store* store = S(state);
    DocVer* ver = find_ver(find_doc(store, id), version);
    if (!ver) return false;
    if (ver->form == DocForm::Page) {
        if (cursor->v != 0) return false;
        U64 len = 0;
        const U8* bytes = page_bytes(store, ver, &len);
        chunk->record = RecordId{store->pages[ver->page.v].buf};
        chunk->bytes = bytes;
        chunk->len = len;
        chunk->start = Cursor{0, 0, 0};
        chunk->end = Cursor{(U32)len, 0, 0};
        cursor->v = 1;
        return bytes != nullptr;
    }
    if (ver->form != DocForm::Tree) return false;
    if (cursor->v >= piece_count_of(store, ver->piece_root)) return false;
    SumPiece p{};
    piece_at_index(store, ver->piece_root, cursor->v, &p);
    U64 len = 0;
    const U8* bytes = piece_bytes_at(store, ver->piece_root, cursor->v, &len);
    chunk->record = p.embed_len ? RecordId{0xFFFFFFFFu} : RecordId{p.buf};
    chunk->bytes = bytes;
    chunk->len = len;
    chunk->start = Cursor{p.start, 0, 0};
    chunk->end = Cursor{p.end, 0, 0};
    cursor->v++;
    return true;
}

bool store_piece_first(ArcState* state, TextDocId id, Version version, PieceCursor* cursor, PieceView* view) {
    Store* store = S(state);
    DocVer* ver = find_ver(find_doc(store, id), version);
    if (!ver || !cursor || !view) return false;
    memset(cursor, 0, sizeof(PieceCursor));
    memset(view, 0, sizeof(PieceView));
    if (ver->form == DocForm::Empty) return false;
    if (ver->form == DocForm::Page) {
        U64 len = 0;
        const U8* bytes = page_bytes(store, ver, &len);
        if (!bytes) return false;
        view->bytes = bytes;
        view->len = len;
        view->piece.record = RecordId{store->pages[ver->page.v].buf};
        view->piece.end.byte = (U32)len;
        view->piece.unit_len = ver->units;
        cursor->live = 1;
        return true;
    }
    if (ver->form != DocForm::Tree) return false;
    return piece_iter_first(store, ver->piece_root, cursor, view);
}

bool store_piece_next(ArcState* state, TextDocId id, Version version, PieceCursor* cursor, PieceView* view) {
    DocVer* ver = find_ver(find_doc(S(state), id), version);
    if (!ver || !cursor || !view || !cursor->live) return false;
    if (ver->form == DocForm::Page) {
        cursor->live = 0;
        return false;
    }
    return piece_iter_next(S(state), cursor, view);
}

bool store_piece_seek(ArcState* state, TextDocId id, Version version, U64 units, PieceCursor* cursor, PieceView* view) {
    Store* store = S(state);
    DocVer* ver = find_ver(find_doc(store, id), version);
    if (!ver || !cursor || !view) return false;
    if (units > ver->units) return false;
    if (!store_piece_first(state, id, version, cursor, view)) return false;
    if (ver->form == DocForm::Page) return units <= ver->units;
    return piece_iter_seek(store, ver->piece_root, units, cursor, view);
}

static bool fill_line_cursor(Store* store, DocVer* ver, U64 line, LineCursor* cursor, LineView* view) {
    U64 start = 0;
    U64 content = 0;
    U8 eol_len = 0;
    U8 eol0 = 0;
    U8 eol1 = 0;
    if (!line_at(store, ver->piece_root, line, &start, &content, &eol_len, &eol0, &eol1)) return false;
    memset(cursor, 0, sizeof(LineCursor));
    cursor->line = (U32)line;
    cursor->unit_offset = start;
    cursor->node[0] = ver->piece_root.v;
    cursor->depth = 1;
    cursor->live = 1;
    view->content = content;
    view->unit_offset = start;
    view->eol_len = eol_len;
    view->eol0 = eol0;
    view->eol1 = eol1;
    return true;
}

static bool page_line_view(Store* store, DocVer* ver, U32 line, LineCursor* cursor, LineView* view) {
    U64 bytes = 0;
    const U8* text = page_bytes(store, ver, &bytes);
    if (!text || line >= ver->line_count) return false;
    U64 i = 0;
    U32 seen = 0;
    U64 units = 0;
    while (i < bytes && seen < line) {
        if (text[i] == '\r' || text[i] == '\n') {
            if (text[i] == '\r' && i + 1 < bytes && text[i + 1] == '\n') {
                units += 2;
                i += 2;
            } else {
                units += 1;
                i += 1;
            }
            seen++;
        } else {
            units += utf8_unit_width(text, i, bytes);
            i += utf8_is_wtf8_surrogate(text, i, bytes) ? 3 : utf8_seq_len(text[i]);
        }
    }
    U64 content = 0;
    while (i < bytes && text[i] != '\r' && text[i] != '\n') {
        content += utf8_unit_width(text, i, bytes);
        i += utf8_is_wtf8_surrogate(text, i, bytes) ? 3 : utf8_seq_len(text[i]);
    }
    view->content = content;
    view->unit_offset = units;
    view->eol_len = 0;
    view->eol0 = 0;
    view->eol1 = 0;
    if (i < bytes) {
        view->eol0 = text[i];
        view->eol_len = 1;
        if (text[i] == '\r' && i + 1 < bytes && text[i + 1] == '\n') {
            view->eol_len = 2;
            view->eol1 = '\n';
        }
    }
    cursor->line = line;
    cursor->unit_offset = units;
    cursor->live = 1;
    return true;
}

bool store_line_first(ArcState* state, TextDocId id, Version version, LineCursor* cursor, LineView* view) {
    Store* store = S(state);
    DocVer* ver = find_ver(find_doc(store, id), version);
    if (!ver || !cursor || !view) return false;
    memset(cursor, 0, sizeof(LineCursor));
    memset(view, 0, sizeof(LineView));
    if (ver->form == DocForm::Empty) {
        cursor->live = 1;
        return true;
    }
    if (ver->form == DocForm::Page) return page_line_view(store, ver, 0, cursor, view);
    if (ver->form != DocForm::Tree) return false;
    return fill_line_cursor(store, ver, 0, cursor, view);
}

bool store_line_seek(ArcState* state, TextDocId id, Version version, U64 line, LineCursor* cursor, LineView* view) {
    Store* store = S(state);
    DocVer* ver = find_ver(find_doc(store, id), version);
    if (!ver || !cursor || !view || line >= ver->line_count) return false;
    if (ver->form == DocForm::Empty) return line == 0 && store_line_first(state, id, version, cursor, view);
    if (ver->form == DocForm::Page) return page_line_view(store, ver, (U32)line, cursor, view);
    if (ver->form != DocForm::Tree) return false;
    return fill_line_cursor(store, ver, line, cursor, view);
}

bool store_line_next(ArcState* state, TextDocId id, Version version, LineCursor* cursor, LineView* view) {
    DocVer* ver = find_ver(find_doc(S(state), id), version);
    if (!ver || !cursor || !view || !cursor->live) return false;
    if (ver->form == DocForm::Empty) {
        cursor->live = 0;
        return false;
    }
    U32 next = cursor->line + 1;
    if (next >= ver->line_count) {
        cursor->live = 0;
        return false;
    }
    return store_line_seek(state, id, version, next, cursor, view);
}

bool store_stats(ArcState* state, TextDocId id, StoreStats* stats) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    DocVer* ver = current(doc);
    if (!ver || !stats) return false;
    memset(stats, 0, sizeof(StoreStats));
    stats->version = ver->version;
    stats->form = ver->form;
    stats->bytes = ver->bytes;
    stats->units = ver->units;
    stats->line_count = ver->line_count;
    stats->piece_root = TextRootId{ver->piece_root.v};
    stats->line_root = TextRootId{ver->line_root.v};
    stats->page_cap = ver->page_cap;
    stats->page = ver->page;
    if (ver->form == DocForm::Page && ver->page.v < store->page_count) stats->page_version = store->pages[ver->page.v].version;
    if (ver->form == DocForm::Tree) {
        stats->piece_count = piece_count_of(store, ver->piece_root);
        stats->piece_units = piece_units_of(store, ver->piece_root);
        stats->line_units = piece_units_of(store, ver->piece_root);
        stats->line_nodes = ver->line_count;
    } else {
        stats->line_nodes = ver->line_count;
        stats->line_units = ver->units;
        stats->piece_units = ver->units;
    }
    U8* text = (U8*)arena_alloc(temp_arena(store), ver->bytes * 3 + 4, 1);
    U64 n = copy_units(store, ver, 0, ver->units, text, ver->bytes * 3 + 4);
    U64 content = 0;
    U64 max_line = 0;
    U64 i = 0;
    while (i < n) {
        if (text[i] == '\r' || text[i] == '\n') {
            if (content > max_line) max_line = content;
            content = 0;
            if (text[i] == '\r' && i + 1 < n && text[i + 1] == '\n') {
                stats->lf_crlf++;
                i += 2;
            } else if (text[i] == '\r') {
                stats->lf_cr++;
                i += 1;
            } else {
                stats->lf_lf++;
                i += 1;
            }
        } else {
            U32 w = utf8_unit_width(text, i, n);
            U32 len = utf8_is_wtf8_surrogate(text, i, n) ? 3 : utf8_seq_len(text[i]);
            if (i + len > n) len = 1;
            content += w;
            i += len;
        }
    }
    if (content > max_line) max_line = content;
    stats->max_line_units = max_line;
    for (Root* r = doc_head(doc); r; r = r->next == &doc->sentinel ? nullptr : r->next) {
        if (r->ver.live) stats->live_versions++;
    }
    stats->record_count = store->buf_count;
    for (U32 r = 0; r < store->buf_count; r++) {
        if (store->bufs[r].refs > 0) stats->live_records++;
        if (store->bufs[r].refs == 0) stats->collectible_records++;
    }
    if (store->node_color) {
        for (U32 i = 0; i < store->node_count; i++) {
            if (store->node_color[i] == (U8)GcColor::White) stats->gc_white++;
            else if (store->node_color[i] == (U8)GcColor::Grey) stats->gc_grey++;
            else stats->gc_black++;
            if (store->node_mutable && store->node_mutable[i]) stats->mutable_nodes++;
        }
    }
    return true;
}

static void mark_reachable(Store* store, NodeId id, U8* seen) {
    if (id.v >= store->node_count || seen[id.v]) return;
    seen[id.v] = 1;
    U8* n = sum_node_bytes(store, id);
    if (n[0] == 2) {
        for (U32 i = 0; i < n[1]; i++) mark_reachable(store, NodeId{internal_child_id(store, id, i)}, seen);
    }
}

static void refresh_mutable_nodes(Store* store) {
    if (store->node_count == 0) return;
    U8* current_seen = (U8*)arena_alloc(temp_arena(store), store->node_count + 1, 1);
    U8* old_seen = (U8*)arena_alloc(temp_arena(store), store->node_count + 1, 1);
    memset(current_seen, 0, store->node_count + 1);
    memset(old_seen, 0, store->node_count + 1);
    if (!store->node_mutable) return;
    memset(store->node_mutable, 0, store->node_count);
    for (U32 d = 0; d < store->doc_count; d++) {
        Doc* doc = &store->docs[d];
        if (!doc_current_is_last(doc)) {
            for (Root* r = doc_head(doc); r; r = r->next == &doc->sentinel ? nullptr : r->next) {
                if (!r->ver.live || r->ver.form != DocForm::Tree) continue;
                mark_reachable(store, r->ver.piece_root, old_seen);
            }
            continue;
        }
        DocVer* cur = current(doc);
        if (cur && cur->form == DocForm::Tree) mark_reachable(store, cur->piece_root, current_seen);
    }
    for (U32 i = 0; i < store->node_count; i++) store->node_mutable[i] = (current_seen[i] && !old_seen[i]) ? 1 : 0;
}

static void shade_node(Store* store, NodeId id) {
    if (id.v >= store->node_count) return;
    if (store->gc_phase != GcPhase::Mark) return;
    if (store->node_color[id.v] != (U8)GcColor::White) return;
    store->node_color[id.v] = (U8)GcColor::Grey;
    if (store->grey_count == store->grey_cap) {
        U32 cap = store->grey_cap ? store->grey_cap * 2 : 64;
        U32* next = (U32*)arena_alloc(store->arena, sizeof(U32) * cap, 4);
        if (store->grey) memcpy(next, store->grey, sizeof(U32) * store->grey_count);
        store->grey = next;
        store->grey_cap = cap;
    }
    store->grey[store->grey_count++] = id.v;
}

static void gc_begin(Store* store) {
    if (store->node_count == 0) {
        store->gc_phase = GcPhase::Idle;
        return;
    }
    if (store->node_color_cap < store->node_count) {
        U32 next_cap = store->node_color_cap ? store->node_color_cap : 64;
        while (next_cap < store->node_count) next_cap *= 2;
        store->node_color = (U8*)arena_alloc(store->arena, next_cap, 1);
        store->node_mutable = (U8*)arena_alloc(store->arena, next_cap, 1);
        store->node_color_cap = next_cap;
    }
    for (U32 i = 0; i < store->node_count; i++) store->node_color[i] = (U8)GcColor::White;
    store->grey_count = 0;
    store->gc_phase = GcPhase::Mark;
    store->sweep_node = 0;
    for (U32 d = 0; d < store->doc_count; d++) {
        Doc* doc = &store->docs[d];
        for (Root* r = doc_head(doc); r; r = r->next == &doc->sentinel ? nullptr : r->next) {
            if (!r->ver.live || r->ver.form != DocForm::Tree) continue;
            shade_node(store, r->ver.piece_root);
        }
    }
}

void store_gc_begin(ArcState* state) { gc_begin(S(state)); }

U32 store_gc_step(ArcState* state, U32 budget) {
    Store* store = S(state);
    if (budget == 0) budget = 1;
    if (store->gc_phase == GcPhase::Idle) return 0;
    if (store->gc_phase == GcPhase::Mark) {
        U32 done = 0;
        while (done < budget && store->grey_count > 0) {
            NodeId id{store->grey[--store->grey_count]};
            if (id.v >= store->node_count) continue;
            if (store->node_color[id.v] == (U8)GcColor::Black) continue;
            U8* n = sum_node_bytes(store, id);
            if (n[0] == 2) {
                for (U32 i = 0; i < n[1]; i++) shade_node(store, NodeId{internal_child_id(store, id, i)});
            }
            store->node_color[id.v] = (U8)GcColor::Black;
            done++;
        }
        if (store->grey_count == 0) {
            store->gc_phase = GcPhase::SweepNodes;
            store->sweep_node = 0;
            store->node_free_count = 0;
        }
        return done;
    }
    if (store->gc_phase == GcPhase::SweepNodes) {
        U32 done = 0;
        while (done < budget && store->sweep_node < store->node_count) {
            U32 id = store->sweep_node++;
            if (store->node_color[id] == (U8)GcColor::White) {
                release_leaf_bufs(store, NodeId{id});
                if (store->node_free_count < store->node_free_cap) store->node_free[store->node_free_count++] = id;
            }
            done++;
        }
        if (store->sweep_node >= store->node_count) {
            store->gc_phase = GcPhase::SweepRecords;
            store->sweep_buf = 0;
        }
        return done;
    }
    store->sweep_buf = store->buf_count;
    refresh_mutable_nodes(store);
    store->gc_phase = GcPhase::Idle;
    return budget;
}

bool store_gc_pending(ArcState* state) { return S(state)->gc_phase != GcPhase::Idle; }

void store_collect(ArcState* state, TextDocId id, Version version) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc || doc->ver_count == 0) return;
    DocVer* cur = current(doc);
    I32 limit = version.v;
    if (limit >= cur->version.v) limit = cur->version.v - 1;
    Root* r = doc_head(doc);
    while (r && r != doc_tail(doc)) {
        Root* next = r->next == &doc->sentinel ? nullptr : r->next;
        if (r->ver.live && r->ver.version.v <= limit) {
            r->ver.live = 0;
            if (r->ver.form == DocForm::Page) release_page(store, r->ver.page);
            r->prev->next = r->next;
            r->next->prev = r->prev;
            doc->ver_count--;
            r->prev = nullptr;
            r->next = store->root_free;
            store->root_free = r;
        }
        r = next;
    }
    for (U32 i = 0; i < store->buf_count; i++) store->bufs[i].refs = 0;
    for (U32 d = 0; d < store->doc_count; d++) {
        Doc* live_doc = &store->docs[d];
        for (Root* live = doc_head(live_doc); live; live = live->next == &live_doc->sentinel ? nullptr : live->next) {
            if (!live->ver.live) continue;
            if (live->ver.form == DocForm::Tree) retain_tree_bufs(store, live->ver.piece_root);
            if (live->ver.form == DocForm::Page) retain_page(store, live->ver.page);
        }
    }
    gc_begin(store);
    while (store->gc_phase != GcPhase::Idle) store_gc_step(state, 64);
}

bool store_current_nodes_mutable(ArcState* state, TextDocId id) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc_current_is_last(doc)) return false;
    refresh_mutable_nodes(store);
    DocVer* cur = current(doc);
    if (!cur || cur->form != DocForm::Tree) return doc_current_is_last(doc);
    return store->node_mutable && store->node_mutable[cur->piece_root.v];
}

void store_collect_all(ArcState* state, TextDocId id) {
    Doc* doc = find_doc(S(state), id);
    if (!doc || doc->ver_count == 0) return;
    store_collect(state, id, current(doc)->version);
}

}
