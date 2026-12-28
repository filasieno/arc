import { spawn } from 'node:child_process';
import { readdir, readFile } from 'node:fs/promises';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = dirname(fileURLToPath(import.meta.url));
const textdoc = join(root, '..', '..', 'textdoc');
const FUZZ_QUERIES = 100;
const ORACLE_SKIP = new Set(['willSave', 'willSaveWaitUntil', 'commit', 'invariants']);
const PIECE_ONLY = new Set(['invariants']);
const MUTATING = new Set(['create', 'didOpen', 'update', 'didChange']);

function frame(obj) {
  const body = Buffer.from(JSON.stringify(obj), 'utf8');
  const header = Buffer.alloc(4);
  header.writeUInt32LE(body.length, 0);
  return Buffer.concat([header, body]);
}

class Session {
  constructor(child, label) {
    this.child = child;
    this.label = label;
    this.buf = Buffer.alloc(0);
    this.waiters = [];
    this.closed = false;
    child.stdout.on('data', (chunk) => {
      this.buf = Buffer.concat([this.buf, chunk]);
      this.pump();
    });
    child.stderr.on('data', (chunk) => process.stderr.write(chunk));
    child.on('exit', (code, signal) => {
      this.closed = true;
      const err = new Error(label + ' exited code=' + code + ' signal=' + signal);
      while (this.waiters.length > 0) this.waiters.shift().reject(err);
    });
  }
  pump() {
    while (this.waiters.length > 0 && this.buf.length >= 4) {
      const len = this.buf.readUInt32LE(0);
      if (this.buf.length < 4 + len) return;
      const body = this.buf.subarray(4, 4 + len);
      this.buf = this.buf.subarray(4 + len);
      const waiter = this.waiters.shift();
      try {
        waiter.resolve(JSON.parse(body.toString('utf8')));
      } catch (err) {
        waiter.reject(err);
      }
    }
  }
  request(obj) {
    return new Promise((resolve, reject) => {
      if (this.closed) {
        reject(new Error(this.label + ' already exited'));
        return;
      }
      const timer = setTimeout(() => reject(new Error(this.label + ' timeout ' + JSON.stringify(obj))), 10000);
      this.waiters.push({
        resolve: (value) => {
          clearTimeout(timer);
          resolve(value);
        },
        reject: (err) => {
          clearTimeout(timer);
          reject(err);
        },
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
    try {
      this.child.stdin.end();
    } catch {
      /* already closed */
    }
  }
}

function launch(kind) {
  if (kind === 'oracle') {
    return spawn(process.execPath, [join(textdoc, 'oracle', 'server.mjs')], { stdio: ['pipe', 'pipe', 'pipe'] });
  }
  return spawn(join(root, '..', 'build', 'piecetable3-server-harness'), [], { stdio: ['pipe', 'pipe', 'pipe'] });
}

function hashSeed(name) {
  let h = 2166136261;
  const s = String(name ?? '');
  for (let i = 0; i < s.length; i++) {
    h ^= s.charCodeAt(i);
    h = Math.imul(h, 16777619);
  }
  return h >>> 0;
}

function mulberry32(a) {
  return function rand() {
    a |= 0;
    a = (a + 0x6d2b79f5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

function randInt(rand, n) {
  return n <= 0 ? 0 : Math.floor(rand() * n);
}

function canonicalize(value) {
  if (Array.isArray(value)) return value.map(canonicalize);
  if (value && typeof value === 'object') {
    const out = {};
    for (const key of Object.keys(value).sort()) out[key] = canonicalize(value[key]);
    return out;
  }
  return value;
}

function sameJson(a, b) {
  return JSON.stringify(canonicalize(a)) === JSON.stringify(canonicalize(b));
}

function mismatchError(caseName, stepIndex, req, oracle, ours) {
  return new Error(
    'mismatch case=' +
      caseName +
      ' step=' +
      stepIndex +
      '\nrequest: ' +
      JSON.stringify(req) +
      '\noracle: ' +
      JSON.stringify(oracle) +
      '\npiecetable3: ' +
      JSON.stringify(ours),
  );
}

function lineStarts(text) {
  const starts = [0];
  for (let i = 0; i < text.length; i++) {
    const c = text.charCodeAt(i);
    if (c === 13) {
      if (text.charCodeAt(i + 1) === 10) i += 1;
      starts.push(i + 1);
    } else if (c === 10) {
      starts.push(i + 1);
    }
  }
  return starts;
}

function lineEndOffset(text, starts, line) {
  const start = starts[line];
  const next = line + 1 < starts.length ? starts[line + 1] : text.length;
  let end = next;
  while (end > start) {
    const c = text.charCodeAt(end - 1);
    if (c === 10 || c === 13) end -= 1;
    else break;
  }
  return end;
}

function positionFromOffset(text, starts, offset) {
  const units = text.length;
  let off = offset;
  if (off < 0) off = 0;
  if (off > units) off = units;
  let low = 0;
  let high = starts.length;
  while (low < high) {
    const mid = Math.floor((low + high) / 2);
    if (starts[mid] > off) high = mid;
    else low = mid + 1;
  }
  const line = Math.max(0, low - 1);
  const start = starts[line] ?? 0;
  let end = off;
  const lineStart = start;
  while (end > lineStart) {
    const c = text.charCodeAt(end - 1);
    if (c === 10 || c === 13) end -= 1;
    else break;
  }
  return { line, character: end - start };
}

function surrogateMids(text) {
  const mids = [];
  for (let i = 0; i < text.length - 1; i++) {
    const hi = text.charCodeAt(i);
    const lo = text.charCodeAt(i + 1);
    if (hi >= 0xd800 && hi <= 0xdbff && lo >= 0xdc00 && lo <= 0xdfff) mids.push(i + 1);
  }
  return mids;
}

function requestOf(step) {
  const req = { ...step };
  delete req.expect;
  delete req.expectOk;
  return req;
}

function oracleSkipResponse(op) {
  return op === 'willSaveWaitUntil' ? { ok: true, edits: [] } : { ok: true };
}

async function both(oracle, ours, req, caseName, stepIndex) {
  const a = await oracle.request(req);
  const b = await ours.request(req);
  if (!sameJson(a, b)) throw mismatchError(caseName, stepIndex, req, a, b);
  return a;
}

function pickRange(rand, text, starts) {
  const units = text.length;
  const lines = starts.length;
  const kind = randInt(rand, 6);
  if (kind === 0 || units === 0) {
    const pos = positionFromOffset(text, starts, randInt(rand, units + 1));
    return { start: pos, end: { ...pos } };
  }
  if (kind === 1) {
    return {
      start: { line: 0, character: 0 },
      end: positionFromOffset(text, starts, units),
    };
  }
  if (kind === 2) {
    const line = randInt(rand, lines);
    const endOff = lineEndOffset(text, starts, line);
    return {
      start: { line, character: 0 },
      end: { line, character: endOff - starts[line] },
    };
  }
  if (kind === 3 && lines > 1) {
    const line = randInt(rand, lines - 1);
    const endOff = lineEndOffset(text, starts, line);
    return {
      start: { line, character: Math.max(0, endOff - starts[line]) },
      end: { line: line + 1, character: 0 },
    };
  }
  if (kind === 4 && lines > 1) {
    const a = randInt(rand, lines);
    const b = randInt(rand, lines);
    const startLine = Math.min(a, b);
    const endLine = Math.max(a, b);
    const startLen = lineEndOffset(text, starts, startLine) - starts[startLine];
    const endLen = lineEndOffset(text, starts, endLine) - starts[endLine];
    return {
      start: { line: startLine, character: randInt(rand, startLen + 1) },
      end: { line: endLine, character: randInt(rand, endLen + 1) },
    };
  }
  let startOff = randInt(rand, units + 1);
  let endOff = randInt(rand, units + 1);
  if (startOff > endOff) {
    const tmp = startOff;
    startOff = endOff;
    endOff = tmp;
  }
  return {
    start: positionFromOffset(text, starts, startOff),
    end: positionFromOffset(text, starts, endOff),
  };
}

function fuzzQueries(rand, id, text) {
  const units = text.length;
  const starts = lineStarts(text);
  const lines = starts.length;
  const mids = surrogateMids(text);
  const queries = [];

  queries.push({ op: 'getText', id });
  queries.push({
    op: 'getText',
    id,
    range: { start: { line: 0, character: 0 }, end: { line: 0, character: 0 } },
  });
  queries.push({
    op: 'getText',
    id,
    range: {
      start: { line: 0, character: 0 },
      end: positionFromOffset(text, starts, units),
    },
  });

  const edgeOffsets = [-1, 0, 1, units - 1, units, units + 1, units + 2];
  for (const offset of edgeOffsets) queries.push({ op: 'positionAt', id, offset });
  if (units + 4 <= 40) {
    for (let offset = -1; offset <= units + 2; offset++) queries.push({ op: 'positionAt', id, offset });
  }

  queries.push({ op: 'offsetAt', id, line: -1, character: 0 });
  queries.push({ op: 'offsetAt', id, line: 0, character: -1 });
  queries.push({ op: 'offsetAt', id, line: lines, character: 0 });
  queries.push({ op: 'offsetAt', id, line: lines + 2, character: 3 });
  queries.push({ op: 'offsetAt', id, line: 0, character: 100000 });
  if (mids.length > 0) {
    const mid = mids[randInt(rand, mids.length)];
    const pos = positionFromOffset(text, starts, mid);
    queries.push({ op: 'offsetAt', id, line: pos.line, character: pos.character });
    queries.push({ op: 'positionAt', id, offset: mid });
  }

  while (queries.length < FUZZ_QUERIES) {
    const kind = randInt(rand, 3);
    if (kind === 0) {
      queries.push({ op: 'getText', id, range: pickRange(rand, text, starts) });
    } else if (kind === 1) {
      const span = units + 4;
      const offset = randInt(rand, span) - 1;
      queries.push({ op: 'positionAt', id, offset });
    } else {
      const edge = randInt(rand, 5);
      if (edge === 0) {
        queries.push({ op: 'offsetAt', id, line: -1 - randInt(rand, 3), character: randInt(rand, 4) - 2 });
      } else if (edge === 1) {
        const line = randInt(rand, Math.max(lines, 1));
        const lineLen = line < lines ? lineEndOffset(text, starts, line) - starts[line] : 0;
        queries.push({ op: 'offsetAt', id, line, character: lineLen + 1 + randInt(rand, 8) });
      } else if (edge === 2) {
        queries.push({ op: 'offsetAt', id, line: lines + randInt(rand, 4), character: randInt(rand, 6) });
      } else if (edge === 3 && mids.length > 0) {
        const mid = mids[randInt(rand, mids.length)];
        const pos = positionFromOffset(text, starts, mid);
        queries.push({ op: 'offsetAt', id, line: pos.line, character: pos.character });
      } else {
        const line = randInt(rand, Math.max(lines, 1));
        const lineLen = line < lines ? lineEndOffset(text, starts, line) - starts[line] : 0;
        queries.push({
          op: 'offsetAt',
          id,
          line,
          character: randInt(rand, lineLen + 3) - 1,
        });
      }
    }
  }
  return queries;
}

async function runFuzz(oracle, ours, rand, docs, caseName, stepIndex) {
  for (const [id, doc] of docs) {
    const queries = fuzzQueries(rand, id, doc.text);
    for (let i = 0; i < queries.length; i++) {
      await both(oracle, ours, queries[i], caseName, stepIndex + '/fuzz/' + i);
    }
    const inv = { op: 'invariants', id };
    const invRes = await ours.request(inv);
    if (!invRes || invRes.ok !== true) {
      throw mismatchError(caseName, stepIndex + '/invariants', inv, { ok: true }, invRes);
    }
  }
}

function rememberDoc(docs, req, oracleRes) {
  const id = req.id ?? 1;
  if (req.op === 'didClose') {
    docs.delete(id);
    return;
  }
  if (!oracleRes || oracleRes.ok === false) return;
  if (req.op === 'create' || req.op === 'didOpen') {
    docs.set(id, { text: typeof req.text === 'string' ? req.text : '' });
    return;
  }
  if (req.op === 'update' || req.op === 'didChange') {
    if (typeof oracleRes.text === 'string') docs.set(id, { text: oracleRes.text });
  }
}

async function runCase(spec, fileName) {
  const caseName = spec.name || fileName;
  const rand = mulberry32(hashSeed(caseName));
  const oracleChild = launch('oracle');
  const ourChild = launch('piecetable3');
  const oracle = new Session(oracleChild, 'oracle');
  const ours = new Session(ourChild, 'piecetable3');
  const docs = new Map();
  try {
    const steps = Array.isArray(spec.steps) ? spec.steps : [];
    for (let i = 0; i < steps.length; i++) {
      const req = requestOf(steps[i]);
      let oracleRes;
      let oursRes;
      if (PIECE_ONLY.has(req.op)) {
        oursRes = await ours.request(req);
        if (!oursRes || oursRes.ok !== true) {
          throw mismatchError(caseName, i, req, { ok: true }, oursRes);
        }
        continue;
      }
      if (ORACLE_SKIP.has(req.op)) {
        oracleRes = oracleSkipResponse(req.op);
        oursRes = await ours.request(req);
      } else {
        oracleRes = await oracle.request(req);
        oursRes = await ours.request(req);
      }
      if (!sameJson(oracleRes, oursRes)) throw mismatchError(caseName, i, req, oracleRes, oursRes);
      rememberDoc(docs, req, oracleRes);
      if (MUTATING.has(req.op) && oracleRes && oracleRes.ok !== false) {
        await runFuzz(oracle, ours, rand, docs, caseName, i);
      }
    }
  } finally {
    oracle.close();
    ours.close();
    oracleChild.kill();
    ourChild.kill();
  }
}

async function readCaseFile(dir, file) {
  const path = join(dir, file);
  let lastErr;
  for (let attempt = 0; attempt < 5; attempt++) {
    try {
      const spec = JSON.parse(await readFile(path, 'utf8'));
      if (spec && Array.isArray(spec.steps)) return spec;
      lastErr = new Error('missing steps');
    } catch (err) {
      lastErr = err;
    }
    await new Promise((resolve) => setTimeout(resolve, 50 * (attempt + 1)));
  }
  throw new Error('unreadable case ' + file + ': ' + lastErr.message);
}

async function loadCases(dir) {
  let files = [];
  try {
    files = (await readdir(dir)).filter((f) => f.endsWith('.json')).sort();
  } catch {
    return [];
  }
  const specs = [];
  for (const file of files) {
    const spec = await readCaseFile(dir, file);
    specs.push({ spec, file });
  }
  return specs;
}

async function main() {
  const oracleDir = join(root, 'oracle-cases');
  let loaded = await loadCases(oracleDir);
  let source = 'oracle-cases';
  if (loaded.length === 0) {
    console.log('oracle-cases empty or missing; falling back to harness/cases');
    loaded = await loadCases(join(root, 'cases'));
    source = 'cases';
  }
  if (loaded.length === 0) {
    console.log('no JSON cases to compare; live-compare idle');
    return;
  }
  console.log('live-compare ' + loaded.length + ' case(s) from ' + source);
  let failed = 0;
  for (const { spec, file } of loaded) {
    try {
      await runCase(spec, file);
      console.log('ok ' + (spec.name || file));
    } catch (err) {
      failed += 1;
      console.error('fail ' + (spec.name || file) + ': ' + (err && err.message ? err.message : err));
    }
  }
  if (failed) {
    console.error('live-compare failed ' + failed + ' of ' + loaded.length);
    process.exit(1);
  }
}

main().catch((err) => {
  console.error(err && err.message ? err.message : err);
  process.exit(1);
});
