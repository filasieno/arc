import { mkdir, writeFile } from 'node:fs/promises';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { TextDocument } from '../oracle/node_modules/vscode-languageserver-textdocument/lib/esm/main.js';

const root = dirname(fileURLToPath(import.meta.url));
const outPath = join(root, '..', 'bench', 'edits-1000.json');
const seed = 20261226;
const steps = 1000;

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

const alphabet = ['a', 'b', 'Z', ' ', '\n', 'x'];

function randomText() {
  const n = 1 + randInt(6);
  let out = '';
  for (let i = 0; i < n; i++) out += alphabet[randInt(alphabet.length)];
  return out;
}

function pickPoint(doc) {
  const line = randInt(doc.lineCount);
  const range = doc.getLineRange
    ? (() => {
        const start = doc.offsetAt({ line, character: 0 });
        const end = line + 1 < doc.lineCount ? doc.offsetAt({ line: line + 1, character: 0 }) : doc.getText().length;
        const eol = doc.getText().slice(start, end).match(/\r\n$|\n$|\r$/);
        const content = (end - start) - (eol ? eol[0].length : 0);
        return { end: { character: content } };
      })()
    : { end: { character: 0 } };
  return { line, character: randInt((range.end?.character ?? 0) + 1) };
}

function pickRange(doc) {
  const a = pickPoint(doc);
  const b = pickPoint(doc);
  if (a.line < b.line || (a.line === b.line && a.character <= b.character)) {
    return { start: a, end: b };
  }
  return { start: b, end: a };
}

let initial = '';
for (let i = 0; i < 40; i++) initial += 'line ' + i + ' abcdefghij\n';

let doc = TextDocument.create('file://bench', 'text', 0, initial);
const edits = [];

for (let step = 1; step <= steps; step++) {
  const text = doc.getText();
  const kind = text.length > 3500 ? 1 : text.length < 400 ? 0 : randInt(3);
  let change;
  if (kind === 0) {
    const point = pickPoint(doc);
    change = { range: { start: point, end: point }, text: randomText() };
  } else if (kind === 1) {
    change = { range: pickRange(doc), text: '' };
  } else if (rand() < 0.15) {
    change = { text: randomText() + randomText() };
  } else {
    change = { range: pickRange(doc), text: randomText() };
  }
  doc = TextDocument.update(doc, [change], step);
  edits.push(change);
}

await mkdir(dirname(outPath), { recursive: true });
await writeFile(outPath, JSON.stringify({ seed, steps, initial, edits }, null, 0));
console.log('wrote', outPath, 'edits', edits.length, 'finalLength', doc.getText().length);
