# Agent notes (arc)

## Nix development environment

Always use the flake Nix development shell for builds and tests.

```bash
nix develop
make -C pe test
```

If you cannot keep an interactive shell:

```bash
nix develop -c make -C pe test
```

Do not install host clang/gtest to bypass the flake.

## Data-oriented design

Follow Data-Oriented Design. Access paths first. Process homogeneous tables. Do not switch on enums or flags while processing.

## Layout

- Do not call `malloc` / `calloc` / `realloc` / `free`.
- Header style: one line per function declaration, and every struct before any routine.

## Scratch buffers

Do not allocate scratch buffers on the heap, in an arena, or in a growable table. A scratch buffer may live only on the stack, and only for a bounded local window.

Prefer real nodes and intrusive links over a temporary array of node ids or records. Allocate the first node, fill it, and point the root at that node. Allocate the next node, reserve the link slot in the previous node, set that link to the new node, then fill and continue. Node processing walks those links. It does not collect the chain into a scratch buffer.

When the working set is larger than a stack window, process full pages or segments, in the same way merge sort writes and merges runs. Keep each page in the owning store. Do not copy the whole document, tree, or table into a temporary buffer.

## Public API

The public-facing API must be minimal.

## Data structure internals

Do not leak data structure internals. Container layout lives in private store headers. Public headers expose an incomplete type, the opaque pointer, and the API. ID types remain public value types so callers can keep them on the stack. Only the owning container may read or write layout fields, SoA columns, or raw ID indexes. External code uses typed IDs, accessors, and first/next/empty. Do not publish column pointers, count-as-ID cursors, or unwrap helpers that expose the internal index.

## Identifiers

Never use an integer as an ID. Always use a specific type such as `NodeId` or `AstId`. That type contains an integer or a pointer.

## Enums

All enums must be typed. Write the underlying type on the enum, as in `enum LineEol : U8`. Never use a `U32` as an enum.

## Tree algorithms

Forbid recursion in tree algorithms. Walk, search, insert, delete, split, merge, rebalance, and validate with an explicit stack.

## State and globals

No static variables, no globals, and no `thread_local`. Compiler state lives in a threaded `ArcState*` passed first. Container routines stay table-first. File-local helper functions may stay `static`; they must not keep storage.
