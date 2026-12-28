import { spawn } from 'node:child_process';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = dirname(fileURLToPath(import.meta.url));
const textdoc = join(root, '..', '..', 'textdoc');

function mulberry32(a) {
  return function rand() {
    a |= 0;
    a = (a + 0x6d2b79f5) | 0;
    let t = Math.imul(a ^ (a >>> 15), 1 | a);
    t = (t + Math.imul(t ^ (t >>> 7), 61 | t)) ^ t;
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

const rand = mulberry32(20261227);
const randInt = (n) => (n <= 0 ? 0 : Math.floor(rand() * n));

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
      const timer = setTimeout(() => reject(new Error('timeout')), 10000);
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

function lineCount(text) {
  let n = 1;
  for (let i = 0; i < text.length; i++) {
    if (text[i] === '\n') n += 1;
    else if (text[i] === '\r') {
      n += 1;
      if (text[i + 1] === '\n') i += 1;
    }
  }
  return n;
}

function colsOk(text) {
  let col = 0;
  for (let i = 0; i < text.length; i++) {
    const c = text[i];
    if (c === '\n' || c === '\r') {
      if (col > 1000) return false;
      col = 0;
      if (c === '\r' && text[i + 1] === '\n') i += 1;
    } else col += 1;
  }
  return col <= 1000;
}

async function both(oracle, ours, req) {
  const a = await oracle.request(req);
  const b = await ours.request(req);
  if (JSON.stringify(a) !== JSON.stringify(b)) {
    throw new Error(JSON.stringify({ req, oracle: a, ours: b }));
  }
  return a;
}

async function main() {
  const oracleChild = launch('oracle');
  const ourChild = launch('piecetable3');
  const oracle = new Session(oracleChild);
  const ours = new Session(ourChild);
  try {
    const rope = 'x'.repeat(1000);
    const initial = 'ab\n\n' + rope + '\nz';
    await both(oracle, ours, { op: 'create', id: 1, version: 0, text: initial });
    await both(oracle, ours, { op: 'invariants', id: 1 });
    let version = 1;
    let text = initial;
    for (let step = 0; step < 600; step++) {
      const lines = lineCount(text);
      const insert = rand() < 0.5 || text.length === 0;
      let change;
      if (insert) {
        const line = randInt(lines);
        const character = randInt(1001);
        const addNl = lines < 64 && rand() < 0.2;
        const width = randInt(8);
        let ins = 'a'.repeat(width);
        if (addNl) ins += '\n';
        change = { range: { start: { line, character }, end: { line, character } }, text: ins };
      } else {
        const line = randInt(lines);
        const character = randInt(1001);
        change = { range: { start: { line, character }, end: { line, character: character + 1 + randInt(4) } }, text: '' };
      }
      const next = await oracle.request({ op: 'getText', id: 1 });
      const preview = await oracle.request({
        op: 'update',
        id: 1,
        version,
        changes: [change],
      });
      if (preview.lineCount > 64 || (preview.text && (!colsOk(preview.text) || lineCount(preview.text) > 64))) {
        const oursPreview = await ours.request({ op: 'update', id: 1, version, changes: [change] });
        if (JSON.stringify(preview) !== JSON.stringify(oursPreview)) {
          throw new Error('edit mismatch ' + JSON.stringify({ step, change, preview, oursRes: oursPreview, before: next }));
        }
        await both(oracle, ours, { op: 'update', id: 1, version: version + 1, changes: [{ text }] });
        version += 2;
        continue;
      }
      const oursRes = await ours.request({ op: 'update', id: 1, version, changes: [change] });
      if (JSON.stringify(preview) !== JSON.stringify(oursRes)) {
        throw new Error('edit mismatch ' + JSON.stringify({ step, change, preview, oursRes, before: next }));
      }
      text = preview.text;
      version += 1;
      if (step % 50 === 0) {
        await both(oracle, ours, { op: 'getText', id: 1 });
        await both(oracle, ours, { op: 'lineCount', id: 1 });
        await ours.request({ op: 'invariants', id: 1 });
      }
    }
    await ours.request({ op: 'willSave', id: 1 });
    await ours.request({ op: 'willSaveWaitUntil', id: 1 });
    await both(oracle, ours, { op: 'didSave', id: 1 });
    await both(oracle, ours, { op: 'didClose', id: 1 });
    console.log('ok fuzz-600');
  } finally {
    oracle.close();
    ours.close();
    oracleChild.kill();
    ourChild.kill();
  }
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
