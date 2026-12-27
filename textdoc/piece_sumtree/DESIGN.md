# Dual-augmented sumtree piece table

Design for a new textdoc piece-table module. This document does not change the current store. The existing piece tree, line tree, tests, harness, and oracle stay as they are.

## Goal

Replace the current dual-tree document index with one piece tree whose nodes carry two additive summaries:

1. `piece_sum_size` — UTF-16 unit length of the covered text
2. `line_count` / line-break count — number of line endings in the covered text

Edits then update a single persistent tree. Line and offset queries both walk that tree. The same Google Test suite, Node harness, and VS Code oracle remain the acceptance surface.

The hard case is a single line that has been split into a large number of pieces, including the 1K-class case: a line of about 1K characters, or a line that has accumulated on the order of 1K pieces after repeated middle-of-line edits. Indexing must stay logarithmic in the piece count. Walking every piece on that line is allowed only when the caller asked for the line's bytes.

## Constraints

- New module only. Do not edit `textdoc/src/store/piece_tree.*`, `textdoc/src/store/line_tree.*`, or the current store call sites in this design step.
- Reuse 100% of `textdoc/test/test_textdoc.cpp`, `textdoc/harness/*`, and `textdoc/oracle/*`.
- Public store API in `textdoc/include/textdoc/store.hpp` stays the contract: `positionAt`, `offsetAt`, line range, EOL, piece/line iterators, stats, persistence, GC.
- Coordinates stay UTF-16 units. Line endings are `\n`, `\r`, and `\r\n`. A trailing newline produces an empty last line. Empty documents have one line.
- No `malloc` / `free`. Compiler and store state stay in threaded objects. Node layout stays owned by the new module.
- This step is design only. Nothing is built.

## Current dual tree

Today a tree-form version keeps two B-trees:

| Tree | Leaf payload | Node sums | Query role |
| --- | --- | --- | --- |
| Piece tree | pieces, up to 15 per leaf, fan-out 40 | unit sum, byte sum, piece count | text, snapshots, piece iteration |
| Line tree | one record per line: content length + EOL, up to 30 per leaf, fan-out 31 | unit sum, line count | `positionAt`, `offsetAt`, line range, EOL, line iteration |

Every range edit currently:

1. seeks and splices the piece tree
2. maps the edit to a line span with `line_of_offset` / `line_leaf_at`
3. rebuilds the affected `LineLeaf` records, including CRLF join cases
4. seeks and splices the line tree
5. rebalances both trees

That second tree makes line queries cheap: `line_leaf_at` returns start offset, content length, and EOL in one descent. The cost is paid on every edit. The line tree also duplicates the document: its unit sum must match the piece tree, GC must mark both roots, and persistence must version both roots. Stress and range-query benches spend edit time in both structures. The dual tree is the slow path this design removes.

Pieces already store `line_feed_cnt`, and records already store `line_starts`. The current piece tree does not use those fields as a search index.

## Proposed module

New directory: `textdoc/piece_sumtree/`.

Later implementation files, not created by this design step:

- `piece_sumtree.hpp` / `piece_sumtree.cpp` — persistent B-tree of pieces, dual sums, replace, iterators
- `line_index.hpp` / `line_index.cpp` — line/offset queries derived from the piece tree
- `check_sumtree.cpp` — invariant walk for the new tree

The module owns its node bytes. Callers use typed roots, accessors, and first/next/seek. Until an explicit wiring change, the running server continues to use the current store.

When the module is later wired, it implements the same `store_*` entry points. Tests and the harness keep talking to that API. Oracle comparison stays unchanged.

## Tree shape

Keep the current piece-tree geometry unless measurement says otherwise:

- 512-byte nodes
- leaf capacity 15, minimum 7
- internal fan-out 40, minimum 20
- path-copying persistence, same occupancy rebalance

Leaves store the same piece slots used today: record id + byte span, or an inline payload of 1..9 bytes. Each piece already has `unit_len` and `line_feed_cnt`.

Each node stores:

| Field | Meaning |
| --- | --- |
| `units` | `piece_sum_size` of the subtree |
| `bytes` | UTF-8/WTF-8 byte length of the subtree |
| `breaks` | line endings fully contained in the subtree, after CRLF joining |
| `starts_lf` | first byte of the subtree is `\n` |
| `ends_cr` | last byte of the subtree is `\r` |
| `present` | subtree has at least one byte |
| `pieces` | piece count |

Document line count is `breaks + 1` whenever the version is non-empty or empty. That matches the current rule that `""` and `"a\n"` have 1 and 2 lines.

Internal child slots can keep the current `(child_id, child_units)` pair. Line-break seeks read the child's stored mark. Caching `child_breaks` in the slot would widen the slot and force a lower fan-out; that is optional later work.

## Line-break monoid

A line ending is not always inside one piece. `\r` at the end of piece A and `\n` at the start of piece B are one `\r\n`. Isolated per-piece counts would report two endings. The summary therefore has to be a monoid, not a plain integer sum.

Piece mark, computed from the piece text:

- `breaks` = endings counted inside that piece alone (`\r\n` inside the piece is one ending)
- `starts_lf` = text begins with `\n`
- `ends_cr` = text ends with `\r`
- `present` = length > 0

Combine left then right:

```
if left is empty: return right
if right is empty: return left
breaks = left.breaks + right.breaks - (left.ends_cr && right.starts_lf)
starts_lf = left.starts_lf
ends_cr = right.ends_cr
present = 1
```

The combine is associative. Parent refresh walks children in order and folds marks. A CRLF that sits on a leaf boundary, an internal-node boundary, or a later split stays one ending.

`line_feed_cnt` on the piece remains the isolated count. The tree mark is the joined count.

## Perfect indexing

Perfect indexing means every coordinate query is a tree descent plus a bounded scan of one piece, independent of how many pieces sit on the target line.

Two search keys on the same tree:

- Seek by units: walk `piece_sum_size` until the unit offset falls in a child or piece. This is the current piece-tree seek.
- Seek by line: walk joined `breaks` until the target ending falls in a child or piece.

Queries:

| Query | Algorithm | Cost |
| --- | --- | --- |
| offset → piece | unit-sum descent | O(log P) |
| offset → line/column | count endings that finish at or before the offset; line start is the offset after ending `line-1`; column is offset − start, clamped to line content | O(log P + piece scan) |
| line → start offset | line 0 starts at 0; line L starts after ending L−1 | O(log P + piece scan) |
| line content length | `start(L+1) − start(L) − eol_len(L)`, or `units − start(L)` on the last line | two line seeks |
| line range / EOL | same two seeks, then read 1–2 EOL bytes | O(log P) |
| line iterator seek | same as line → start, then fill `LineView` | O(log P) |
| line iterator next | seek `line+1` | O(log P) |
| full text / snapshot | existing piece walk | O(P) |

`P` is the piece count. A line that occupies 1K pieces never appears as a 1K-step scan in these queries.

Column clamping matches current `positionAt`: an offset that lands inside `\r\n` stays on that line, and the character equals the line content length.

### Ending that finishes at or before an offset

A line number at offset `u` is the number of endings whose last unit is `≤ u`. If `u` points at `\r` or at the `\n` of `\r\n`, that ending has not finished, so the offset is still on the current line.

If a node ends with `\r` and the next byte is `\n`, the joined ending finishes one unit after the node. When the query offset equals the node end, that ending is not counted yet.

### Finding the K-th ending

Walk from the root. At each node, fold child marks with the prefix mark of everything already skipped. If the previous text ends with `\r` and this child starts with `\n`, the child's first isolated ending is the second half of a joined CRLF and does not consume a new index.

Inside the chosen piece, take the local isolated ending, then if that ending is a trailing `\r` and the next document byte is `\n`, the EOL length is 2 and the next line starts after that `\n`.

### Inside one piece

A piece may be large. Records created from text are currently split at 64 KiB, and each record already builds `line_starts`. Within a record-backed piece:

- binary search `line_starts` for the local ending or for the line that contains a local offset
- if the piece is a slice, adjust by `piece.start.byte` and handle a trailing `\r` or `\n` whose pair continues past `piece.end.byte`

Inline pieces are at most 9 bytes and can be scanned directly.

This keeps the 10,000-character-line test and any 64 KiB piece inside one bounded local lookup.

## 1K edge case

Three related shapes show up in practice:

1. One line of about 1K characters, stored as one piece after open.
2. The same line after many middle inserts, now a large number of small pieces, possibly near 1K pieces.
3. A long line stored as several ~1K pieces.

Shape 1 is already cheap: one piece, local `line_starts` or a short scan.

Shape 2 is the one that breaks a naive single tree. If line length is computed by walking from the line start until the next newline, cost grows with pieces on that line. After 1K edits on one line, `getLineRange`, `offsetAt`, and `positionAt` would become linear in those pieces. The current line tree avoids that by storing content length per line, which is why it exists, and why it is expensive to maintain.

The dual-augmented tree handles shape 2 without a second tree:

- line start: seek ending `L−1` by break sums, O(log P)
- next line start: seek ending `L`, O(log P)
- content length: subtract, O(1) after those seeks
- pieces on the line are not visited

Shape 3 is the same algorithm. Piece size only affects the local scan, and `line_starts` keeps that scan logarithmic in the endings inside the piece.

Byte extraction of the line still walks the pieces that cover it. That cost is required by the output size and the piece count, and it is not part of indexing.

Optional later reductions of piece count, not required for correctness:

- coalesce adjacent slices of the same record when they remain contiguous
- merge neighboring inline pieces, as the current store already does
- a 1K piece-size cap, which bounds local scans and raises piece count

A 1K cap is a locality trade, not the indexing strategy. Perfect line indexing comes from break sums plus two seeks.

## Edit path

A range edit touches only the piece tree:

1. Convert the LSP range to unit offsets with the line index above.
2. Seek the start and end pieces by `piece_sum_size`.
3. Split boundary pieces, drop the covered span, insert new pieces.
4. Refresh ancestor `units`, `bytes`, `breaks`, and boundary flags.
5. Rebalance by piece occupancy.
6. Set version `units`, `bytes`, and `line_count = breaks + 1` from the new root mark.

No line-span rebuild, no `splice_lines`, no second rebalance. CRLF joins that used to need special line-tree cases fall out of the monoid: inserting `\n` after `\r` changes boundary flags and the joined break count on refresh.

Small documents can still demote to the existing page form. That policy lives in the store, not in the tree.

## Persistence, GC, stats

- One live tree root per tree-form version. `line_root` can alias `piece_root` so existing persistence tests that snapshot both roots still observe a versioned line root.
- GC marks piece-tree nodes only. Leaf record refcounts stay as they are.
- `StoreStats.line_units` equals document units. `StoreStats.line_nodes` can report `line_count` so the current invariant `line_nodes == line_count` still holds without a line tree.
- Tree invariant checks in the new module verify occupancy, unit/byte sums, and that stored marks equal a recomputed monoid fold. They do not look for line-tree node kinds 3 and 4.

Public tests call `store_check_tree_invariants`. That function is part of the store implementation. The new module ships its own checker. Test files stay unchanged.

## Other options

| Option | Line query | Edit | 1K-piece line | Notes |
| --- | --- | --- | --- | --- |
| Current dual tree | O(log L) | two splices | cheap, line record stores length | edit path is the current bottleneck |
| Dual-augmented piece sumtree | O(log P) | one splice | cheap, two break seeks | recommended |
| VS Code-style piece tree | O(log P) | one splice | cheap if line feeds are summed | same family; must still join CRLF across pieces |
| Explicit line-start array | O(1) / O(log L) | rewrite or shift tails | cheap | edit of an early line moves every later start |
| Fenwick / segment tree over lines | O(log L) | point updates plus rebuild on splits | cheap | still a second structure; line identity changes on insert/delete |
| Per-line piece lists | O(1) line header | move pieces across lists | walk or stored length | lists fragment; cross-line pieces are awkward |
| Gap buffer or classic piece table without line sums | O(n) or extra index | cheap local edit | poor | fails LSP line/column traffic |
| Scan pieces on the line | O(pieces on line) | one splice | fails the 1K-piece case | not perfect indexing |
| Cap every piece at 1K and rebuild line starts | local scans stay small | more pieces | still needs a line index | cap alone does not index lines |

The dual-augmented sumtree is the option that keeps one persistent structure, one edit path, and logarithmic line indexing when a line is split into many pieces.

A line-start array or Fenwick tree can beat O(log P) on pure line lookup. They add edit maintenance that this store is trying to drop. They remain fallback choices if later benches show break-sum seeks dominating, which is unlikely next to piece splice and text copy.

## Implementation notes

The module is implemented under `textdoc/piece_sumtree/` and does not edit the previous store sources.

Node size is `TEXTDOC_NODE_BYTES`, default 512, and can be changed for benchmarks with `make -C textdoc/piece_sumtree NODE_BYTES=1024`. Leaf and fan-out capacities are derived from that size.

Slotted pages are used for leaf values. Embedded text is variable length, so a slot directory belongs with the index. Internal nodes do not need a heap: child ids are fixed width. Index arrays sit at the top of the page immediately after the header. Values sit at the bottom of the page. Seek reads the top arrays first and touches a value only after the child or piece is chosen.

One AllocTable-style heap serves every text document in the store. Piece ids stay in an unmovable side pool: line starts, refcounts, version, document id, and the payload offset. Allocator block headers live in the shared heap so free spans can coalesce; those headers are not text-piece headers, and the payload bytes stay headerless. Small free blocks sit in 64 bins selected by a freelist mask. Larger free blocks are chosen by best fit. The wild block supplies fresh space. Free coalesces with adjacent free or wild neighbors. Collect returns dead piece spans to the shared table and coalesces again. AllocTable itself does not move live blocks; live payload offsets stay stable, and a heap grow copies the whole image so those offsets remain valid. Opening a large document allocates one shared-table block and copies the decoded bytes into that payload once.

Small inserts of 1..9 bytes, including newline-only inserts, become embedded pieces. Adjacent embedded pieces merge. A newline-only insert longer than 9 bytes becomes one buffer piece. Inserts of 10 or more bytes append one headerless buffer piece.

Edits use layered split and concat. Split walks down and divides the leaf, then rebuilds each side. Concat joins trees of equal height directly and otherwise concatenates along the facing edge, splicing a taller join result into the parent and splitting that parent if it overflows. Occupancy repair then borrows or merges upward.

## Module boundary and later wiring

- New sources live only in `textdoc/piece_sumtree/`.
- Current `piece_tree` and `line_tree` sources stay readable and runnable.
- Tests, harness cases, fuzzers, and the oracle are not rewritten.
- `make -C textdoc/piece_sumtree test` builds the new backend and runs the existing Google Test suite, harness, and oracle.
- Acceptance is that unchanged suite: Google Test, harness versus oracle, data-driven cases, UTF-8 edge cases, and the fuzz matrix.

## Implementation order, when coding starts

1. Node marks, monoid refresh, and a checker that recomputes marks.
2. Unit seek, unchanged in spirit from the current piece tree.
3. Break seek, line start, line length, offset/position, EOL.
4. Piece replace and occupancy rebalance, with mark refresh on the path.
5. Iterators: piece iterators as today; line iterators implemented by line seek.
6. Adapter that presents the current `store_*` API using the new root.
7. Run the existing test, harness, and oracle suite with no test edits.

## Risks

- CRLF split across pieces must use the monoid on every refresh, including rebalance borrows and merges.
- An offset inside `\r\n` must stay on the earlier line.
- Empty tree leaves must report `breaks = 0` and line count 1.
- Inline pieces and record slices must recompute marks from bytes, not from stale `line_feed_cnt` alone, after a split.
- `line_starts` are record-absolute; sliced pieces must clip them to `[start, end)`.
- Alias of `line_root` to `piece_root` must stay consistent in stats, GC, and persistence.

## Acceptance for the later implementation

The new module is done when the unchanged tests, harness, and oracle pass, and when these queries stay logarithmic on a document whose single line has been split into a large number of pieces:

- `offsetAt` / `positionAt`
- `getLineRange` / EOL
- line iterator seek

Copying that line's text may still visit every piece on the line.
