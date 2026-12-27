import { mkdir, writeFile } from 'node:fs/promises';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const dir = join(dirname(fileURLToPath(import.meta.url)), 'cases');

function create(text) {
  return { op: 'create', id: 1, uri: 'file://foo/bar', languageId: 'text', version: 0, text };
}

const cases = [];

function add(name, steps) {
  cases.push({ name, steps });
}

add('Empty content', [
  create(''),
  { op: 'lineCount', id: 1, expect: { ok: true, lineCount: 1 } },
  { op: 'offsetAt', id: 1, line: 0, character: 0, expect: { ok: true, offset: 0 } },
  { op: 'positionAt', id: 1, offset: 0, expect: { ok: true, line: 0, character: 0 } },
]);

add('Single line', [
  create('Hello World'),
  { op: 'lineCount', id: 1, expect: { ok: true, lineCount: 1 } },
  { op: 'offsetAt', id: 1, line: 0, character: 5, expect: { ok: true, offset: 5 } },
  { op: 'positionAt', id: 1, offset: 5, expect: { ok: true, line: 0, character: 5 } },
]);

add('Multiple lines', [
  create('ABCDE\nFGHIJ\nKLMNO\n'),
  { op: 'lineCount', id: 1, expect: { ok: true, lineCount: 4 } },
  { op: 'offsetAt', id: 1, line: 3, character: 0, expect: { ok: true, offset: 18 } },
  { op: 'positionAt', id: 1, offset: 18, expect: { ok: true, line: 3, character: 0 } },
]);

add('Starts with newline', [
  create('\nABCDE'),
  { op: 'lineCount', id: 1, expect: { ok: true, lineCount: 2 } },
  { op: 'positionAt', id: 1, offset: 1, expect: { ok: true, line: 1, character: 0 } },
]);

add('Newline characters CRLF', [
  create('ABCDE\r\nFGHIJ'),
  { op: 'lineCount', id: 1, expect: { ok: true, lineCount: 2 } },
  { op: 'offsetAt', id: 1, line: 1, character: 0, expect: { ok: true, offset: 7 } },
]);

add('Newline characters CR', [
  create('ABCDE\rFGHIJ'),
  { op: 'offsetAt', id: 1, line: 1, character: 0, expect: { ok: true, offset: 6 } },
]);

add('getText range', [
  create('12345\n12345\n12345'),
  { op: 'getText', id: 1, range: { start: { line: 0, character: 4 }, end: { line: 1, character: 1 } }, expect: { ok: true, text: '5\n1' } },
]);

add('Invalid inputs at end of line', [
  create('A\nB\rC\r\nD'),
  { op: 'offsetAt', id: 1, line: 2, character: 2, expect: { ok: true, offset: 5 } },
  { op: 'positionAt', id: 1, offset: 6, expect: { ok: true, line: 2, character: 1 } },
]);

add('Trailing newline produces empty last line', [
  create('ABCDE\nFGHIJ\n'),
  { op: 'lineCount', id: 1, expect: { ok: true, lineCount: 3 } },
  { op: 'getLineRange', id: 1, line: 2, expect: { ok: true, start: { line: 2, character: 0 }, end: { line: 2, character: 0 } } },
]);

add('getEOLCharacters mixed', [
  create('ABCDE\nFGHIJ\r\nKLMNO\rPQRST'),
  { op: 'getEOLCharacters', id: 1, line: 0, expect: { ok: true, eol: '\n' } },
  { op: 'getEOLCharacters', id: 1, line: 1, expect: { ok: true, eol: '\r\n' } },
  { op: 'getEOLCharacters', id: 1, line: 2, expect: { ok: true, eol: '\r' } },
]);

add('One full update', [
  create('abc123'),
  { op: 'update', id: 1, version: 1, changes: [{ text: 'efg456' }], expect: { ok: true, version: 1, text: 'efg456' } },
]);

add('Several full content updates', [
  create('abc123'),
  { op: 'update', id: 1, version: 2, changes: [{ text: 'hello' }, { text: 'world' }], expect: { ok: true, text: 'world' } },
]);

add('CRLF join insert LF', [
  create('a\rb'),
  { op: 'update', id: 1, version: 1, changes: [{ text: '\n', range: { start: { line: 1, character: 0 }, end: { line: 1, character: 0 } } }], expect: { ok: true, text: 'a\r\nb' } },
  { op: 'lineCount', id: 1, expect: { ok: true, lineCount: 2 } },
]);

add('CRLF join insert CR', [
  create('a\nb'),
  { op: 'update', id: 1, version: 1, changes: [{ text: '\r', range: { start: { line: 0, character: 1 }, end: { line: 0, character: 1 } } }], expect: { ok: true, text: 'a\r\nb' } },
  { op: 'lineCount', id: 1, expect: { ok: true, lineCount: 2 } },
]);

add('Incremental remove', [
  create('function abc() {\n  console.log("hello, world!");\n}'),
  { op: 'update', id: 1, version: 1, changes: [{ text: '', range: { start: { line: 1, character: 15 }, end: { line: 1, character: 28 } } }], expect: { ok: true, text: 'function abc() {\n  console.log("");\n}' } },
]);

add('Invalid update range past end', [
  create('foo\nbar'),
  { op: 'update', id: 1, version: 2, changes: [{ text: 'abc123', range: { start: { line: 3, character: 0 }, end: { line: 6, character: 10 } } }], expect: { ok: true, text: 'foo\nbarabc123' } },
]);

add('10000 character line', [
  create('x'.repeat(10000)),
  { op: 'lineCount', id: 1, expect: { ok: true, lineCount: 1 } },
  { op: 'offsetAt', id: 1, line: 0, character: 10000, expect: { ok: true, offset: 10000 } },
  { op: 'positionAt', id: 1, offset: 10000, expect: { ok: true, line: 0, character: 10000 } },
]);

add('10000 newline only lines', [
  create('\n'.repeat(10000)),
  { op: 'lineCount', id: 1, expect: { ok: true, lineCount: 10001 } },
  { op: 'offsetAt', id: 1, line: 10000, character: 0, expect: { ok: true, offset: 10000 } },
]);

add('Reject declared size above 4 GiB', [
  { op: 'create', id: 1, text: '', declaredSize: 4 * 1024 * 1024 * 1024 + 1, expectOk: false },
]);

add('UTF-16 supplementary character', [
  create('a𐐀b'),
  { op: 'offsetAt', id: 1, line: 0, character: 3, expect: { ok: true, offset: 3 } },
  { op: 'positionAt', id: 1, offset: 3, expect: { ok: true, line: 0, character: 3 } },
  { op: 'positionAt', id: 1, offset: 2, expect: { ok: true, line: 0, character: 2 } },
]);

add('didSave keeps content', [
  create('keep'),
  { op: 'didSave', id: 1, text: 'replace', expect: { ok: true } },
  { op: 'getText', id: 1, expect: { ok: true, text: 'keep' } },
]);

await mkdir(dir, { recursive: true });
let i = 0;
for (const spec of cases) {
  const name = String(i).padStart(2, '0') + '-' + spec.name.toLowerCase().replace(/[^a-z0-9]+/g, '-') + '.json';
  await writeFile(join(dir, name), JSON.stringify(spec, null, 2) + '\n');
  i++;
}
console.log('wrote ' + cases.length + ' cases');
