import { mkdir, writeFile } from 'node:fs/promises';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { TextDocument } from '../oracle/node_modules/vscode-languageserver-textdocument/lib/esm/main.js';

const root = dirname(fileURLToPath(import.meta.url));
const outPath = join(root, '..', 'bench', 'edits-20k-multiline-deletes.json');
const seed = 20261227;
const targetBytes = 20 * 1024;
const avgLineChars = 100;
const maxDeletes = 1000;

function mulberry32(a) {
  return function rand() {
    a |= 0;
    a = (a + 0x6d2b79f5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

const rand = mulberry32(seed);

function randInt(n) {
  if (n <= 0) return 0;
  return Math.floor(rand() * n);
}

function lineContentLength(doc, line) {
  const start = doc.offsetAt({ line, character: 0 });
  const end = line + 1 < doc.lineCount ? doc.offsetAt({ line: line + 1, character: 0 }) : doc.getText().length;
  const slice = doc.getText().slice(start, end);
  const eol = slice.match(/\r\n$|\n$|\r$/);
  return slice.length - (eol ? eol[0].length : 0);
}

function makeInitial() {
  const lines = [];
  let bytes = 0;
  while (bytes < targetBytes) {
    const len = 90 + randInt(21);
    const line = String.fromCharCode(97 + (lines.length % 26)).repeat(len);
    const next = bytes + line.length + (bytes + line.length < targetBytes ? 1 : 0);
    if (next > targetBytes && bytes > 0) break;
    lines.push(line);
    bytes += line.length;
    if (bytes < targetBytes) {
      bytes += 1;
    }
  }
  let text = lines.join('\n');
  if (text.length > targetBytes) text = text.slice(0, targetBytes);
  while (text.length < targetBytes) text += 'x';
  return text;
}

function pickMultilineDelete(doc) {
  if (doc.lineCount < 2) return null;
  const startLine = randInt(doc.lineCount - 1);
  const maxSpan = Math.min(8, doc.lineCount - 1 - startLine);
  if (maxSpan < 1) return null;
  const endLine = startLine + 1 + randInt(maxSpan);
  const startChar = randInt(lineContentLength(doc, startLine) + 1);
  const endChar = randInt(lineContentLength(doc, endLine) + 1);
  return {
    range: {
      start: { line: startLine, character: startChar },
      end: { line: endLine, character: endChar },
    },
    text: '',
  };
}

const initial = makeInitial();
let doc = TextDocument.create('file://bench-20k', 'text', 0, initial);
const openBytes = Buffer.byteLength(doc.getText(), 'utf8');
const openLines = doc.lineCount;
let contentChars = 0;
for (let line = 0; line < openLines; line++) contentChars += lineContentLength(doc, line);
const avgChars = openLines ? contentChars / openLines : 0;

const edits = [];
for (let step = 1; step <= maxDeletes; step++) {
  const change = pickMultilineDelete(doc);
  if (!change) break;
  doc = TextDocument.update(doc, [change], step);
  edits.push(change);
}

await mkdir(dirname(outPath), { recursive: true });
await writeFile(outPath, JSON.stringify({
  seed,
  kind: '20k-multiline-deletes',
  targetBytes,
  avgLineChars,
  initial,
  openBytes,
  openLines,
  avgChars: Number(avgChars.toFixed(2)),
  edits,
}, null, 0));
console.log(JSON.stringify({
  wrote: outPath,
  openBytes,
  openLines,
  avgChars: Number(avgChars.toFixed(2)),
  deletes: edits.length,
  finalBytes: Buffer.byteLength(doc.getText(), 'utf8'),
  finalLines: doc.lineCount,
}));
