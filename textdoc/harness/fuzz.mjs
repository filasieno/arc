import { spawn } from 'node:child_process';
import { mkdir, writeFile } from 'node:fs/promises';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = dirname(fileURLToPath(import.meta.url));
function argValue(name, fallback) {
  const idx = process.argv.indexOf(name);
  if (idx >= 0 && idx + 1 < process.argv.length) return process.argv[idx + 1];
  return fallback;
}

const steps = Number(argValue('--steps', process.env.FUZZ_STEPS ?? 10000));
const seed = Number(argValue('--seed', process.env.FUZZ_SEED ?? 20261226));
const gcEnabled = process.argv.includes('--gc') || process.env.FUZZ_GC === '1';
const gcKeep = Number(argValue('--keep', process.env.FUZZ_GC_KEEP ?? 1));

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

function frame(obj) {
  const body = Buffer.from(JSON.stringify(obj), 'utf8');
  const header = Buffer.alloc(4);
  header.writeUInt32LE(body.length, 0);
  return Buffer.concat([header, body]);
}

class Session {
  constructor(child) {
    this.child = child;
    this.buf = Buffer.alloc(0);
    this.waiters = [];
    child.stdout.on('data', (chunk) => {
      this.buf = Buffer.concat([this.buf, chunk]);
      this.pump();
    });
    child.stderr.on('data', (chunk) => process.stderr.write(chunk));
  }
  pump() {
    while (this.waiters.length > 0 && this.buf.length >= 4) {
      const len = this.buf.readUInt32LE(0);
      if (this.buf.length < 4 + len) return;
      const body = this.buf.subarray(4, 4 + len);
      this.buf = this.buf.subarray(4 + len);
      this.waiters.shift()(JSON.parse(body.toString('utf8')));
    }
  }
  request(obj) {
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => reject(new Error('timeout ' + JSON.stringify(obj))), 10000);
      this.waiters.push((value) => {
        clearTimeout(timer);
        resolve(value);
      });
      this.child.stdin.write(frame(obj), (err) => {
        if (err) {
          clearTimeout(timer);
          reject(err);
        }
      });
      this.pump();
    });
  }
  close() {
    this.child.stdin.end();
  }
}

function launch(kind) {
  if (kind === 'oracle') {
    return spawn(process.execPath, [join(root, '..', 'oracle', 'server.mjs')], { stdio: ['pipe', 'pipe', 'pipe'] });
  }
  return spawn(join(root, '..', 'build', 'textdoc-server'), [], { stdio: ['pipe', 'pipe', 'pipe'] });
}

const alphabet = ['a', 'b', 'Z', ' ', '\n', '\r', '\r\n', '𐐀', 'é'];

function randomText() {
  const n = randInt(8);
  let out = '';
  for (let i = 0; i < n; i++) out += alphabet[randInt(alphabet.length)];
  return out;
}

async function pickPoint(oracle, lineCount) {
  const line = randInt(lineCount);
  const range = await oracle.request({ op: 'getLineRange', id: 1, line });
  return { line, character: randInt((range.end?.character ?? 0) + 1) };
}

async function pickRange(oracle, lineCount) {
  const a = await pickPoint(oracle, lineCount);
  const b = await pickPoint(oracle, lineCount);
  if (a.line < b.line || (a.line === b.line && a.character <= b.character)) {
    return { start: a, end: b };
  }
  return { start: b, end: a };
}

async function validEdit(oracle, version) {
  const lineCount = (await oracle.request({ op: 'lineCount', id: 1 })).lineCount;
  const text = (await oracle.request({ op: 'getText', id: 1 })).text ?? '';
  const kind = randInt(3);
  if (kind === 0) {
    const point = await pickPoint(oracle, lineCount);
    let inserted = randomText();
    if (inserted.length === 0) inserted = 'a';
    if (text.length > 8000) inserted = inserted.slice(0, 2);
    return {
      op: 'update',
      id: 1,
      version,
      kind: 'insert',
      changes: [{ text: inserted, range: { start: point, end: point } }],
    };
  }
  if (kind === 1) {
    const range = await pickRange(oracle, lineCount);
    return {
      op: 'update',
      id: 1,
      version,
      kind: 'delete',
      changes: [{ text: '', range }],
    };
  }
  if (rand() < 0.2) {
    return { op: 'update', id: 1, version, kind: 'update', changes: [{ text: randomText() + randomText() }] };
  }
  const range = await pickRange(oracle, lineCount);
  let replacement = randomText();
  if (replacement.length === 0) replacement = 'Z';
  if (text.length > 8000) replacement = replacement.slice(0, 2);
  return {
    op: 'update',
    id: 1,
    version,
    kind: 'update',
    changes: [{ text: replacement, range }],
  };
}

async function queryBoth(oracle, ours, trace, step) {
  const text = await oracle.request({ op: 'getText', id: 1 });
  const lines = await oracle.request({ op: 'lineCount', id: 1 });
  const queries = [
    { op: 'getText', id: 1 },
    { op: 'lineCount', id: 1 },
    { op: 'invariants', id: 1 },
  ];
  const units = (text.text ?? '').length;
  const lineCount = lines.lineCount ?? 1;
  for (let i = 0; i < 6; i++) {
    queries.push({ op: 'positionAt', id: 1, offset: randInt(units + 2) - 1 });
  }
  for (let i = 0; i < 4; i++) {
    const line = randInt(lineCount + 2) - 1;
    queries.push({ op: 'getLineRange', id: 1, line });
    queries.push({ op: 'getEOLCharacters', id: 1, line });
    queries.push({ op: 'offsetAt', id: 1, line, character: randInt(12) - 1 });
  }
  if (lineCount > 0) {
    queries.push({
      op: 'getText',
      id: 1,
      range: {
        start: { line: randInt(lineCount), character: randInt(6) },
        end: { line: randInt(lineCount), character: randInt(6) },
      },
    });
  }
  for (const query of queries) {
    const oracleRes = await oracle.request(query);
    const ourRes = await ours.request(query);
    trace.push({ step, query, oracle: oracleRes, ours: ourRes });
    if (query.op === 'invariants') {
      if (ourRes.ok !== true) {
        return { ok: false, query, oracleRes, ourRes };
      }
      continue;
    }
    if (JSON.stringify(oracleRes) !== JSON.stringify(ourRes)) {
      return { ok: false, query, oracleRes, ourRes };
    }
  }
  return { ok: true };
}

async function main() {
  const oracleChild = launch('oracle');
  const ourChild = launch('textdoc');
  const oracle = new Session(oracleChild);
  const ours = new Session(ourChild);
  const trace = [];
  const initial = ['', 'a\rb', 'ABCDE\r\nFGHIJ\n', 'x'.repeat(200), '\n'.repeat(40)][randInt(5)];
  const create = { op: 'create', id: 1, uri: 'file://fuzz', languageId: 'text', version: 0, text: initial };
  const oracleCreate = await oracle.request(create);
  const ourCreate = await ours.request(create);
  trace.push({ step: -1, query: create, oracle: oracleCreate, ours: ourCreate });
  let failed = null;
  if (JSON.stringify(oracleCreate) !== JSON.stringify(ourCreate)) {
    failed = { step: -1, query: create, oracleRes: oracleCreate, ourRes: ourCreate };
  }
  for (let step = 0; !failed && step < steps; step++) {
    const edit = await validEdit(oracle, step + 1);
    const sent = { op: edit.op, id: edit.id, version: edit.version, changes: edit.changes };
    const oracleEdit = await oracle.request(sent);
    const ourEdit = await ours.request(sent);
    trace.push({ step, query: edit, oracle: oracleEdit, ours: ourEdit });
    if (JSON.stringify(oracleEdit) !== JSON.stringify(ourEdit)) {
      failed = { step, query: edit, oracleRes: oracleEdit, ourRes: ourEdit };
      break;
    }
    const checked = await queryBoth(oracle, ours, trace, step);
    if (!checked.ok) failed = checked;
    if (!failed && gcEnabled && rand() < 0.2) {
      const current = step + 1;
      const keepFrom = Math.max(0, current - gcKeep);
      const collect = { op: 'collect', id: 1, version: keepFrom, keep: gcKeep };
      const sentCollect = { op: 'collect', id: 1, version: keepFrom };
      const oracleCollect = await oracle.request(sentCollect);
      const ourCollect = await ours.request(sentCollect);
      trace.push({ step, query: collect, oracle: oracleCollect, ours: ourCollect });
      if (JSON.stringify(oracleCollect) !== JSON.stringify(ourCollect)) {
        failed = { step, query: collect, oracleRes: oracleCollect, ourRes: ourCollect };
        break;
      }
      const afterGc = await queryBoth(oracle, ours, trace, step);
      if (!afterGc.ok) failed = afterGc;
    }
  }
  const outDir = join(root, '..', 'build');
  await mkdir(outDir, { recursive: true });
  const mode = gcEnabled ? 'gc-keep-' + gcKeep : 'no-gc';
  const tracePath = join(outDir, 'fuzz-trace-' + mode + '.json');
  await writeFile(tracePath, JSON.stringify({ seed, steps, gc: gcEnabled, keep: gcKeep, failed, trace }, null, 2) + '\n');
  oracle.close();
  ours.close();
  oracleChild.kill();
  ourChild.kill();
  if (failed) {
    console.error('fuzz mismatch at step ' + failed.step);
    console.error(JSON.stringify(failed, null, 2));
    console.error('trace ' + tracePath);
    process.exit(1);
  }
  console.log('ok fuzz ' + steps + ' steps seed ' + seed + ' ' + (gcEnabled ? 'gc keep ' + gcKeep : 'no gc'));
  console.log('trace ' + tracePath);
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
