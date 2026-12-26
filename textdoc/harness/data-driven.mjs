import { spawn } from 'node:child_process';
import { readdir, readFile } from 'node:fs/promises';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = dirname(fileURLToPath(import.meta.url));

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
      const timer = setTimeout(() => reject(new Error('timeout waiting for ' + JSON.stringify(obj))), 10000);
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

function denseQueries(text, lineCount) {
  const queries = [
    { op: 'getText', id: 1 },
    { op: 'lineCount', id: 1 },
    { op: 'invariants', id: 1 },
  ];
  const units = text.length;
  const offsets = new Set([-1, 0, units, units + 1, units + 3]);
  const step = units > 400 ? Math.max(1, Math.floor(units / 80)) : 1;
  for (let offset = 0; offset <= units; offset += step) offsets.add(offset);
  for (const offset of offsets) queries.push({ op: 'positionAt', id: 1, offset });
  const lines = new Set([-1, 0, lineCount - 1, lineCount, lineCount + 2]);
  const lineStep = lineCount > 400 ? Math.max(1, Math.floor(lineCount / 80)) : 1;
  for (let line = 0; line < lineCount; line += lineStep) lines.add(line);
  for (const line of lines) {
    queries.push({ op: 'getLineRange', id: 1, line });
    queries.push({ op: 'getEOLCharacters', id: 1, line });
    for (const character of [-1, 0, 1, 2, 5, 10, 10000]) {
      queries.push({ op: 'offsetAt', id: 1, line, character });
    }
  }
  if (lineCount > 0) {
    queries.push({
      op: 'getText',
      id: 1,
      range: { start: { line: 0, character: 0 }, end: { line: Math.max(0, lineCount - 1), character: 10000 } },
    });
    queries.push({
      op: 'getText',
      id: 1,
      range: { start: { line: 1, character: 1 }, end: { line: 0, character: 0 } },
    });
  }
  return queries;
}

async function runCase(oracle, ours, spec) {
  for (const step of spec.input) {
    const oracleRes = await oracle.request(step);
    const ourRes = await ours.request(step);
    if (JSON.stringify(oracleRes) !== JSON.stringify(ourRes) && !(step.expectFail && oracleRes.ok === false && ourRes.ok === false)) {
      throw new Error(spec.name + ' input mismatch ' + JSON.stringify({ step, oracleRes, ourRes }));
    }
  }
  const queries = [...(spec.queries ?? [])];
  if (spec.dense !== false) {
    const textRes = await oracle.request({ op: 'getText', id: 1 });
    const lineRes = await oracle.request({ op: 'lineCount', id: 1 });
    if (textRes.ok && lineRes.ok) queries.push(...denseQueries(textRes.text ?? '', lineRes.lineCount ?? 1));
  }
  for (const query of queries) {
    const oracleRes = await oracle.request(query);
    const ourRes = await ours.request(query);
    if (query.op === 'invariants') {
      if (ourRes.ok !== true) throw new Error(spec.name + ' invariant failed ' + JSON.stringify(ourRes));
      continue;
    }
    if (JSON.stringify(oracleRes) !== JSON.stringify(ourRes)) {
      throw new Error(spec.name + ' query mismatch ' + JSON.stringify({ query, oracleRes, ourRes }));
    }
  }
}

async function main() {
  const oracleChild = launch('oracle');
  const ourChild = launch('textdoc');
  const oracle = new Session(oracleChild);
  const ours = new Session(ourChild);
  const dir = join(root, 'data');
  const files = (await readdir(dir)).filter((f) => f.endsWith('.json')).sort();
  let failed = 0;
  for (const file of files) {
    const spec = JSON.parse(await readFile(join(dir, file), 'utf8'));
    try {
      await runCase(oracle, ours, spec);
      console.log('ok ' + spec.name);
    } catch (err) {
      failed++;
      console.error('fail ' + spec.name + ': ' + err.message);
    }
  }
  oracle.close();
  ours.close();
  oracleChild.kill();
  ourChild.kill();
  if (failed) process.exit(1);
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
