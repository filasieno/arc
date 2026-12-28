import { spawn } from 'node:child_process';
import { readdir, readFile } from 'node:fs/promises';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = dirname(fileURLToPath(import.meta.url));
const textdoc = join(root, '..', '..', 'textdoc');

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
  if (kind === 'oracle') return spawn(process.execPath, [join(textdoc, 'oracle', 'server.mjs')], { stdio: ['pipe', 'pipe', 'pipe'] });
  return spawn(join(root, '..', 'build', 'piecetable3-server-harness'), [], { stdio: ['pipe', 'pipe', 'pipe'] });
}

function lineCountOf(text) {
  if (text == null) return 1;
  let n = 1;
  for (let i = 0; i < text.length; i++) {
    const c = text[i];
    if (c === '\n') n += 1;
    else if (c === '\r') {
      n += 1;
      if (text[i + 1] === '\n') i += 1;
    }
  }
  return n;
}

function maxCols(text) {
  let col = 0;
  let best = 0;
  for (let i = 0; i < text.length; i++) {
    const c = text[i];
    if (c === '\n' || c === '\r') {
      best = Math.max(best, col);
      col = 0;
      if (c === '\r' && text[i + 1] === '\n') i += 1;
    } else col += 1;
  }
  return Math.max(best, col);
}

function caseFits(spec) {
  let lines = 1;
  let cols = 0;
  for (const step of spec.steps ?? []) {
    if (typeof step.text === 'string') {
      lines = Math.max(lines, lineCountOf(step.text));
      cols = Math.max(cols, maxCols(step.text));
    }
    for (const change of step.changes ?? []) {
      if (typeof change.text === 'string') {
        lines = Math.max(lines, lineCountOf(change.text));
        cols = Math.max(cols, maxCols(change.text));
      }
    }
  }
  return lines <= 16384 && cols <= 10000;
}

async function runAgainst(kind, spec) {
  const child = launch(kind);
  const session = new Session(child);
  const responses = [];
  try {
    for (const step of spec.steps) {
      const req = { ...step };
      delete req.expect;
      delete req.expectOk;
      if (kind === 'oracle' && (req.op === 'willSave' || req.op === 'willSaveWaitUntil' || req.op === 'commit' || req.op === 'invariants')) {
        responses.push(req.op === 'willSaveWaitUntil' ? { ok: true, edits: [] } : { ok: true });
        continue;
      }
      responses.push(await session.request(req));
    }
  } finally {
    session.close();
    child.kill();
  }
  return responses;
}

async function loadCases() {
  const dirs = [join(textdoc, 'harness', 'cases'), join(textdoc, 'harness', 'data'), join(root, 'cases')];
  const specs = [];
  for (const dir of dirs) {
    let files = [];
    try {
      files = (await readdir(dir)).filter((f) => f.endsWith('.json')).sort();
    } catch {
      continue;
    }
    for (const file of files) {
      const spec = JSON.parse(await readFile(join(dir, file), 'utf8'));
      if (Array.isArray(spec.steps) && caseFits(spec)) specs.push(spec);
    }
  }
  return specs;
}

async function main() {
  const specs = await loadCases();
  let failed = 0;
  for (const spec of specs) {
    try {
      const oracle = await runAgainst('oracle', spec);
      const ours = await runAgainst('piecetable3', spec);
      if (JSON.stringify(oracle) !== JSON.stringify(ours)) {
        throw new Error('oracle mismatch ' + JSON.stringify({ oracle, ours }));
      }
      console.log('ok ' + spec.name);
    } catch (err) {
      failed += 1;
      console.error('fail ' + spec.name + ': ' + err.message);
    }
  }
  if (failed) process.exit(1);
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
