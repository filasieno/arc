# Oracle edge cases

JSON cases for comparing `piecetable3` with the `vscode-languageserver-textdocument` Oracle.

Each file is one case:

```json
{
  "name": "short unique name",
  "steps": [ ... ]
}
```

Steps use `create`, `update`, `getText`, `positionAt`, `offsetAt`, and `lineCount`. Documents stay under 12000 UTF-8 bytes. Lines stay within 16384 lines and 10000 characters.

These files are new cases. They reuse edge ideas from the existing harnesses with different names and payloads.

## Categories

| Files | Category |
| --- | --- |
| `000`–`009` | Empty documents, ASCII insert/delete/replace, quotes, backslashes, tabs, full replace, whole-document delete, empty-range insert |
| `010`–`013` | UTF-8 widths: 2-byte Latin, 3-byte BMP, 4-byte supplementary, mixed widths |
| `014`–`017` | Combining marks and emoji ZWJ sequences |
| `018`–`023` | BOM, replacement character, U+FFFF, U+10000, U+10FFFF |
| `024`–`029` | UTF-16 positions versus code points; `getText` and edits that start or end inside a surrogate pair |
| `030`–`039` | JSON `\u` escapes, unpaired surrogates, reversed surrogate pairs, NUL and other C0 controls, NEL/LS/PS |
| `040`–`050` | LF, CR, CRLF, mixed EOL, empty lines, leading and trailing newlines |
| `051`–`059` | CRLF join (CR then insert LF, LF then insert CR), split CRLF, delete the middle of CRLF, join lines, insert a newline mid-line |
| `060`–`079` | Multi-line replace/insert/delete, reversed ranges, ranges past end of line or document, batched updates, negative positions, `getText`/`offsetAt` inside CRLF |
| `080`–`084` | Lone CRLF, adjacent CR/LF combinations, UTF-8 on CRLF lines |
| `085`–`088` | 16-byte slice boundaries, a 2000-character line, many short lines |
| `089`–`099` | Sequential versions, past-end UTF-16 queries, edits after mixed Unicode/EOL, ZWJ and combining-mark edge edits |
| `100`–`115` | Follow-up cases around mid-pair cuts, lone-surrogate inserts, JSON `\u`/`\b`/`\f` escapes, and pair cuts combined with EOL joins |

## Likely divergence points

A live compare of these 116 cases, including about 100 fuzz queries after each create and update, currently finds two difference families:

- JSON decode in the piecetable3 harness server leaves `\uXXXX`, `\b`, and `\f` as literal letters. The Oracle decodes them. The live compare parses each case and re-serializes it, so this shows up for escapes that `JSON.stringify` emits again: unpaired surrogates, C0 controls, `\b`, and `\f`. Examples: `032`–`036`, `039`, `104`–`105`, `108`–`109`.
- `getText` of a range that cuts a UTF-16 surrogate pair: the store writes WTF-8 for the lone half, and the harness JSON encoder emits those bytes raw. Node then reads them as U+FFFD. The Oracle returns `\uDxxx`. Examples: `012`–`013`, `016`–`017`, `022`–`029`, `100`–`103`, `110`–`115`.

CRLF join/split, reversed ranges, batched updates, and 16-byte slice edges currently match.

Observed mismatches:

- `getText` or `update` that leaves a lone UTF-16 surrogate, including ranges that cut a pair: `017`, `022`–`029`, `084`. The Oracle emits `\uDxxx`. piecetable3 currently emits WTF-8 bytes, which decode as U+FFFD on a UTF-8 JSON read.
- JSON `\uXXXX` for unpaired surrogates and C0 controls: `032`–`036`, `039`. piecetable3 currently keeps the escape letters (`u`, `d800`, …) instead of the decoded unit.
- JSON `\b` and `\f`: `036`. piecetable3 currently stores `b` and `f`.

Still useful even when they currently match: CRLF join/split (`051`–`054`, `074`), reversed and past-end ranges (`063`–`067`, `073`, `075`), batched updates (`069`–`072`), and 16-byte slice edges (`085`–`086`).
