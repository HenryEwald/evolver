// Independent PT2-ring-audit.cjs check of a generated zero-vane dump (ZV1, Task 9).
// Usage: node planning/fluid/validation/ZV-audit.cjs --dump file.dmp --euler N --out dir
// The auditor reads the homework names and RD/HC/BB/VW/UVH/SEED_CHI. This
// writes a separate normalized copy under --out (the real dump is never
// changed): whole-identifier generated names become the homework names and
// the homework parameters are added only when absent. It applies only to the
// aligned homework gate: every mapped constraint must be declared with the
// homework formula, and conflicting metadata is refused. Then the unchanged
// auditor runs on the copy; coordinates, topology and all tags are preserved.
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const {spawnSync} = require('node:child_process');

const NAMES = {zv_lock_1: 'ypos', zv_lock_2: 'xpos', zv_lock_3: 'xneg', zv_lock_4: 'yneg',
  zv_plane_1: 'yzero', zv_plane_2: 'xzero', zv_win_1: 'xpv', zv_win_2: 'ypv',
  zv_win_3: 'xnv', zv_win_4: 'ynv', zv_height: 'vz'};
// The aligned homework constraints (Task 2), spaces removed, as the engine dumps them.
const FORMULAS = {zv_lock_1: 'y', zv_lock_2: 'x', zv_lock_3: '-x', zv_lock_4: '-y',
  zv_plane_1: 'y', zv_plane_2: 'x', zv_win_1: '(x-0.15)*(1-x)', zv_win_2: '(y-0.15)*(1-y)',
  zv_win_3: '(-x-0.15)*(1+x)', zv_win_4: '(-y-0.15)*(1+y)', zv_height: '(0.95-z)*(z+0.6)'};
const PARAMETERS = {RD: 1, HC: 0.6, BB: 0.5, VW: 0.15, UVH: 0.35};
const AUDITOR = path.join(__dirname, 'PT2-ring-audit.cjs');
const sha = data => crypto.createHash('sha256').update(data).digest('hex');
const mapping = JSON.stringify({names: NAMES, formulas: FORMULAS, parameters: PARAMETERS});

function normalize(dump, euler, outDir) {
  const original = fs.readFileSync(dump);
  let text = original.toString('utf8');
  // Dumped declarations: "CONSTRAINT NAME [NONNEGATIVE]" then "FUNCTION:  EXPR".
  const declared = {};
  for (const m of text.matchAll(/^CONSTRAINT\s+(\w+)([^\r\n]*)\r?\nFUNCTION:\s*([^\r\n]*)/gm))
    declared[m[1]] = (/\bNONNEGATIVE\b/.test(m[2]) ? '>=' : '=') + m[3].replace(/\s+/g, '');
  for (const [name, formula] of Object.entries(FORMULAS)) {
    const expected = (name.startsWith('zv_plane_') ? '=' : '>=') + formula;
    if (declared[name] !== expected)
      throw Error(`${dump}: ${name} is not the homework constraint (${declared[name] ?? 'undeclared'})`);
  }
  for (const name of Object.values(NAMES))
    if (new RegExp(`\\b${name}\\b`).test(text)) throw Error(`${dump}: already uses homework name ${name}`);
  for (const [generated, homework] of Object.entries(NAMES))
    text = text.replace(new RegExp(`\\b${generated}\\b`, 'g'), homework);
  const present = {};
  for (const m of text.matchAll(/^PARAMETER\s+(\w+)\s*=\s*([-+\deE.]+)/gim)) present[m[1].toUpperCase()] = Number(m[2]);
  const wanted = {...PARAMETERS, SEED_CHI: euler};
  const added = [];
  for (const [key, value] of Object.entries(wanted)) {
    if (key in present) {
      if (Math.abs(present[key] - value) > 1e-12) throw Error(`${dump}: conflicting ${key} ${present[key]} vs ${value}`);
    } else added.push(`PARAMETER ${key} = ${value}`);
  }
  text = added.join('\n') + (added.length ? '\n' : '') + text;
  fs.mkdirSync(outDir, {recursive: true});
  const copy = path.join(outDir, path.basename(dump, path.extname(dump)) + '-homework.dmp');
  fs.writeFileSync(copy, text);
  return {dump, copy, originalSha: sha(original), copySha: sha(text), mappingSha: sha(mapping), added};
}

function audit(dump, euler, outDir) {
  const n = normalize(dump, euler, outDir);
  const run = spawnSync(process.execPath, [AUDITOR, n.copy], {encoding: 'utf8', maxBuffer: 1 << 24});
  let result = null;
  try { result = JSON.parse(run.stdout)[0]; } catch (e) { /* reported below */ }
  return {...n, auditorSha: sha(fs.readFileSync(AUDITOR)), exit: run.status, stderr: (run.stderr || '').slice(0, 400), result};
}

module.exports = {audit, normalize, NAMES, FORMULAS, mappingSha: sha(mapping)};

if (require.main === module) {
  const arg = k => { const i = process.argv.indexOf(k); return i > 0 ? process.argv[i + 1] : undefined; };
  const dump = arg('--dump'), euler = Number(arg('--euler')), out = arg('--out');
  if (!dump || !Number.isInteger(euler) || !out) throw Error('Usage: --dump file --euler N --out dir');
  const r = audit(dump, euler, out);
  console.log(JSON.stringify(r, null, 2));
  if (r.exit !== 0 || !r.result) process.exitCode = 1;
}
