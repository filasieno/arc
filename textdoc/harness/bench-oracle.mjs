import { readFile } from 'node:fs/promises';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { performance } from 'node:perf_hooks';
import { TextDocument } from '../oracle/node_modules/vscode-languageserver-textdocument/lib/esm/main.js';

const root = dirname(fileURLToPath(import.meta.url));
const data = JSON.parse(await readFile(join(root, '..', 'bench', 'edits-1000.json'), 'utf8'));

function applyOnce() {
  let doc = TextDocument.create('file://bench', 'text', 0, data.initial);
  for (let i = 0; i < data.edits.length; i++) {
    doc = TextDocument.update(doc, [data.edits[i]], i + 1);
  }
  return doc.getText().length;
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
console.log(JSON.stringify({
  name: 'vscode-languageserver-textdocument',
  edits: data.edits.length,
  repetitions: reps,
  inner: 50,
  mean_ms: Number(mean.toFixed(4)),
  median_ms: Number(median.toFixed(4)),
  min_ms: Number(samples[0].toFixed(4)),
  max_ms: Number(samples[samples.length - 1].toFixed(4)),
  checksum,
}, null, 2));
