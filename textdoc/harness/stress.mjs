import { spawn } from 'node:child_process';
import { mkdir, readFile, writeFile } from 'node:fs/promises';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { performance } from 'node:perf_hooks';
import { TextDocument } from '../oracle/node_modules/vscode-languageserver-textdocument/lib/esm/main.js';

const root = dirname(fileURLToPath(import.meta.url));
const outDir = join(root, '..', 'build', 'stress');
const helper = join(root, '..', 'build', 'bench_stress');
const reps = Number(process.argv[2] ?? 7);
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

function linesOf(count, cols) {
  return Array.from({ length: count }, () => 'a'.repeat(cols)).join('\n');
}

function insertText(size) {
  return 'x'.repeat(size);
}

function middleInserts(text, count, size, seed) {
  const rand = mulberry32(seed);
  const lengths = text.split('\n').map((line) => line.length);
  const edits = [];
  const payload = insertText(size);
  for (let i = 0; i < count; i++) {
    const line = Math.floor(rand() * lengths.length);
    const character = Math.floor(lengths[line] / 2);
    edits.push({ range: { start: { line, character }, end: { line, character } }, text: payload });
    lengths[line] += size;
  }
  return edits;
}

function blockInserts(text, count, size, seed) {
  const rand = mulberry32(seed);
  const lines = text.split('\n');
  const edits = [];
  const payload = insertText(size);
  for (let i = 0; i < count; i++) {
    const line = Math.floor(rand() * lines.length);
    const character = Math.floor(lines[line].length / 2);
    edits.push({ range: { start: { line, character }, end: { line, character } }, text: payload });
    lines[line] = lines[line].slice(0, character) + payload + lines[line].slice(character);
  }
  return edits;
}

const scenarios = [
  { name: 'inline-1', initial: linesOf(200, 80), edits: (text) => middleInserts(text, 200, 1, 11) },
  { name: 'inline-5', initial: linesOf(200, 80), edits: (text) => middleInserts(text, 200, 5, 12) },
  { name: 'inline-9', initial: linesOf(200, 80), edits: (text) => middleInserts(text, 200, 9, 13) },
  { name: 'record-10', initial: linesOf(200, 80), edits: (text) => middleInserts(text, 200, 10, 14) },
  { name: 'record-64', initial: linesOf(200, 80), edits: (text) => middleInserts(text, 200, 64, 15) },
  { name: 'record-1024', initial: linesOf(200, 80), edits: (text) => middleInserts(text, 100, 1024, 16) },
  { name: 'lines-1', initial: 'a'.repeat(1000), edits: (text) => middleInserts(text, 200, 1, 21) },
  { name: 'lines-100', initial: linesOf(100, 80), edits: (text) => middleInserts(text, 200, 1, 22) },
  { name: 'lines-1000', initial: linesOf(1000, 80), edits: (text) => middleInserts(text, 200, 1, 23) },
  { name: 'lines-10000', initial: linesOf(10000, 40), edits: (text) => middleInserts(text, 200, 1, 24) },
  { name: 'block-100', initial: linesOf(1000, 80), edits: (text) => blockInserts(text, 100, 100, 31) },
  { name: 'block-1000', initial: linesOf(1000, 80), edits: (text) => blockInserts(text, 80, 1000, 32) },
  { name: 'block-10000', initial: linesOf(1000, 80), edits: (text) => blockInserts(text, 40, 10000, 33) },
  { name: 'block-100000', initial: linesOf(1000, 80), edits: (text) => blockInserts(text, 10, 100000, 34) },
  { name: 'stress-1000x1000', initial: linesOf(1000, 1000), edits: (text) => middleInserts(text, 200, 1, 41) },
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
  let doc = TextDocument.create('file://stress', 'text', 0, initial);
  for (let i = 0; i < edits.length; i++) doc = TextDocument.update(doc, [edits[i]], i + 1);
  return doc.getText();
}

function measureOracle(initial, edits) {
  applyOracle(initial, edits);
  if (global.gc) global.gc();
  const samples = [];
  for (let r = 0; r < reps; r++) {
    let doc = TextDocument.create('file://stress', 'text', 0, initial);
    for (let i = 0; i < edits.length; i++) {
      const t0 = performance.now();
      doc = TextDocument.update(doc, [edits[i]], i + 1);
      const t1 = performance.now();
      samples.push((t1 - t0) * 1e6);
    }
  }
  samples.sort((a, b) => a - b);
  const avg = samples.reduce((a, b) => a + b, 0) / samples.length;
  return { avg_ns: Math.round(avg), median_ns: Math.round(samples[Math.floor(samples.length / 2)]), text: applyOracle(initial, edits) };
}

function runHelper(fixture, mode, textPath) {
  return new Promise((resolve, reject) => {
    const child = spawn(helper, [fixture, mode, textPath], { stdio: ['ignore', 'pipe', 'pipe'] });
    let out = '';
    let err = '';
    child.stdout.on('data', (chunk) => { out += chunk; });
    child.stderr.on('data', (chunk) => { err += chunk; });
    child.on('close', (code) => {
      if (code !== 0) reject(new Error(err || ('bench_stress exited ' + code)));
      else resolve(JSON.parse(out));
    });
  });
}

function us(ns) {
  return Number((ns / 1000).toFixed(2));
}

await mkdir(outDir, { recursive: true });
const rows = [];
for (const scenario of scenarios) {
  const edits = scenario.edits(scenario.initial);
  const fixture = join(outDir, scenario.name + '.json');
  await writeFile(fixture, JSON.stringify({ initial: scenario.initial, edits, reps }));
  const oracle = measureOracle(scenario.initial, edits);
  const nocommitPath = join(outDir, scenario.name + '-nocommit.txt');
  const commitPath = join(outDir, scenario.name + '-commit.txt');
  const nocommit = await runHelper(fixture, 'nocommit', nocommitPath);
  const commit = await runHelper(fixture, 'commit', commitPath);
  const expect = wtf8(oracle.text);
  const nocommitText = await readFile(nocommitPath);
  const commitText = await readFile(commitPath);
  if (!nocommitText.equals(expect) || !commitText.equals(expect)) {
    throw new Error(scenario.name + ' text mismatch');
  }
  const row = {
    name: scenario.name,
    edits: edits.length,
    vscode_avg_us: us(oracle.avg_ns),
    vscode_median_us: us(oracle.median_ns),
    nocommit_avg_us: us(nocommit.avg_ns),
    nocommit_median_us: us(nocommit.median_ns),
    commit_avg_us: us(commit.avg_ns),
    commit_median_us: us(commit.median_ns),
  };
  rows.push(row);
  console.log('ok ' + scenario.name
    + ' vscode=' + row.vscode_avg_us + '/' + row.vscode_median_us
    + ' nocommit=' + row.nocommit_avg_us + '/' + row.nocommit_median_us
    + ' commit=' + row.commit_avg_us + '/' + row.commit_median_us);
}

const report = {
  reps,
  prealloc_bytes: prealloc.length,
  commit_means: 'store_collect_all after each edit; store_commit only records the version and does not drop prior versions',
  scenarios: rows,
};
await writeFile(join(outDir, 'report.json'), JSON.stringify(report, null, 2) + '\n');
console.log(JSON.stringify(report, null, 2));
