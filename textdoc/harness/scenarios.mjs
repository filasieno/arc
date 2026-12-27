import { spawn } from 'node:child_process';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { performance } from 'node:perf_hooks';
import { TextDocument } from '../oracle/node_modules/vscode-languageserver-textdocument/lib/esm/main.js';

const root = dirname(fileURLToPath(import.meta.url));
const outDir = join(root, '..', 'build', 'scenarios');
const helper = join(root, '..', 'build', 'bench_scenario');
const reps = Number(process.argv[2] ?? 21);
const prealloc = Buffer.alloc(256 * 1024 * 1024, 1);

function mulberry32(a) {
  return function rand() {
    a |= 0;
    a = (a + 0x6d2b79f5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

function linesOf(count, cols, fill = 'a') {
  return Array.from({ length: count }, () => fill.repeat(cols)).join('\n');
}

function lineLengths(text) {
  return text.split('\n').map((line) => line.length);
}

function point(line, character) {
  return { line, character };
}

function insertAt(line, character, text) {
  return { range: { start: point(line, character), end: point(line, character) }, text };
}

function deleteAt(line, start, end) {
  return { range: { start: point(line, start), end: point(line, end) }, text: '' };
}

function randomMiddleInserts(text, count, seed) {
  const rand = mulberry32(seed);
  const lengths = lineLengths(text);
  const edits = [];
  for (let i = 0; i < count; i++) {
    const line = Math.floor(rand() * lengths.length);
    const character = Math.floor(lengths[line] / 2);
    edits.push(insertAt(line, character, 'x'));
    lengths[line] += 1;
  }
  return edits;
}

function randomEdgeInserts(text, count, seed, where) {
  const rand = mulberry32(seed);
  const lengths = lineLengths(text);
  const edits = [];
  for (let i = 0; i < count; i++) {
    const line = Math.floor(rand() * lengths.length);
    const character = where === 'start' ? 0 : lengths[line];
    edits.push(insertAt(line, character, 'x'));
    lengths[line] += 1;
  }
  return edits;
}

function randomMiddleDeletes(text, count, seed) {
  const rand = mulberry32(seed);
  const lengths = lineLengths(text);
  const edits = [];
  for (let i = 0; i < count; i++) {
    const line = Math.floor(rand() * lengths.length);
    if (lengths[line] < 2) continue;
    const start = Math.floor(lengths[line] / 2);
    edits.push(deleteAt(line, start, start + 1));
    lengths[line] -= 1;
  }
  return edits;
}

const scenarios = [
  { name: 'middle-insert-1000x1000', initial: linesOf(1000, 1000), edits: null, build: (text) => randomMiddleInserts(text, 1000, 1) },
  { name: 'start-insert-1000x1000', initial: linesOf(1000, 1000), build: (text) => randomEdgeInserts(text, 1000, 2, 'start') },
  { name: 'end-insert-1000x1000', initial: linesOf(1000, 1000), build: (text) => randomEdgeInserts(text, 1000, 3, 'end') },
  { name: 'middle-delete-1000x1000', initial: linesOf(1000, 1000), build: (text) => randomMiddleDeletes(text, 1000, 4) },
  { name: 'middle-insert-100-short', initial: linesOf(100, 40), build: (text) => randomMiddleInserts(text, 400, 5) },
  { name: 'middle-insert-10000-lines', initial: linesOf(10000, 20), build: (text) => randomMiddleInserts(text, 1000, 6) },
  { name: 'middle-insert-long-line', initial: 'a'.repeat(100000), build: (text) => randomMiddleInserts(text, 400, 7) },
  { name: 'middle-insert-page', initial: linesOf(20, 80), build: (text) => randomMiddleInserts(text, 200, 8) },
  { name: 'promote-page-to-tree', initial: 'a'.repeat(4000), build: () => [insertAt(0, 2000, 'b'.repeat(200))] },
];

const edgeCases = [
  { name: 'empty-insert', initial: '', edits: [insertAt(0, 0, 'abc')] },
  { name: 'insert-start-and-end', initial: 'abcd', edits: [insertAt(0, 0, 'X'), insertAt(0, 5, 'Y')] },
  { name: 'delete-all', initial: 'abcd', edits: [{ range: { start: point(0, 0), end: point(0, 4) }, text: '' }] },
  { name: 'crlf-join', initial: 'ab\r\ncd', edits: [{ range: { start: point(0, 2), end: point(1, 0) }, text: '' }] },
  { name: 'crlf-split-insert', initial: 'ab\r\ncd', edits: [insertAt(0, 3, '\n')] },
  { name: 'surrogate-middle', initial: 'a\u{10400}b', edits: [insertAt(0, 2, 'x')] },
  { name: 'range-past-end', initial: 'foo\nbar', edits: [{ range: { start: point(3, 0), end: point(6, 10) }, text: 'abc123' }] },
  { name: 'reversed-range', initial: 'abcdef', edits: [{ range: { start: point(0, 4), end: point(0, 1) }, text: 'Z' }] },
  { name: 'newline-in-middle', initial: 'abcdef', edits: [insertAt(0, 3, '\n')] },
  { name: 'delete-newline', initial: 'abc\ndef', edits: [{ range: { start: point(0, 3), end: point(1, 0) }, text: '' }] },
  { name: 'page-boundary-4096', initial: 'a'.repeat(4096), edits: [insertAt(0, 2048, 'x')] },
  { name: 'tree-boundary-4097', initial: 'a'.repeat(4097), edits: [insertAt(0, 2048, 'x')] },
];

function wtf8(text) {
  const out = [];
  for (let i = 0; i < text.length; i++) {
    let unit = text.charCodeAt(i);
    if (unit >= 0xd800 && unit <= 0xdbff && i + 1 < text.length) {
      const next = text.charCodeAt(i + 1);
      if (next >= 0xdc00 && next <= 0xdfff) {
        const cp = 0x10000 + ((unit - 0xd800) << 10) + (next - 0xdc00);
        out.push(0xf0 | (cp >> 18), 0x80 | ((cp >> 12) & 0x3f), 0x80 | ((cp >> 6) & 0x3f), 0x80 | (cp & 0x3f));
        i++;
        continue;
      }
    }
    if (unit < 0x80) out.push(unit);
    else if (unit < 0x800) out.push(0xc0 | (unit >> 6), 0x80 | (unit & 0x3f));
    else out.push(0xe0 | (unit >> 12), 0x80 | ((unit >> 6) & 0x3f), 0x80 | (unit & 0x3f));
  }
  return Buffer.from(out);
}

function applyOracle(initial, edits) {
  let doc = TextDocument.create('file://bench', 'text', 0, initial);
  for (let i = 0; i < edits.length; i++) doc = TextDocument.update(doc, [edits[i]], i + 1);
  return doc;
}

function measureOracle(initial, edits) {
  for (let w = 0; w < 2; w++) applyOracle(initial, edits);
  if (global.gc) global.gc();
  const samples = [];
  for (let r = 0; r < reps; r++) {
    let doc = TextDocument.create('file://bench', 'text', 0, initial);
    for (let i = 0; i < edits.length; i++) {
      const t0 = performance.now();
      doc = TextDocument.update(doc, [edits[i]], i + 1);
      const t1 = performance.now();
      samples.push((t1 - t0) * 1e6);
    }
  }
  samples.sort((a, b) => a - b);
  const avg = samples.reduce((a, b) => a + b, 0) / samples.length;
  return { avg_ns: Math.round(avg), median_ns: Math.round(samples[Math.floor(samples.length / 2)]), text: applyOracle(initial, edits).getText() };
}

function runHelper(fixture, textPath) {
  return new Promise((resolve, reject) => {
    const child = spawn(helper, [fixture, textPath], { stdio: ['ignore', 'pipe', 'pipe'] });
    let out = '';
    let err = '';
    child.stdout.on('data', (chunk) => { out += chunk; });
    child.stderr.on('data', (chunk) => { err += chunk; });
    child.on('close', (code) => {
      if (code !== 0) reject(new Error(err || ('bench_scenario exited ' + code)));
      else resolve(JSON.parse(out));
    });
  });
}

await mkdir(outDir, { recursive: true });
const results = [];
for (const scenario of scenarios) {
  const edits = scenario.build(scenario.initial);
  const fixture = join(outDir, scenario.name + '.json');
  const textPath = join(outDir, scenario.name + '.txt');
  await writeFile(fixture, JSON.stringify({ initial: scenario.initial, edits, reps }));
  const oracle = measureOracle(scenario.initial, edits);
  const ours = await runHelper(fixture, textPath);
  const ourText = await readFile(textPath);
  const match = ourText.equals(wtf8(oracle.text));
  const row = {
    name: scenario.name,
    edits: edits.length,
    match,
    vscode_avg_us: Number((oracle.avg_ns / 1000).toFixed(2)),
    textdoc_avg_us: Number((ours.avg_ns / 1000).toFixed(2)),
    vscode_median_us: Number((oracle.median_ns / 1000).toFixed(2)),
    textdoc_median_us: Number((ours.median_ns / 1000).toFixed(2)),
  };
  results.push(row);
  console.log((match ? 'ok' : 'FAIL') + ' ' + scenario.name + ' vscode_avg_us=' + row.vscode_avg_us + ' textdoc_avg_us=' + row.textdoc_avg_us);
  if (!match) throw new Error(scenario.name + ' text mismatch');
}

const edgeResults = [];
for (const edge of edgeCases) {
  const fixture = join(outDir, 'edge-' + edge.name + '.json');
  const textPath = join(outDir, 'edge-' + edge.name + '.txt');
  await writeFile(fixture, JSON.stringify({ initial: edge.initial, edits: edge.edits, reps: 1 }));
  const oracle = applyOracle(edge.initial, edge.edits);
  await runHelper(fixture, textPath);
  const ourText = await readFile(textPath);
  const match = ourText.equals(wtf8(oracle.getText()));
  edgeResults.push({ name: edge.name, match, lineCount: oracle.lineCount });
  console.log((match ? 'ok' : 'FAIL') + ' edge ' + edge.name);
  if (!match) {
    console.log(JSON.stringify({ oracle: wtf8(oracle.getText()).toString('hex'), ours: ourText.toString('hex') }));
    throw new Error('edge ' + edge.name + ' text mismatch');
  }
}

const report = { reps, prealloc_bytes: prealloc.length, scenarios: results, edges: edgeResults };
await writeFile(join(outDir, 'report.json'), JSON.stringify(report, null, 2) + '\n');
console.log(JSON.stringify(report, null, 2));
