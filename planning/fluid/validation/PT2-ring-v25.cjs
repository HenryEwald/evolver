// PT2 ring Phase A V25 runner. Run from the repository root.
//   node planning/fluid/validation/PT2-ring-v25.cjs sweeps   fill sweeps, every seed and Bond number
//   node planning/fluid/validation/PT2-ring-v25.cjs upfresh  amendment: W3 and W4 prepared at 0.20, swept up
//   node planning/fluid/validation/PT2-ring-v25.cjs pushes   vent/outflow pushes from selected states
//   node planning/fluid/validation/PT2-ring-v25.cjs mesh     one refinement of selected fill 0.8/0.5 states
//   node planning/fluid/validation/PT2-ring-v25.cjs table    compile rows, selection and CSV
// Raw logs, preambles, models and dumps stay local in .sdd/tank/phaseA-v25.
// Settings and acceptance rules: PT2-ring-phaseA-V25-settings.md.
const fs = require('node:fs');
const cp = require('node:child_process');
const path = require('node:path');

const DIR = '.sdd/tank/phaseA-v25c';  // V25c; V25 and V25b histories stay in their own dirs
const BUDGET = 5400;        // seconds per Evolver process
const PARALLEL = 12;
const BONDS = [0, 0.3];
const SEEDS = ['W1', 'W2', 'W3', 'W4'];
const CHI = {W1: 2, W2: 2, W3: 2, W4: 0};

const tag = b => `bo${b}`;
function run(label, preamble, model) {
  const json = `${DIR}/${label}.json`;
  if (fs.existsSync(json)) throw Error(`${label} exists; keep earlier histories`);
  const cmd = `${DIR}/${label}.cmd`;
  fs.writeFileSync(cmd, preamble + 'q\nq\n');
  const out = fs.openSync(`${DIR}/${label}.log`, 'w'), err = fs.openSync(`${DIR}/${label}.err`, 'w');
  const start = Date.now();
  return new Promise(resolve => {
    const child = cp.spawn(path.resolve('build-native/bin/evolver.exe'), ['-x', '-f', cmd, model],
      {cwd: process.cwd(), windowsHide: true, stdio: ['ignore', out, err],
       env: {...process.env, EVOLVERPATH: `${path.resolve('fe')};${path.resolve('doc')}`}});
    let timeout = false;
    const timer = setTimeout(() => { timeout = true; child.kill(); }, BUDGET * 1000);
    child.on('exit', code => {
      clearTimeout(timer); fs.closeSync(out); fs.closeSync(err);
      const text = fs.readFileSync(`${DIR}/${label}.log`, 'utf8') + fs.readFileSync(`${DIR}/${label}.err`, 'utf8');
      const warnings = {};
      for (const m of text.matchAll(/(?:WARNING|ERROR)\s+(\d+)/g)) warnings[m[1]] = (warnings[m[1]] || 0) + 1;
      const summary = {label, model, code, timeout, seconds: (Date.now() - start) / 1000, warnings,
        zeroAreaLines: text.split(/\r?\n/).filter(x => /zero area/i.test(x)).length};
      fs.writeFileSync(json, JSON.stringify(summary, null, 2) + '\n');
      process.stdout.write(`${label}: exit ${code} timeout ${timeout} ${summary.seconds.toFixed(0)}s\n`);
      resolve(summary);
    });
  });
}
async function pool(jobs) {
  const results = [];
  let next = 0;
  async function worker() { while (next < jobs.length) { const j = jobs[next++]; results.push(await j()); } }
  await Promise.all(Array.from({length: Math.min(PARALLEL, jobs.length)}, worker));
  return results;
}
const sweepPreamble = (bond, up, prepare, prefix) =>
  `run_bond := ${bond};\nrun_up := ${up};\nrun_prepare := ${prepare};\n` +
  `run_prefix := "${prefix}";\nread "planning/fluid/validation/PT2-ring-phaseA-V25c-sweep.cmd";\n`;

async function sweeps() {
  fs.mkdirSync(`${DIR}/models`, {recursive: true});
  cp.execFileSync('node', ['planning/fluid/validation/PT2-ring-seeds.cjs', `${DIR}/models`], {stdio: 'inherit'});
  const down = [];
  for (const b of BONDS) for (const s of SEEDS) {
    const label = `${s}-${tag(b)}-down`;
    down.push(() => run(label, sweepPreamble(b, 0, 1, `${DIR}/${label}`), `${DIR}/models/seed-${s}.fe`)
      .then(r => s !== 'W4' ? r : run(`W4-${tag(b)}-up`,
        sweepPreamble(b, 1, 0, `${DIR}/W4-${tag(b)}-up`), `${DIR}/${label}-f0.20.dmp`)));
  }
  await pool(down);
}

// Amendment: W3 and the ring prepared fresh at fill 0.20 and swept up.
async function upfresh() {
  const jobs = [];
  for (const b of BONDS) for (const s of ['W3', 'W4']) {
    const label = `${s}-${tag(b)}-upfresh`;
    jobs.push(() => run(label, `run_bond := ${b};\nrun_prefix := "${DIR}/${label}";\n` +
      'read "planning/fluid/validation/PT2-ring-phaseA-V25c-sweep-up.cmd";\n', `${DIR}/models/seed-${s}.fe`));
  }
  await pool(jobs);
}

// Pair each AUDIT line with the report line that follows it.
function rows(label) {
  const file = `${DIR}/${label}.log`;
  if (!fs.existsSync(file)) return [];
  const lines = fs.readFileSync(file, 'utf8').split(/\r?\n/), out = [];
  for (let i = 0; i < lines.length; i++) {
    if (!lines[i].startsWith('AUDIT,')) continue;
    const a = lines[i].split(','), r = (lines.slice(i + 1).find(l => /^\d\.\d{3},/.test(l)) || '').split(',');
    const counts = (lines.slice(i + 1).find(l => l.startsWith('COUNTS,')) || ',,,0').split(',');
    const row = {run: label, fill: +a[1], bond: +a[2], label: a[3], bad: +a[4], missing: +a[5],
      degenerate: +a[6], edgeRatio: +a[7], areaRatio: +a[8], volErr: +a[9], iters: +a[10],
      converged: +a[11], change: +a[12], seed: a[14], chi: +a[15], topoFailed: +a[16], wall: +a[17],
      windows: +a[18], width: +a[19], collapsed: +a[20],
      xg: +r[6], yg: +r[7], zg: +r[8], xl: +r[9], yl: +r[10], zl: +r[11], area: +r[12], energy: +r[13],
      vgas: +r[5], facets: +counts[3]};
    const fails = [];
    if (row.facets < 3000) fails.push('facets');
    if (row.area < 0.998 * Math.cbrt(36 * Math.PI * row.vgas ** 2)) fails.push('sphere-area');
    if (row.bond > 0 && !(row.yg > 0 && row.yl < 0)) fails.push('buoyancy');
    if (row.bad || row.missing) fails.push('constraint');
    if (row.degenerate) fails.push('degenerate');
    if (!(row.edgeRatio <= 10 && row.areaRatio <= 100)) fails.push('spread');
    if (!(row.volErr <= 1e-7)) fails.push('volume');
    if (!row.converged) fails.push('unconverged');
    if (row.topoFailed || row.chi !== CHI[row.seed]) fails.push('topology');
    if (row.wall) fails.push('wall');
    if (row.collapsed) fails.push('collapsed');
    row.fails = fails; row.valid = fails.length === 0;
    out.push(row);
  }
  return out;
}
const sweepRuns = () => BONDS.flatMap(b => [...SEEDS.map(s => `${s}-${tag(b)}-down`), `W4-${tag(b)}-up`,
  `W3-${tag(b)}-upfresh`, `W4-${tag(b)}-upfresh`]);
const key = x => x.toFixed(2);

// Selection: at each Bond number and fill, the valid post-shake state of
// lowest energy. Its dump is the start of the vent and outflow pushes.
function select() {
  const all = sweepRuns().flatMap(rows).filter(r => r.label.endsWith('-shake'));
  const sel = [];
  for (const b of BONDS) for (let k = 0; k <= 12; k++) {
    const f = 0.2 + 0.05 * k;
    const valid = all.filter(r => r.bond === b && key(r.fill) === key(f) && r.valid)
      .sort((p, q) => p.energy - q.energy);
    sel.push({bond: b, fill: +key(f), best: valid[0] || null, valid: valid.length});
  }
  return sel;
}

async function pushes() {
  const jobs = [];
  for (const s of select()) {
    if (!s.best) continue;
    const dump = `${DIR}/${s.best.run}-f${key(s.fill)}.dmp`;
    for (const [dz, name] of [[1, 'vent'], [-1, 'outflow']]) {
      const label = `push-${tag(s.bond)}-f${key(s.fill)}-${name}`;
      jobs.push(() => run(label, `run_dz := ${dz};\nrun_prefix := "${DIR}/${label}";\n` +
        'read "planning/fluid/validation/PT2-ring-phaseA-V25-push.cmd";\n', dump));
    }
  }
  await pool(jobs);
}

async function mesh() {
  const jobs = [];
  for (const s of select()) {
    if (!s.best || ![0.8, 0.5].includes(s.fill)) continue;
    const label = `mesh-${tag(s.bond)}-f${key(s.fill)}`;
    jobs.push(() => run(label, `run_prefix := "${DIR}/${label}";\n` +
      'read "planning/fluid/validation/PT2-ring-phaseA-V25-mesh.cmd";\n',
      `${DIR}/${s.best.run}-f${key(s.fill)}.dmp`));
  }
  await pool(jobs);
}

function table() {
  const sweepRows = sweepRuns().flatMap(rows);
  const pushRows = fs.readdirSync(DIR).filter(f => /^(push|mesh)-.*\.log$/.test(f))
    .flatMap(f => rows(f.replace(/\.log$/, '')).slice(-1));
  const cols = ['run', 'bond', 'fill', 'label', 'seed', 'valid', 'fails', 'facets', 'iters', 'converged', 'change',
    'energy', 'area', 'xg', 'yg', 'zg', 'xl', 'yl', 'zl', 'degenerate', 'edgeRatio', 'areaRatio', 'volErr',
    'chi', 'wall', 'windows', 'width', 'collapsed'];
  const csv = [cols.join(',')].concat([...sweepRows, ...pushRows].map(r =>
    cols.map(c => c === 'fails' ? r.fails.join('+') : r[c]).join(',')));
  fs.writeFileSync(`${DIR}/rows.csv`, csv.join('\n') + '\n');
  fs.writeFileSync(`${DIR}/selection.json`, JSON.stringify(select(), null, 2) + '\n');
  process.stdout.write(`${DIR}/rows.csv: ${csv.length - 1} rows\n`);
}

const stage = process.argv[2];
if (stage === 'sweeps') sweeps();
else if (stage === 'upfresh') upfresh();
else if (stage === 'pushes') pushes();
else if (stage === 'mesh') mesh();
else if (stage === 'table') table();
else throw Error('Stage: sweeps, pushes, mesh or table');
