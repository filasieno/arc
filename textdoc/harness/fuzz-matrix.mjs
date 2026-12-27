import { spawn } from 'node:child_process';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = dirname(fileURLToPath(import.meta.url));
const steps = process.env.FUZZ_STEPS ?? '10000';
const seed = process.env.FUZZ_SEED ?? '20261226';
const keeps = (process.env.FUZZ_GC_KEEP ?? '1,2,4,8').split(',').map((s) => s.trim()).filter(Boolean);

function run(args) {
  return new Promise((resolve, reject) => {
    const child = spawn(process.execPath, [join(root, 'fuzz.mjs'), ...args], { stdio: 'inherit' });
    child.on('exit', (code) => {
      if (code === 0) resolve();
      else reject(new Error('fuzz failed: ' + args.join(' ')));
    });
  });
}

async function main() {
  await run(['--steps', steps, '--seed', seed]);
  for (const keep of keeps) {
    await run(['--steps', steps, '--seed', seed, '--gc', '--keep', keep]);
  }
}

main().catch((err) => {
  console.error(err);
  process.exit(1);
});
