import { spawn } from 'node:child_process';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = dirname(fileURLToPath(import.meta.url));

function frameBytes(body) {
  const header = Buffer.alloc(4);
  header.writeUInt32LE(body.length, 0);
  return Buffer.concat([header, body]);
}

function jsonWithRawText(prefix, raw, suffix) {
  return Buffer.concat([Buffer.from(prefix, 'utf8'), raw, Buffer.from(suffix, 'utf8')]);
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
  requestRaw(body) {
    return new Promise((resolve, reject) => {
      const timer = setTimeout(() => reject(new Error('timeout')), 10000);
      this.waiters.push((value) => {
        clearTimeout(timer);
        resolve(value);
      });
      this.child.stdin.write(frameBytes(body), (err) => {
        if (err) {
          clearTimeout(timer);
          reject(err);
        }
      });
      this.pump();
    });
  }
  request(obj) {
    return this.requestRaw(Buffer.from(JSON.stringify(obj), 'utf8'));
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

const validCases = [
  { name: 'ascii', text: 'Hello' },
  { name: 'latin1-2byte', text: 'é' },
  { name: 'bmp-3byte', text: '€' },
  { name: 'supplementary', text: '𐐀' },
  { name: 'max-bmp', text: '\uFFFF' },
  { name: 'min-supplementary', text: '\u{10000}' },
  { name: 'max-unicode', text: '\u{10FFFF}' },
  { name: 'bom', text: '\uFEFFabc' },
  { name: 'combining', text: 'e\u0301' },
  { name: 'mixed-lines', text: 'a𐐀b\né€\r\n' },
  { name: 'nul', text: 'a\u0000b' },
];

const escapeCases = [
  { name: 'json-escape-bmp', body: '{"op":"create","id":1,"version":0,"text":"a\\u20ACb"}' },
  { name: 'json-escape-pair', body: '{"op":"create","id":1,"version":0,"text":"a\\uD83D\\uDE00b"}' },
  { name: 'json-escape-lone-high', body: '{"op":"create","id":1,"version":0,"text":"a\\uD800b"}' },
  { name: 'json-escape-lone-low', body: '{"op":"create","id":1,"version":0,"text":"a\\uDC00b"}' },
];

const invalidCases = [
  { name: 'lone-continuation', raw: Buffer.from([0x80]) },
  { name: 'invalid-ff', raw: Buffer.from([0xff]) },
  { name: 'invalid-fe', raw: Buffer.from([0xfe]) },
  { name: 'overlong-nul', raw: Buffer.from([0xc0, 0x80]) },
  { name: 'overlong-3', raw: Buffer.from([0xe0, 0x80, 0x80]) },
  { name: 'overlong-4', raw: Buffer.from([0xf0, 0x80, 0x80, 0x80]) },
  { name: 'encoded-surrogate', raw: Buffer.from([0xed, 0xa0, 0x80]) },
  { name: 'above-max', raw: Buffer.from([0xf4, 0x90, 0x80, 0x80]) },
  { name: 'truncated-2', raw: Buffer.from([0xc2]) },
  { name: 'truncated-3', raw: Buffer.from([0xe2, 0x82]) },
  { name: 'truncated-4', raw: Buffer.from([0xf0, 0x9f, 0x98]) },
  { name: 'bad-continuation', raw: Buffer.from([0xe2, 0x28, 0xa1]) },
  { name: 'mixed-invalid', raw: Buffer.concat([Buffer.from('a'), Buffer.from([0xff]), Buffer.from('b')]) },
  { name: 'invalid-then-newline', raw: Buffer.concat([Buffer.from([0xff]), Buffer.from('\\nX')]) },
  { name: 'truncated-lead-then-space', raw: Buffer.from([0xe0, 0x20]) },
  { name: 'illegal-continuation-then-ascii', raw: Buffer.from([0xe2, 0x82, 0x61]) },
];

async function queryBoth(oracle, ours, name) {
  const queries = [
    { op: 'getText', id: 1 },
    { op: 'lineCount', id: 1 },
    { op: 'invariants', id: 1 },
  ];
  const text = await oracle.request({ op: 'getText', id: 1 });
  const lines = await oracle.request({ op: 'lineCount', id: 1 });
  const units = (text.text ?? '').length;
  for (let offset = -1; offset <= units + 1; offset++) {
    queries.push({ op: 'positionAt', id: 1, offset });
  }
  for (let line = -1; line <= (lines.lineCount ?? 1) + 1; line++) {
    queries.push({ op: 'getLineRange', id: 1, line });
    queries.push({ op: 'getEOLCharacters', id: 1, line });
    for (const character of [-1, 0, 1, 2, 3, 8]) {
      queries.push({ op: 'offsetAt', id: 1, line, character });
    }
  }
  if ((lines.lineCount ?? 0) > 0) {
    queries.push({
      op: 'getText',
      id: 1,
      range: { start: { line: 0, character: 0 }, end: { line: 0, character: 2 } },
    });
    queries.push({
      op: 'getText',
      id: 1,
      range: { start: { line: 0, character: 1 }, end: { line: 0, character: 2 } },
    });
  }
  for (const query of queries) {
    const oracleRes = await oracle.request(query);
    const ourRes = await ours.request(query);
    if (query.op === 'invariants') {
      if (ourRes.ok !== true) throw new Error(name + ' invariant ' + JSON.stringify(ourRes));
      continue;
    }
    if (JSON.stringify(oracleRes) !== JSON.stringify(ourRes)) {
      throw new Error(name + ' mismatch ' + JSON.stringify({ query, oracleRes, ourRes }));
    }
  }
}

async function runValid(oracle, ours, spec) {
  const create = { op: 'create', id: 1, version: 0, text: spec.text };
  const oracleCreate = await oracle.request(create);
  const ourCreate = await ours.request(create);
  if (JSON.stringify(oracleCreate) !== JSON.stringify(ourCreate)) {
    throw new Error(spec.name + ' create mismatch ' + JSON.stringify({ oracleCreate, ourCreate }));
  }
  await queryBoth(oracle, ours, spec.name);
  const update = {
    op: 'update',
    id: 1,
    version: 1,
    changes: [{ text: spec.text, range: { start: { line: 0, character: 0 }, end: { line: 0, character: 0 } } }],
  };
  const oracleUpdate = await oracle.request(update);
  const ourUpdate = await ours.request(update);
  if (JSON.stringify(oracleUpdate) !== JSON.stringify(ourUpdate)) {
    throw new Error(spec.name + ' update mismatch ' + JSON.stringify({ oracleUpdate, ourUpdate }));
  }
  await queryBoth(oracle, ours, spec.name + ' after insert');
}

async function runEscape(oracle, ours, spec) {
  const create = Buffer.from(spec.body, 'utf8');
  const oracleCreate = await oracle.requestRaw(create);
  const ourCreate = await ours.requestRaw(create);
  if (JSON.stringify(oracleCreate) !== JSON.stringify(ourCreate)) {
    throw new Error(spec.name + ' create mismatch ' + JSON.stringify({ oracleCreate, ourCreate }));
  }
  await queryBoth(oracle, ours, spec.name);
  const text = (await oracle.request({ op: 'getText', id: 1 })).text ?? '';
  const update = {
    op: 'update',
    id: 1,
    version: 1,
    changes: [{ text, range: { start: { line: 0, character: 1 }, end: { line: 0, character: 1 } } }],
  };
  const oracleUpdate = await oracle.request(update);
  const ourUpdate = await ours.request(update);
  if (JSON.stringify(oracleUpdate) !== JSON.stringify(ourUpdate)) {
    throw new Error(spec.name + ' update mismatch ' + JSON.stringify({ oracleUpdate, ourUpdate }));
  }
  await queryBoth(oracle, ours, spec.name + ' after insert');
}

async function runInvalid(oracle, ours, spec) {
  const create = jsonWithRawText('{"op":"create","id":1,"version":0,"text":"', spec.raw, '"}');
  const oracleCreate = await oracle.requestRaw(create);
  const ourCreate = await ours.requestRaw(create);
  if (JSON.stringify(oracleCreate) !== JSON.stringify(ourCreate)) {
    throw new Error(spec.name + ' create mismatch ' + JSON.stringify({ oracleCreate, ourCreate }));
  }
  await queryBoth(oracle, ours, spec.name);
  const update = jsonWithRawText(
    '{"op":"update","id":1,"version":1,"changes":[{"text":"',
    spec.raw,
    '","range":{"start":{"line":0,"character":0},"end":{"line":0,"character":0}}}]}',
  );
  const oracleUpdate = await oracle.requestRaw(update);
  const ourUpdate = await ours.requestRaw(update);
  if (JSON.stringify(oracleUpdate) !== JSON.stringify(ourUpdate)) {
    throw new Error(spec.name + ' update mismatch ' + JSON.stringify({ oracleUpdate, ourUpdate }));
  }
  await queryBoth(oracle, ours, spec.name + ' after insert');
}

async function runTreeMidSurrogate(oracle, ours) {
  const text = Array.from({ length: 1200 }, () => 'a𐐀b').join('\n');
  const create = { op: 'create', id: 1, version: 0, text };
  const oracleCreate = await oracle.request(create);
  const ourCreate = await ours.request(create);
  if (JSON.stringify(oracleCreate) !== JSON.stringify(ourCreate)) {
    throw new Error('tree-mid-surrogate create mismatch ' + JSON.stringify({ oracleCreate, ourCreate }));
  }
  await queryBoth(oracle, ours, 'tree-mid-surrogate');
  const update = {
    op: 'update',
    id: 1,
    version: 1,
    changes: [{ text: 'x', range: { start: { line: 5, character: 2 }, end: { line: 5, character: 2 } } }],
  };
  const oracleUpdate = await oracle.request(update);
  const ourUpdate = await ours.request(update);
  if (JSON.stringify(oracleUpdate) !== JSON.stringify(ourUpdate)) {
    throw new Error('tree-mid-surrogate update mismatch ' + JSON.stringify({ oracleUpdate, ourUpdate }));
  }
  await queryBoth(oracle, ours, 'tree-mid-surrogate after insert');
}

async function main() {
  const oracleChild = launch('oracle');
  const ourChild = launch('textdoc');
  const oracle = new Session(oracleChild);
  const ours = new Session(ourChild);
  let failed = 0;
  for (const spec of validCases) {
    try {
      await runValid(oracle, ours, spec);
      console.log('ok ' + spec.name);
    } catch (err) {
      failed++;
      console.error('fail ' + spec.name + ': ' + err.message);
    }
  }
  for (const spec of escapeCases) {
    try {
      await runEscape(oracle, ours, spec);
      console.log('ok ' + spec.name);
    } catch (err) {
      failed++;
      console.error('fail ' + spec.name + ': ' + err.message);
    }
  }
  try {
    await runTreeMidSurrogate(oracle, ours);
    console.log('ok tree-mid-surrogate');
  } catch (err) {
    failed++;
    console.error('fail tree-mid-surrogate: ' + err.message);
  }
  for (const spec of invalidCases) {
    try {
      await runInvalid(oracle, ours, spec);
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
