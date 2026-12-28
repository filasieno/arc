# Piece table 3 requirements

Piece table 3 stores document text and answers UTF-16 queries for the JSON-RPC harness.

The old piece table stays in `textdoc/`. This document is the contract for `piecetable3/`.

## Scope

- Store document text as UTF-8 bytes in text records.
- Index those bytes with UTF-16 unit offsets, because VS Code and the default LSP encoding count UTF-16 code units.
- Open, replace, and query document text from the JSON-RPC wire.
- Keep the old `textdoc/` store, tests, harness, and oracle unchanged.

## Measures

Segment record nodes and text record stores measure every text span with two `U32` fields:

- `size`: UTF-8 byte length
- `code_point_size`: UTF-16 unit length

LSP `code_point_size` and `size` are different. A 4-byte character has `size` 4 and `code_point_size` 2. Public position queries keep UTF-16 addressing.

`size` is never replaced by `code_point_size`. Allocation, free, hole fit, compact, slice bounds, read, write, and store reservation always use byte `size`.

## Storage identity with the wire

**After JSON string decode, stored piece bytes must be the document bytes from the wire. Unescaped UTF-8 text is stored as the same bytes that sat between the JSON quotes.**

This is required for fast open of large documents. A 40 MB open cannot afford a second encoding of the file.

The store keeps UTF-8 document bytes. UTF-16 is an index over those bytes. The store does not keep a UTF-16 copy, a UTF-32 copy, or a rewritten UTF-8 copy of the document. JSON decode may unescape `"`, `\`, and `\uXXXX`. It must not transcode the document.

On open:

1. Read the framed JSON-RPC body.
2. Locate the document `text` string.
3. Materialize the JSON-decoded UTF-8 bytes of that string.
4. Install those bytes as the document text record.
5. Scan those same bytes once to count UTF-16 units and record `size` and `code_point_size`.

The scan may write counts, line-break tallies, and slice bounds. The scan must leave every stored text byte unchanged.

Forbidden on open of a large document:

- `utf8_decode_replace` or any pass that rewrites invalid sequences to U+FFFD in the stored record
- UTF-8 to UTF-16 conversion of the document body
- UTF-8 to WTF-8 conversion of the whole document
- A second full-document buffer whose bytes differ from the decoded wire text

One copy of the decoded text is allowed when the receive buffer cannot stay alive. That copy must be byte-identical to the decoded wire text.

## UTF-8 JSON-RPC wire

### Framing

The language-server transport is JSON-RPC 2.0. LSP frames each message as:

```
Content-Length: <n>\r\n
Content-Type: application/vscode-jsonrpc; charset=utf-8\r\n
\r\n
<n bytes of UTF-8 JSON>
```

`charset=utf-8` is the only encoding LSP accepts. The current `textdoc` harness uses a 4-byte little-endian length plus the same UTF-8 JSON body. Piece table 3 treats both framings as a byte length plus a UTF-8 JSON body.

The JSON body is a sequence of UTF-8 bytes. JSON-RPC itself adds no extra Unicode rules beyond JSON.

### Document text on the wire

LSP and the current harness send document text as a JSON string:

- `textDocument/didOpen` → `textDocument.text`
- `textDocument/didChange` → `contentChanges[].text`
- harness `create` / `update` → `text`

JSON strings are Unicode. For interchange, RFC 8259 requires the JSON text to be UTF-8 as defined by RFC 3629.

Two wire forms of that string matter:

| Wire form | Example in the JSON body | Decoded document bytes |
| --- | --- | --- |
| Unescaped UTF-8 | `"a𐐀b"` as `61 F0 90 90 80 62` | `61 F0 90 90 80 62` |
| JSON escapes | `"a\\nb"`, `"\\u20AC"`, `"\\uD834\\uDD1E"` | newline, `E2 82 AC`, `F0 9D 84 9E` |

Unescaped document text is the common large-open case. Source files rarely need JSON escapes except for `"`, `\`, and control bytes.

### Decode rule

The stored document is the JSON-decoded string, not the raw escaped spelling.

- Bytes that are not `"` , `\`, or a control that JSON already escaped are copied through unchanged.
- `\"`, `\\`, `\/`, `\n`, `\r`, `\t`, `\b`, `\f` become the one decoded byte.
- `\uXXXX` becomes the UTF-8 encoding of that BMP code unit, except for a valid surrogate pair.
- A valid pair `\uD800-\uDBFF` followed by `\uDC00-\uDFFF` becomes the 4-byte UTF-8 encoding of the supplementary code point.
- An unpaired `\uD800-\uDFFF` is kept as one UTF-16 unit. The stored form of that unit is the 3-byte WTF-8 encoding of that surrogate. That is the only allowed expansion, and it applies only to that unit.

After this decode, the stored record bytes are the document. Later reads return those bytes. The store does not decode them again into another encoding.

### Fast open path

For a large `didOpen` / `create` body:

1. Parse the JSON far enough to find the `text` string bounds.
2. If that string contains no `\`, the decoded text is the contiguous slice of the receive buffer between the quotes.
3. Keep that slice as the original record. Do not rewrite it. Do not transcode it.
4. If the string contains `\`, decode only the escaped spans into the record buffer. Unescaped spans are copied or sliced through unchanged.
5. Count UTF-16 units from the stored bytes. Do not build a UTF-16 document.

Text records are immutable. Later edits add new records. They do not rewrite a shared opened record. Only the last document version may rewrite its own live nodes in place.

### Invalid UTF-8 on the wire

RFC 3629 UTF-8 is 1 to 4 bytes per Unicode scalar and does not encode U+D800..U+DFFF.

If the JSON body contains invalid UTF-8, including a truncated sequence, CESU-8, or a raw WTF-8 surrogate (`ED A0 80`):

- The receive path may reject the message as invalid JSON text.
- If the bytes are accepted as document text, the store keeps those exact bytes.
- The UTF-16 scan must still produce a defined unit count for every stored byte, without rewriting the record.

The open path must not replace those bytes with U+FFFD in storage. Replacement would make the stored document differ from the wire and would force a full rewrite of a large open.

UTF-16 scans use `simdutf` when the span is valid UTF-8. Invalid or WTF-8 spans keep the scalar count so every stored byte still has a defined unit length.

### Outbound text

A `getText` or equivalent response writes the stored record bytes back into a JSON string.

- Valid UTF-8 bytes are emitted as UTF-8.
- `"`, `\`, and control bytes are JSON-escaped.
- A stored WTF-8 unpaired surrogate is emitted as `\uXXXX` for that UTF-16 unit.
- The response body is UTF-8 JSON.

The outbound encoder may escape. It must not change the stored record.

## UTF-16 index over UTF-8 storage

VS Code `Position.character` counts UTF-16 code units. The VS Code language client advertises only `utf-16`.

Counting rules over stored bytes:

| Stored sequence | UTF-16 units |
| --- | --- |
| 1-byte UTF-8 | 1 |
| 2-byte UTF-8 | 1 |
| 3-byte UTF-8, including a WTF-8 surrogate | 1 |
| 4-byte UTF-8 | 2 |
| Invalid byte kept from the wire | 1 |

Each text record stores `size` and `code_point_size`. Each `LineLink` and `SliceLink` stores the same pair for its span. LineVec and LineRope inner nodes store `size` and `code_point_size` sums.

`text_system_position_at` and `text_system_get_range` walk the LineVec sum tree to the line, then convert the remaining units inside that line. A seek to UTF-16 offset `N` uses those sums, then scans the hit line’s stored bytes.

ASCII spans are the fast path: byte `size` equals `code_point_size`.

### Mid-pair offsets

In `a𐐀b`, UTF-16 offsets are `0,1,2,3,4`. Offset `2` sits between the two UTF-16 units of `𐐀`. Valid UTF-8 stores `𐐀` as four bytes and has no byte address for that midpoint.

When a range or edit cuts a 4-byte character between its UTF-16 units:

1. Keep every uncut UTF-8 character as its original bytes.
2. Replace only the cut character with the WTF-8 encoding of the UTF-16 units that remain in the result.
3. Index each of those surrogate units as 1 UTF-16 unit.

`text_system_offset_at`, `text_system_position_at`, `text_system_get_range`, and `text_system_change_range` all address UTF-16 units. A mid-pair `get_range` emits the WTF-8 bytes of the selected surrogate unit.

That rewrite is local to the cut character. It is not an open-time conversion of the document.

## Record invariants

- A slice is a byte span of one text record.
- Record bytes are the document bytes.
- Concatenating slices in order yields the document.
- The sum of slice `code_point_size` values equals the document UTF-16 length.
- The original open record keeps the decoded wire bytes for the life of that version.

## Text store pages and the wild block

The text store size is a multiple of 4096 bytes.

The document store is created with one extent. The extent is the growth module. The default extent is 64 MB. `arc_state_create_cap` declares the extent. Growth adds whole extents. Growth does not double the store size. Growth is not capped at one extent.

A truncate request that is not a multiple of 4096 rounds to the next 4096-byte page. Shrink happens only on those 4096-byte page boundaries. A forced grow then adds whole extents until the store covers that rounded size.

The rightmost record is the wild block. The wild block always exists. Its size is never zero. Allocation first reuses a free hole that fits. An exact-size hole becomes the new live record. A larger hole splits and leaves the remainder free. If no hole fits, allocation takes bytes from the wild block and leaves a non-zero wild remainder. If a request would consume the whole wild block, automatic allocation grows the store in extents first so a non-zero wild remains.

The document store and the AVL record table use ECS arenas backed by a Linux memfd. Each arena sizes that memfd with `ftruncate` and maps it with `mmap` `MAP_SHARED`. Arena create and grow commit the new pages so the operating system can refuse the allocation when RAM is not available without swap.

Automatic allocation and forced allocation both test whether the memory can be provided before asking the operating system to grow the store. The checks cover the rounded extent target, the wild block, available RAM, and a probe allocation that uses the same memfd and mmap path and commits pages. If any check fails, the allocation fails and the store stays unchanged. A huge growth may fail. The probe lets the operating system refuse the allocation when RAM is not available without swap.

Growth extends the existing wild block. Growth does not create a new wild block. The wild record keeps its identity, and its size grows by the added bytes.

AVL records stay in fixed slots. They are not relocatable. Records are fixed size, so table fragmentation is not a concern. The record table grows and is not required to shrink. The default AVL table extent is 4K. The table starts at one extent and grows by whole 4K extents. Table growth does not double.

Document close, version drop, and version replace free text records whose refcount reaches zero so compact can merge those holes.

## Text documents and version roots

`TextDocTable` identifies text documents by `TextDocId`. A `TextDocId` stores a generation and the slot of a `TextDocRootRec`. `TextDocRootRec` stores the offset of the current root in `TextDocRootTable`, the generation, and the number of versions.

The root contains everything required to access one document version and is managed by a private API. A root stores the version, the generation, the LineVec tree handle and `tree_gen`, `size`, `code_point_size`, line count, and a circular doubly linked list of the previous version roots.

`TextDocTable` and `TextDocRootTable` each use their own arena. Both tables use a 4K extent. Both tables use a classical pool: an unused record sits on a free list, and a used record holds the live fields.

Generation 0 is reserved as an invalid id. Slot 0 stays free and is never added to the free list. A free root is tagged by version 0, because LSP version 0 does not exist. The root record size is a power of two so later fields can be added in place.

`TextDocTable` and `TextDocRootTable` each have invariant checks. The checks cover arena geometry, reserved slot 0, live and free record fields, free-list membership, generation, version circles, and used/free counts. A live document version count equals the number of roots in its circle, the document version equals the pointed root version, and walking exactly that many previous roots returns to the current root. A combined check also requires every live root to belong to exactly one document. `TEXTDOC_DEBUG_SLOW` runs the combined check on public entry and exit.

The text system combined check covers every pool: the text record table, document table, root table, rope table, rope version table, segment pool, and handle pool. It also checks every live document version. Each version tree must pass LineVec and LineRope invariants, including stored link generations, and the root line count, `code_point_size`, and `size` must match that tree. `TEXTDOC_DEBUG_SLOW` runs this combined check on every public `text_system` entry and exit.

## Segment records

Live records keep a typed `U8` kind. Free blocks and the wild block share `SegmentRecordFree`. The inner/leaf bit in the header distinguishes them: a free block is a leaf with a matching footer, and the wild block is an inner record with a header and no footer. Wild size is never zero. Growth extends the existing wild block.

Each live node has a 4-byte header, a body, and a 4-byte footer. The body starts with a version and a count. `LineVecId` and `LineRopeId` store the handle slot and the generation that was live when the id was issued.

`SealedLine` is the one-slice line leaf. A `LineLink` may name a SealedLine or a LineRope root. `LineLink.pad` stores that rope generation. A line with more slices uses LineRopeLeaf2, LineRopeLeaf3, and LineRope inner nodes. A one-slice line stays a SealedLine until an edit splits it. After a delete that leaves one slice, the line collapses back to a SealedLine.

LineVec inner children and LineRope inner children store the child slot in the kids array and the child generation in the following gen array.

## LineVec and LineRope

The document line index is a LineVec sum tree. Leaves hold `LineLink`s. Inner nodes hold child LineVec ids and store `size`, `code_point_size`, line-count sums, and height. Leaf height is 0. An inner node's height is one plus its children's height. Join, split, and concat read that stored height. Capacities are 2/4/8/16, chosen from the entry count. A node created in the current write keeps its handle when the count changes: the same record class is rewritten in place, and a different class allocates a new record, copies the entries, frees the previous record, and points the handle at the relocated record. Non-root occupancy follows the checker mins. Open writes the document into text records, scans those records, and packs maximum-capacity LineVec leaves. Leaf ids go into a singly linked list stored in unused LineVec records. After the leaves exist, each next inner layer is built from that list until one root remains, the unused list records are freed, and the document root is set. A last non-root leaf or inner with fewer than eight entries is rebalanced with its previous sibling so both keep the occupancy minimum. Replace and the balanced builder still pack balanced leaves and parent levels. Split walks to the cut, splits the leaf, and rebuilds both sides. Concat joins equal-height trees, merges when the combined count fits, and otherwise attaches the shorter tree on the taller edge. Span replace splits around the span, builds the replacement, and concats the three parts. Rebalance borrows from a sibling or merges, then collapses a unary root. Walks use an explicit stack.

Each non-empty line is a 2-3 LineRope of `SliceLink`s. A leaf holds 1, 2, or 3 slices. An inner node holds 2 or 3 children and stores `size`, `code_point_size`, and height. Leaf height is 0. An inner node's height is one plus its children's height. All leaves sit at the same depth. Parent `size` and `code_point_size` equal the child sums. Insert splits an overflowed leaf or inner node and walks the path with an explicit stack. Delete trims slices in place and rebalances the 2-3 rope. Empty lines keep rope id 0. Line slices stay on UTF-8 code-point boundaries so UTF-16 units stay correct across a long line.

`text_system_max_lines` reports no fixed line cap. A line may be longer than 10000 characters.

## Incremental document update

`text_system_change_range` maps the range onto lines, edits the affected line ropes, splices replacement `LineLink`s, and runs LineVec span replace. Unchanged lines keep their rope ids. `text_system_change_full` rebuilds the current version. The empty document stays one empty line with tree 0.

## Garbage collection

`text_system_gc_begin` starts a cycle and leaves painting to later budgeted steps. Paint walks handle slots and marks live handles white, skipping nodes already shaded grey. Mark shades document roots, scans children, and paints scanned nodes black. Sweep frees white nodes. Compact moves live nodes out of sparse segments.

A write during mark shades a written child grey when the parent is already black. A root store during paint or mark shades the stored tree grey. Allocation during mark shades the new node grey. Freeing a grey node unlinks it from the grey list. Sweep and compact keep a newly stored live tree black so a write after mark cannot hide it.

## Non-goals

- Replacing the running `textdoc/` server
- UTF-8 or UTF-32 position encodings
- Glyph or grapheme indexes
