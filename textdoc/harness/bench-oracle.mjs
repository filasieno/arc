import { readFile } from 'node:fs/promises';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { performance } from 'node:perf_hooks';
import { TextDocument } from '../oracle/node_modules/vscode-languageserver-textdocument/lib/esm/main.js';

const root = dirname(fileURLToPath(import.meta.url));
const fixture = process.argv[2] ?? join(root, '..', 'bench', 'edits-1000.json');
const data = JSON.parse(await readFile(fixture, 'utf8'));

function applyOnce() {
  let doc = TextDocument.create('file://bench', 'text', 0, data.initial);
  for (let i = 0; i < data.edits.length; i++) {
    doc = TextDocument.update(doc, [data.edits[i]], i + 1);
  }
  return doc.getText().length;
}

function memoryNow() {
  const mem = process.memoryUsage();
  return {
    rss_bytes: mem.rss,
    heap_used_bytes: mem.heapUsed,
    heap_total_bytes: mem.heapTotal,
    external_bytes: mem.external,
  };
}

function measureMemory() {
  if (global.gc) global.gc();
  const before = memoryNow();
  let doc = TextDocument.create('file://bench', 'text', 0, data.initial);
  const afterOpen = memoryNow();
  const openBytes = Buffer.byteLength(doc.getText(), 'utf8');
  const openLines = doc.lineCount;
  for (let i = 0; i < data.edits.length; i++) {
    doc = TextDocument.update(doc, [data.edits[i]], i + 1);
  }
  const afterEdits = memoryNow();
  return {
    openBytes,
    openLines,
    finalBytes: Buffer.byteLength(doc.getText(), 'utf8'),
    finalLines: doc.lineCount,
    before,
    afterOpen,
    afterEdits,
  };
}

for (let i = 0; i < 20; i++) applyOnce();

const reps = 5;
const samples = [];
let checksum = 0;
for (let r = 0; r < reps; r++) {
  const t0 = performance.now();
  const inner = 50;
  for (let i = 0; i < inner; i++) checksum += applyOnce();
  const t1 = performance.now();
  samples.push((t1 - t0) / inner);
}
samples.sort((a, b) => a - b);
const mean = samples.reduce((a, b) => a + b, 0) / samples.length;
const median = samples[Math.floor(samples.length / 2)];
const memory = measureMemory();
console.log(JSON.stringify({
  name: 'vscode-languageserver-textdocument',
  fixture,
  edits: data.edits.length,
  repetitions: reps,
  inner: 50,
  mean_ms: Number(mean.toFixed(4)),
  median_ms: Number(median.toFixed(4)),
  min_ms: Number(samples[0].toFixed(4)),
  max_ms: Number(samples[samples.length - 1].toFixed(4)),
  checksum,
  memory,
}, null, 2));
