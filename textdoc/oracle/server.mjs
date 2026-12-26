import { TextDocument } from 'vscode-languageserver-textdocument';

const docs = new Map();

function readExact(stream, n) {
  return new Promise((resolve, reject) => {
    const chunks = [];
    let got = 0;
    const onReadable = () => {
      while (got < n) {
        const chunk = stream.read(n - got);
        if (chunk === null) return;
        chunks.push(chunk);
        got += chunk.length;
      }
      cleanup();
      resolve(Buffer.concat(chunks, n));
    };
    const onEnd = () => {
      cleanup();
      resolve(null);
    };
    const onError = (err) => {
      cleanup();
      reject(err);
    };
    const cleanup = () => {
      stream.off('readable', onReadable);
      stream.off('end', onEnd);
      stream.off('error', onError);
    };
    stream.on('readable', onReadable);
    stream.on('end', onEnd);
    stream.on('error', onError);
    onReadable();
  });
}

function writeFrame(obj) {
  const body = Buffer.from(JSON.stringify(obj), 'utf8');
  const header = Buffer.alloc(4);
  header.writeUInt32LE(body.length, 0);
  return new Promise((resolve, reject) => {
    process.stdout.write(Buffer.concat([header, body]), (err) => {
      if (err) reject(err);
      else resolve();
    });
  });
}

function pos(line, character) {
  return { line, character };
}

function handle(req) {
  const op = req.op;
  if (op === 'create') {
    const text = req.text ?? '';
    const size = req.declaredSize ?? Buffer.byteLength(text, 'utf8');
    if (size > 4 * 1024 * 1024 * 1024) {
      return { ok: false, error: 'too_large' };
    }
    const doc = TextDocument.create(req.uri ?? 'file://doc', req.languageId ?? 'text', req.version ?? 0, text);
    docs.set(req.id ?? 1, doc);
    return { ok: true, version: doc.version, lineCount: doc.lineCount };
  }
  const doc = docs.get(req.id ?? 1);
  if (!doc && op !== 'create') return { ok: false, error: 'missing' };
  if (op === 'update') {
    TextDocument.update(doc, req.changes ?? [], req.version ?? doc.version);
    return { ok: true, version: doc.version, lineCount: doc.lineCount, text: doc.getText() };
  }
  if (op === 'getText') {
    if (req.range) return { ok: true, text: doc.getText(req.range) };
    return { ok: true, text: doc.getText() };
  }
  if (op === 'positionAt') {
    const p = doc.positionAt(req.offset ?? 0);
    return { ok: true, line: p.line, character: p.character };
  }
  if (op === 'offsetAt') {
    return { ok: true, offset: doc.offsetAt(pos(req.line ?? 0, req.character ?? 0)) };
  }
  if (op === 'lineCount') return { ok: true, lineCount: doc.lineCount };
  if (op === 'getLineRange') {
    const r = doc.getLineRange(req.line ?? 0);
    return { ok: true, start: r.start, end: r.end };
  }
  if (op === 'getEOLCharacters') return { ok: true, eol: doc.getEOLCharacters(req.line ?? 0) };
  if (op === 'collect') return { ok: true };
  if (op === 'didOpen') {
    return handle({ ...req, op: 'create', text: req.text ?? '' });
  }
  if (op === 'didChange') {
    return handle({ ...req, op: 'update', changes: req.changes ?? [] });
  }
  if (op === 'didClose') {
    docs.delete(req.id ?? 1);
    return { ok: true };
  }
  if (op === 'didSave') return { ok: true };
  if (op === 'invariants') return { ok: true };
  return { ok: false, error: 'unknown' };
}

async function main() {
  process.stdin.pause();
  for (;;) {
    const header = await readExact(process.stdin, 4);
    if (header === null) break;
    const len = header.readUInt32LE(0);
    const body = await readExact(process.stdin, len);
    if (body === null) break;
    const req = JSON.parse(body.toString('utf8'));
    await writeFrame(handle(req));
  }
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
