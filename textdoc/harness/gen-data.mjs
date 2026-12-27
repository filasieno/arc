import { mkdir, writeFile } from 'node:fs/promises';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const dir = join(dirname(fileURLToPath(import.meta.url)), 'data');

function create(text) {
  return { op: 'create', id: 1, uri: 'file://foo/bar', languageId: 'text', version: 0, text };
}

const cases = [];
function add(name, input, extra = {}) {
  cases.push({ name, input, dense: true, ...extra });
}

add('empty', [create('')]);
add('single line', [create('Hello World')]);
add('multiple lines', [create('ABCDE\nFGHIJ\nKLMNO\n')]);
add('starts with newline', [create('\nABCDE')]);
add('cr endings', [create('ABCDE\rFGHIJ')]);
add('lf endings', [create('ABCDE\nFGHIJ')]);
add('crlf endings', [create('ABCDE\r\nFGHIJ')]);
add('double lf', [create('ABCDE\n\nFGHIJ')]);
add('double cr', [create('ABCDE\r\rFGHIJ')]);
add('lf then cr', [create('ABCDE\n\rFGHIJ')]);
add('mixed eol', [create('A\nB\rC\r\nD')]);
add('utf16 supplementary', [create('a𐐀b')]);
add('page boundary 128', [create('x'.repeat(128))]);
add('page boundary 129', [create('x'.repeat(129))]);
add('page boundary 4096', [create('x'.repeat(4096))]);
add('tree promotion 4097', [create('x'.repeat(4097))]);
add('10000 character line', [create('x'.repeat(10000))]);
add('10000 newline lines', [create('\n'.repeat(10000))]);
add('full update', [create('abc123'), { op: 'update', id: 1, version: 1, changes: [{ text: 'efg456' }] }]);
add('several full updates', [create('abc123'), { op: 'update', id: 1, version: 2, changes: [{ text: 'hello' }, { text: 'world' }] }]);
add('crlf join insert lf', [create('a\rb'), { op: 'update', id: 1, version: 1, changes: [{ text: '\n', range: { start: { line: 1, character: 0 }, end: { line: 1, character: 0 } } }] }]);
add('crlf join insert cr', [create('a\nb'), { op: 'update', id: 1, version: 1, changes: [{ text: '\r', range: { start: { line: 0, character: 1 }, end: { line: 0, character: 1 } } }] }]);
add('crlf join delete middle', [create('a\rX\nb'), { op: 'update', id: 1, version: 1, changes: [{ text: '', range: { start: { line: 1, character: 0 }, end: { line: 1, character: 1 } } }] }]);
add('incremental remove', [create('function abc() {\n  console.log("hello, world!");\n}'), { op: 'update', id: 1, version: 1, changes: [{ text: '', range: { start: { line: 1, character: 15 }, end: { line: 1, character: 28 } } }] }]);
add('reversed range update', [create('abcdef'), { op: 'update', id: 1, version: 1, changes: [{ text: 'Z', range: { start: { line: 0, character: 4 }, end: { line: 0, character: 1 } } }] }]);
add('range past end', [create('foo\nbar'), { op: 'update', id: 1, version: 2, changes: [{ text: 'abc123', range: { start: { line: 3, character: 0 }, end: { line: 6, character: 10 } } }] }]);
add('batched crlf', [create('a\rb'), { op: 'update', id: 1, version: 1, changes: [{ text: '\n', range: { start: { line: 1, character: 0 }, end: { line: 1, character: 0 } } }, { text: 'X', range: { start: { line: 1, character: 0 }, end: { line: 1, character: 0 } } }] }]);
add('didSave keeps content', [create('keep'), { op: 'didSave', id: 1, text: 'replace' }]);
add('promote then edit', [create('x'.repeat(4097)), { op: 'update', id: 1, version: 1, changes: [{ text: 'Y', range: { start: { line: 0, character: 0 }, end: { line: 0, character: 1 } } }] }]);
add('reject over 4 gib', [{ op: 'create', id: 1, text: '', declaredSize: 4 * 1024 * 1024 * 1024 + 1, expectFail: true }], { dense: false, queries: [] });

await mkdir(dir, { recursive: true });
let i = 0;
for (const spec of cases) {
  const name = String(i).padStart(2, '0') + '-' + spec.name.toLowerCase().replace(/[^a-z0-9]+/g, '-') + '.json';
  await writeFile(join(dir, name), JSON.stringify(spec, null, 2) + '\n');
  i++;
}
console.log('wrote ' + cases.length + ' data cases');
