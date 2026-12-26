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
      const waiter = this.waiters.shift();
      waiter(JSON.parse(body.toString('utf8')));
    }
  }
  request(obj) {
    return new Promise((resolve, reject) => {
      this.waiters.push(resolve);
      this.child.stdin.write(frame(obj), (err) => {
        if (err) reject(err);
      });
      this.pump();
    });
  }
  close() {
    this.child.stdin.end();
  }
}

function serverCommand(kind) {
  if (kind === 'oracle') {
    return { cmd: process.execPath, args: [join(root, '..', 'oracle', 'server.mjs')] };
  }
  if (kind === 'textdoc') {
    return { cmd: join(root, '..', 'build', 'textdoc-server'), args: [] };
  }
  throw new Error('unknown server ' + kind);
}

function same(a, b) {
  return JSON.stringify(a) === JSON.stringify(b);
}

async function runCase(session, spec) {
  for (const step of spec.steps) {
    const req = { ...step };
    delete req.expect;
    const res = await session.request(req);
    if (step.expectOk === false) {
      if (res.ok !== false) throw new Error(spec.name + ' expected failure');
      continue;
    }
    if (step.expect !== undefined && !same(res, step.expect) && !matchPartial(res, step.expect)) {
      throw new Error(spec.name + ' failed: ' + JSON.stringify({ req, res, expect: step.expect }));
    }
    if (step.expect === undefined && res.ok !== true) {
      throw new Error(spec.name + ' unexpected response ' + JSON.stringify(res));
    }
  }
}

function matchPartial(res, expect) {
  if (expect === null || typeof expect !== 'object') return false;
  for (const key of Object.keys(expect)) {
    if (!same(res[key], expect[key])) return false;
  }
  return true;
}

async function runAgainst(kind, spec) {
  const { cmd, args } = serverCommand(kind);
  const child = spawn(cmd, args, { stdio: ['pipe', 'pipe', 'pipe'] });
  const session = new Session(child);
  const responses = [];
  try {
    for (const step of spec.steps) {
      const req = { ...step };
      delete req.expect;
      delete req.expectOk;
      responses.push(await session.request(req));
    }
  } finally {
    session.close();
    child.kill();
  }
  return responses;
}

async function main() {
  const idx = process.argv.indexOf('--server');
  const kind = idx >= 0 ? process.argv[idx + 1] : 'oracle';
  const compare = process.argv.includes('--compare');
  const dir = join(root, 'cases');
  const files = (await readdir(dir)).filter((f) => f.endsWith('.json')).sort();
  let failed = 0;
  for (const file of files) {
    const spec = JSON.parse(await readFile(join(dir, file), 'utf8'));
    try {
      if (compare) {
        const oracle = await runAgainst('oracle', spec);
        const ours = await runAgainst('textdoc', spec);
        if (JSON.stringify(oracle) !== JSON.stringify(ours)) {
          throw new Error('oracle/textdoc mismatch ' + JSON.stringify({ oracle, ours }));
        }
      } else {
        const { cmd, args } = serverCommand(kind);
        const child = spawn(cmd, args, { stdio: ['pipe', 'pipe', 'pipe'] });
        const session = new Session(child);
        try {
          await runCase(session, spec);
        } finally {
          session.close();
          child.kill();
        }
      }
      console.log('ok ' + spec.name);
    } catch (err) {
      failed++;
      console.error('fail ' + spec.name + ': ' + err.message);
    }
  }
  if (failed) process.exit(1);
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
