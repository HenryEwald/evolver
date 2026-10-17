// ZV1 fresh-process numerical gate for generated zero-vane models (Task 9).
// node planning/fluid/validation/ZV-cli.cjs --exe build-native/bin/evolver.exe
//   --models build-zero-vanes/emitted --out build-zero-vanes/cli
//   --summary planning/fluid/validation/ZV1.txt [--checks planning/gui/validation/zero-vanes-ZV1/checks.txt]
// Each case runs three fresh processes: the generated model in the CLI, the
// same model and identical commands in evolver-engine over protocol v1, and
// the independent hand seed in the CLI. child_process.spawn only, explicit
// exe/args/cwd/env, both pipes drained to files, 5400 s bound per process.
// Tolerances are frozen (plan Global Constraints); there are no retries.
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const net = require('node:net');
const crypto = require('node:crypto');
const {spawn, spawnSync} = require('node:child_process');
const zvAudit = require('./ZV-audit.cjs');

const arg = k => { const i = process.argv.indexOf(k); return i > 0 ? process.argv[i + 1] : undefined; };
const ROOT = path.resolve(__dirname, '../../..');
const EXE = path.resolve(arg('--exe') || 'build-native/bin/evolver.exe');
const ENGINE = path.resolve(arg('--engine') || path.join(path.dirname(EXE), 'evolver-engine.exe'));
const MODELS = path.resolve(arg('--models') || 'build-zero-vanes/emitted');
const OUT = path.resolve(arg('--out') || 'build-zero-vanes/cli');
const SUMMARY = path.resolve(arg('--summary') || 'planning/fluid/validation/ZV1.txt');
const CHECKS = arg('--checks') && path.resolve(arg('--checks'));
const ONLY = arg('--cases') ? arg('--cases').split(',') : null;
const LIMIT = 5400e3;
const SESSION = '0123456789abcdef0123456789abcdef';
const ENV = {...process.env, EVOLVERPATH: `${ROOT}/fe;${ROOT}/doc`};
const sha = data => crypto.createHash('sha256').update(data).digest('hex');
// Frozen before running: reference .5% relative energy and .01 RD liquid z;
// generated engine vs identical fresh CLI 1e-12 relative energy; V25c rows.
const TOL = {energy: 0.005, z: 0.01, replay: 1e-12, volume: 1e-7, edge: 10, area: 100, facets: 3000, sphere: 0.998};
// Accepted results (D-205): PT2-ring-phaseA-V25-results.md; the W4 .20 row is
// .sdd/tank/phaseA-v25c/rows.csv:36, file SHA-256 3c597ec3...5025b.
const CASES = [
  {name: 'W2-Bo0-f0.80', model: 'W2-Bo0.fe', hand: 'hand-seed-W2.fe', bond: 0, euler: 2, push: false,
   reference: {row: 'pre-push', energy: 5.58068, z: -0.0020, source: "user's pre-push comparison (ZV-plan-probe.md)"},
   generated: ['fluid_prepare(0.8)', 'fluid_relax(2000)', 'fluid_polish(1500)', 'fluid_sectorcheck()', 'fluid_audit_print()'],
   handCommands: ['start_label := seed_name', 'gomesh', 'setfill(0.80)', 'relax(2000)', 'polish(1500)', 'sectorcheck()']},
  {name: 'W2-Bo0.3-f0.80', model: 'generated-W2-Bo03.fe', hand: 'hand-seed-W2.fe', bond: 0.3, euler: 2, push: true,
   reference: {row: 'post-push', energy: 5.42001, z: -0.0289, source: 'V25c valid post-push, results table'},
   generated: ['fluid_prepare(0.8)', 'fluid_relax(2000)', 'fluid_polish(1500)', 'fluid_sectorcheck()', 'fluid_audit_print()'],
   generatedPush: ['fluid_pushrelax(1,0,0,0.1,30,1500)', 'fluid_polish(1500)', 'fluid_sectorcheck()', 'fluid_audit_print()'],
   handCommands: ['start_label := seed_name', 'gomesh', 'setfill(0.80)', 'rampbond(0.3)', 'relax(2000)', 'polish(1500)', 'sectorcheck()'],
   handPush: ['start_label := sprintf "%s-shake",seed_name', 'pushrelax(1,0,0,0.1,30,1500)', 'polish(1500)', 'sectorcheck()']},
  {name: 'W4-Bo0-f0.20', model: 'W4-Bo0-fill020.fe', hand: path.join(ROOT, 'fe/vanetank-zero-thickness.fe'), bond: 0, euler: 0, push: false,
   reference: {row: 'relaxed baseline', energy: 15.5895651197, z: -0.59341036073, facets: 3986,
     source: '.sdd/tank/phaseA-v25c/rows.csv:36 (W4-bo0-upfresh, valid); never the line 37 shake row'},
   generated: ['fluid_prepare(0.2)', 'fluid_relax(3000)', 'fluid_polish(3000)', 'fluid_relax(2000)', 'fluid_polish(1500)',
     'fluid_sectorcheck()', 'fluid_audit_print()'],
   handCommands: ['start_label := seed_name', 'gomesh', 'setfill(0.20)', 'relax(3000)', 'polish(3000)', 'relax(2000)',
     'polish(1500)', 'sectorcheck()']},
];
const printRow = (label, generated) => [
  `printf "ZV_${label}_E %.17g %.17g %.17g %d %.17g\\n",total_energy,body[1].volume,body[1].target,facet_count,total_area`,
  generated ? `printf "ZV_${label}_M %.17g %.17g %.17g %.17g\\n",moment_Gas_x.value,moment_Gas_y.value,moment_Gas_z.value,fluid_tank_volume`
            : `printf "ZV_${label}_M %.17g %.17g %.17g %.17g\\n",momx.value,momy.value,momz.value,VTANK`];
function commands(c, generated) {
  const base = generated ? c.generated : c.handCommands;
  let out = [...base, ...printRow('R1', generated)];
  if (c.push) out = out.concat(generated ? c.generatedPush : c.handPush, printRow('R2', generated));
  for (const line of out) if (Buffer.byteLength(line) > 190) throw Error(`command over 190 bytes: ${line}`);
  return out;
}

function receiptBase(label, exe, args, model) {
  return {label, exe, args, cwd: ROOT, evolverpath: ENV.EVOLVERPATH, modelSha: sha(fs.readFileSync(model)),
    start: new Date().toISOString(), pid: null, end: null, exit: null, signal: null, timeout: false};
}
function drain(child, label) {
  const out = fs.createWriteStream(path.join(OUT, `${label}.out`)), err = fs.createWriteStream(path.join(OUT, `${label}.err`));
  child.stdout.pipe(out); child.stderr.pipe(err);
  return Promise.all([new Promise(r => out.on('finish', r)), new Promise(r => err.on('finish', r))]);
}
function runCli(label, model, lines, extra) {
  const cmd = path.join(OUT, `${label}.cmd`);
  fs.writeFileSync(cmd, [...lines, ...extra, 'q', 'q', ''].join('\n'));
  const args = ['-p1', '-x', '-f', cmd, model];
  const r = {...receiptBase(label, EXE, args, model), commandSha: sha(fs.readFileSync(cmd))};
  return new Promise(resolve => {
    const child = spawn(EXE, args, {cwd: ROOT, env: ENV, stdio: ['ignore', 'pipe', 'pipe'], windowsHide: true});
    r.pid = child.pid;
    const done = drain(child, label);
    const timer = setTimeout(() => { r.timeout = true; child.kill(); }, LIMIT);
    child.on('error', e => { r.error = String(e); });
    child.on('close', async (code, signal) => {
      clearTimeout(timer); await done;
      Object.assign(r, {end: new Date().toISOString(), exit: code, signal});
      resolve(r);
    });
  });
}
// Protocol v1 frame: 'EVG1', u16 version 1, u8 kind (1 control, 2 binary), u8 flags 0, u32 length.
function frame(obj) {
  const body = Buffer.from(JSON.stringify(obj), 'utf8'), head = Buffer.alloc(12);
  head.write('EVG1', 0, 'ascii'); head.writeUInt16BE(1, 4); head.writeUInt8(1, 6); head.writeUInt8(0, 7); head.writeUInt32BE(body.length, 8);
  return Buffer.concat([head, body]);
}
function runEngine(label, model, lines) {
  const args0 = ['-p1', model];
  const r = {...receiptBase(label, ENGINE, ['--bridge', '<port>', SESSION, ...args0], model),
    commandSha: sha(lines.join('\n')), commandsFinished: 0};
  return new Promise(resolve => {
    let child = null, socket = null, done = null, settled = false, sequence = 0, generation = '0';
    let buffer = Buffer.alloc(0), waiting = null;
    const events = [];
    const timer = setTimeout(() => { r.timeout = true; finish('timeout'); }, LIMIT);
    const server = net.createServer(s => {
      socket = s; server.close();
      s.on('data', data => {
        buffer = Buffer.concat([buffer, data]);
        while (buffer.length >= 12) {
          if (buffer.toString('ascii', 0, 4) !== 'EVG1') return finish('bad frame magic');
          const length = buffer.readUInt32BE(8), kind = buffer.readUInt8(6);
          if (buffer.length < 12 + length) break;
          const body = buffer.subarray(12, 12 + length); buffer = buffer.subarray(12 + length);
          if (kind === 1) events.push(JSON.parse(body.toString('utf8')));
        }
        pump();
      });
      s.on('error', e => finish('socket ' + e));
      s.on('close', () => { if (waiting) finish('control EOF'); });
      converse().catch(e => finish(String(e.message || e)));
    });
    function pump() {
      while (waiting && events.length) {
        const e = events.shift();
        if (e.model_generation) generation = e.model_generation;
        if (e.message_type === 'protocol_error' || e.message_type === 'input_needed')
          return finish(`${e.message_type}: ${JSON.stringify(e.payload).slice(0, 200)}`);
        if (e.message_type === waiting.kind) { const w = waiting; waiting = null; w.resolve(e); }
      }
    }
    const until = kind => new Promise(resolve => { waiting = {kind, resolve}; pump(); });
    const send = (kind, payload, fields = {}) => socket.write(frame({protocol_version: 1, message_type: kind,
      session_id: SESSION, sequence: String(++sequence), payload, ...fields}));
    async function converse() {
      send('hello', {role: 'client', versions: [1]});
      if ((await until('command_finished')).payload.outcome !== 'ok') throw Error('model load not ok');
      for (let i = 0; i < lines.length; i++) {
        send('submit_input', {input_context: 'main', text: lines[i], chunk_index: '0', final: true},
          {request_id: String(i + 1), model_generation: generation});
        const f = await until('command_finished');
        if (f.payload.outcome !== 'ok') throw Error(`command not ok: ${lines[i]} (${f.payload.outcome})`);
        r.commandsFinished++;
      }
      send('shutdown', {}); await until('shutdown_ack');
      r.protocol = 'shutdown_ack';
    }
    function finish(why) {
      if (settled) return; settled = true;
      if (why) r.error = why;
      if (child && child.exitCode === null && why) child.kill();
    }
    server.listen(0, '127.0.0.1', () => {
      const args = ['--bridge', String(server.address().port), SESSION, ...args0];
      child = spawn(ENGINE, args, {cwd: ROOT, env: ENV, stdio: ['ignore', 'pipe', 'pipe'], windowsHide: true});
      r.pid = child.pid; done = drain(child, label);
      child.on('error', e => finish('spawn ' + e));
      child.on('close', async (code, signal) => {
        clearTimeout(timer); await done; settled = true; server.close();
        Object.assign(r, {end: new Date().toISOString(), exit: code, signal});
        resolve(r);
      });
    });
  });
}

// Prompts can precede printed text; echoed printf commands contain '%' and are ignored.
function parse(label, generated) {
  const text = fs.readFileSync(path.join(OUT, `${label}.out`), 'utf8');
  const rows = {}, audits = [];
  for (const raw of text.split(/\r?\n/)) {
    if (raw.includes('%')) continue;
    let m = raw.match(/ZV_(R\d)_([EM]) (.*)$/);
    if (m) { (rows[m[1]] ||= {})[m[2]] = m[3].trim().split(/\s+/).map(Number); continue; }
    m = raw.match(generated ? /(FLUID_SEAM_AUDIT,.*)$/ : /(AUDIT,.*)$/);
    if (m && (generated || !raw.includes('FLUID_SEAM_AUDIT'))) audits.push(m[1].split(','));
  }
  const out = [];
  for (const [key, row] of Object.entries(rows).sort()) {
    const a = audits[out.length];
    if (!row.E || row.E.length !== 5 || !row.M || row.M.length !== 4 || !a) { out.push({key, malformed: true}); continue; }
    const [energy, volume, target, facets, area] = row.E, [mx, my, mz, tank] = row.M;
    // Normalize the 19-field generated audit and the 21-field hand AUDIT.
    const audit = generated
      ? (a.length !== 19 ? null : {bad: +a[2], missing: +a[3], degenerate: +a[4], edgeRatio: +a[5], areaRatio: +a[6],
          volumeError: +a[7], iterations: +a[8], converged: +a[9], chi: +a[11], topologyFailed: +a[12], wall: +a[13], collapsed: +a[16]})
      : (a.length !== 21 ? null : {bad: +a[4], missing: +a[5], degenerate: +a[6], edgeRatio: +a[7], areaRatio: +a[8],
          volumeError: +a[9], iterations: +a[10], converged: +a[11], chi: +a[15], topologyFailed: +a[16], wall: +a[17], collapsed: +a[20]});
    const liquid = tank - volume;
    out.push({key, energy, volume, target, residual: volume - target, facets, area, audit, malformed: !audit,
      gas: [mx / volume, my / volume, mz / volume], liquid: [-mx / liquid, -my / liquid, -mz / liquid]});
  }
  return out;
}
function validity(row, c, meshTarget) {
  const f = [];
  if (row.malformed) return ['malformed row/audit'];
  const a = row.audit;
  if (a.bad || a.missing) f.push('constraint');
  if (a.degenerate) f.push('degenerate');
  if (a.chi !== c.euler || a.topologyFailed) f.push('topology');
  if (a.collapsed) f.push('collapsed crossing');
  if (a.wall) f.push('wall contact');
  if (a.converged !== 1) f.push('not converged');
  if (!(a.edgeRatio <= TOL.edge) || !(a.areaRatio <= TOL.area)) f.push('mesh quality');
  if (!(row.facets >= TOL.facets) || !(row.facets >= 0.75 * meshTarget)) f.push('mesh size');
  if (!(Math.abs(row.residual) / row.target <= TOL.volume) || !(a.volumeError <= TOL.volume)) f.push('volume');
  if (!(row.area >= TOL.sphere * Math.cbrt(36 * Math.PI * row.volume * row.volume))) f.push('area');
  if (c.bond > 0 && !(row.gas[1] > 0 && row.liquid[1] < 0)) f.push('buoyancy');
  return f;
}
// A hand dump already has the homework names and metadata: the auditor runs on it directly.
function auditHand(dump) {
  const run = spawnSync(process.execPath, [path.join(__dirname, 'PT2-ring-audit.cjs'), dump], {encoding: 'utf8', maxBuffer: 1 << 24});
  let result = null;
  try { result = JSON.parse(run.stdout)[0]; } catch (e) { /* reported as no result */ }
  return {originalSha: sha(fs.readFileSync(dump)), exit: run.status, result, mappingSha: '(hand names)'};
}
const g = (x, n = 12) => (Number.isFinite(x) ? Number(x.toPrecision(n)).toString() : String(x));

async function main() {
  fs.mkdirSync(OUT, {recursive: true});
  const manifest = JSON.parse(fs.readFileSync(path.join(MODELS, 'manifest.json'), 'utf8'));
  const byModel = Object.fromEntries(manifest.cases.map(m => [m.model, m]));
  const cases = CASES.filter(c => !ONLY || ONLY.includes(c.name));
  const jobs = [];
  for (const c of cases) {
    const model = path.join(MODELS, c.model), m = byModel[c.model];
    const handModel = path.isAbsolute(c.hand) ? c.hand : path.join(MODELS, c.hand);
    c.manifest = m;
    c.inputOk = !!m && sha(fs.readFileSync(model)) === m.sha256 && Number(m.requested_bond) === c.bond && m.euler === c.euler;
    const tag = c.name;
    const gen = commands(c, true), hand = commands(c, false);
    jobs.push(runCli(`${tag}-generated-cli`, model, gen, [`dump "${path.join(OUT, tag + '-generated.dmp').replace(/\\/g, '/')}"`]).then(r => (c.cli = r)));
    jobs.push(runEngine(`${tag}-generated-engine`, model, gen).then(r => (c.engine = r)));
    jobs.push(runCli(`${tag}-hand-cli`, handModel, hand, [`dump "${path.join(OUT, tag + '-hand.dmp').replace(/\\/g, '/')}"`]).then(r => (c.hand_ = r)));
  }
  await Promise.all(jobs);
  const lines = [], checks = [];
  let failed = false;
  const check = (ok, text) => { checks.push(`${ok ? 'PASS' : 'FAIL'} ${text}`); if (!ok) failed = true; };
  for (const c of cases) {
    const meshTarget = c.manifest ? c.manifest.mesh_target : NaN;
    for (const r of [c.cli, c.engine, c.hand_]) fs.writeFileSync(path.join(OUT, `${r.label}.receipt.json`), JSON.stringify(r, null, 2));
    check(c.inputOk, `${c.name} input matches manifest (sha256, Bond ${c.bond}, Euler ${c.euler})`);
    for (const r of [c.cli, c.engine, c.hand_])
      check(r.exit === 0 && !r.timeout && !r.error && r.signal === null,
        `${r.label} exit ${r.exit} signal ${r.signal} timeout ${r.timeout}${r.error ? ' ' + r.error : ''}, ${((Date.parse(r.end) - Date.parse(r.start)) / 1000).toFixed(1)} s, pid ${r.pid}`);
    const gen = parse(c.cli.label, true), eng = parse(c.engine.label, true), hand = parse(c.hand_.label, false);
    const expected = c.push ? 2 : 1;
    check(gen.length === expected && eng.length === expected && hand.length === expected && ![...gen, ...eng, ...hand].some(r => r.malformed),
      `${c.name} rows present: generated CLI ${gen.length}, engine ${eng.length}, hand ${hand.length} of ${expected}`);
    for (let i = 0; i < Math.min(gen.length, eng.length); i++) {
      const rel = Math.abs(gen[i].energy - eng[i].energy) / Math.abs(eng[i].energy);
      check(rel <= TOL.replay, `${c.name} ${gen[i].key} engine vs fresh CLI relative energy ${rel.toExponential(3)} <= 1e-12; volume diff ${(gen[i].volume - eng[i].volume).toExponential(3)}`);
    }
    const final = gen[expected - 1], handFinal = hand[expected - 1];
    for (const [who, rows] of [['generated', gen], ['hand', hand]])
      for (const row of rows) {
        if (row.malformed) continue;
        const f = validity(row, c, meshTarget);
        const label = `${c.name} ${who} ${row.key}${c.push ? (row.key === 'R1' ? ' relaxed' : ' post-push') : ''}`;
        const required = who === 'generated' && row === final;
        const text = `${label}: E ${g(row.energy)} V ${g(row.volume)} target ${g(row.target)} residual ${row.residual.toExponential(3)} ` +
          `zl ${g(row.liquid[2], 8)} yl ${g(row.liquid[1], 6)} facets ${row.facets} chi ${row.audit.chi} edge ${g(row.audit.edgeRatio, 6)} ` +
          `area ${g(row.audit.areaRatio, 6)} conv ${row.audit.converged} it ${row.audit.iterations} bad/missing ${row.audit.bad}/${row.audit.missing} ` +
          `wall ${row.audit.wall} collapsed ${row.audit.collapsed}; V25c ${f.length ? 'INVALID ' + f.join('+') : 'valid'}`;
        if (required) check(!f.length, text); else checks.push(`INFO ${text}`);
      }
    if (final && !final.malformed) {
      const de = Math.abs(final.energy - c.reference.energy) / c.reference.energy, dz = Math.abs(final.liquid[2] - c.reference.z);
      check(de <= TOL.energy && dz <= TOL.z, `${c.name} generated ${c.reference.row} vs reference E ${c.reference.energy} (rel ${de.toExponential(3)} <= .005), z ${c.reference.z} (abs ${dz.toExponential(3)} <= .01)`);
      if (c.reference.facets) checks.push(`INFO ${c.name} reference facets ${c.reference.facets}, generated ${final.facets}`);
    }
    if (handFinal && !handFinal.malformed) {
      const de = Math.abs(handFinal.energy - c.reference.energy) / c.reference.energy, dz = Math.abs(handFinal.liquid[2] - c.reference.z);
      checks.push(`INFO ${c.name} hand fresh ${c.reference.row} vs reference: rel E ${de.toExponential(3)}, abs z ${dz.toExponential(3)}`);
    }
    for (const [who, euler, file] of [['generated', c.euler, `${c.name}-generated.dmp`], ['hand', c.euler, `${c.name}-hand.dmp`]]) {
      const dump = path.join(OUT, file);
      if (!fs.existsSync(dump)) { check(false, `${c.name} ${who} dump missing`); continue; }
      let r;
      try {
        r = who === 'generated' ? zvAudit.audit(dump, euler, path.join(OUT, 'audit')) : auditHand(dump);
      } catch (e) { check(false, `${c.name} ${who} audit refused: ${e.message}`); continue; }
      const x = r.result;
      const text = `${c.name} ${who} dump audit (dump ${r.originalSha.slice(0, 16)}${r.copySha ? ', copy ' + r.copySha.slice(0, 16) : ''}, map ${String(r.mappingSha).slice(0, 16)}): ` +
        (x ? `V/E/F ${x.vertices}/${x.edges}/${x.facets} Euler ${x.euler}/${x.expectedEuler} topology ${x.topologyPass} quality ${x.qualityPass} ` +
          `branch ${x.branchPass} edge ${g(x.edgeRatio, 6)} area ${g(x.areaRatio, 6)} wall ${x.wall} collapsed ${x.collapsed}` : `no result, exit ${r.exit}`);
      const pass = !!x && x.topologyPass && x.qualityPass && x.branchPass;
      if (who === 'generated') check(pass, text); else checks.push(`INFO ${text}`);
    }
  }
  const status = failed ? 'FAIL' : 'PASS';
  lines.push('ZV1 fresh CLI/engine numerical gate (Task 9). Generated by planning/fluid/validation/ZV-cli.cjs.',
    `Date ${new Date().toISOString()}. RESULT ${status}. Runner sha256 ${sha(fs.readFileSync(__filename))}.`,
    `CLI ${path.relative(ROOT, EXE)} sha256 ${sha(fs.readFileSync(EXE))}; engine ${path.relative(ROOT, ENGINE)} sha256 ${sha(fs.readFileSync(ENGINE))}.`,
    `Models ${path.relative(ROOT, MODELS)}/manifest.json sha256 ${sha(fs.readFileSync(path.join(MODELS, 'manifest.json')))}; auditor PT2-ring-audit.cjs sha256 ${sha(fs.readFileSync(path.join(__dirname, 'PT2-ring-audit.cjs')))}; ZV-audit mapping ${zvAudit.mappingSha}.`,
    'Frozen tolerances: reference .005 relative E, .01 RD absolute liquid z; generated engine vs identical fresh CLI 1e-12 relative E;',
    'V25c rows: constraints 0, degenerate 0, edge ratio <=10, area ratio <=100, volume <=1e-7, converged, chi, wall 0, collapsed 0,',
    'facets >=3000 and >=.75 meshTarget, area >=.998 free sphere, buoyancy sign at Bo>0. Required: every process, row presence,',
    'replay, generated final row validity, reference agreement and generated dump audit. INFO lines are reported, not gated.',
    'Reference provenance: W2 Bo0 .80 pre-push E 5.58068 z -.0020 (ZV-plan-probe.md); W2 Bo.3 .80 post-push E 5.42001 z -.0289',
    '(PT2-ring-phaseA-V25-results.md); W4 Bo0 .20 relaxed E 15.5895651197 z -.59341036073 facets 3986 chi 0 from',
    '.sdd/tank/phaseA-v25c/rows.csv:36 (file sha256 3c597ec3c3533705d379b6883b1ae1be9db09fec20e48d79c9e13efde0b5025b, frozen by',
    'the accepted results); its line-37 shake row is invalid and never substituted. Low-fill post-push stays unresolved history.',
    '', ...checks, '', `RESULT ${status}`);
  fs.mkdirSync(path.dirname(SUMMARY), {recursive: true});
  fs.writeFileSync(SUMMARY, lines.join('\n') + '\n');
  if (CHECKS) { fs.mkdirSync(path.dirname(CHECKS), {recursive: true}); fs.writeFileSync(CHECKS, [...checks, `RESULT ${status}`].join('\n') + '\n'); }
  console.log(`RESULT ${status}: ${checks.filter(l => l.startsWith('FAIL')).length} FAIL of ${checks.filter(l => !l.startsWith('INFO')).length}`);
  if (failed) process.exitCode = 1;
}
// --selftest: the runner's own transport on the unrelaxed generated W2 model (no
// solve, no summary): identical short commands through engine and CLI.
async function selftest() {
  fs.mkdirSync(OUT, {recursive: true});
  const c = {...CASES[0], generated: ['fluid_sectorcheck()', 'fluid_audit_print()']};
  const lines = commands(c, true), model = path.join(MODELS, c.model);
  const [cli, engine] = await Promise.all([runCli('selftest-cli', model, lines, []), runEngine('selftest-engine', model, lines)]);
  const a = parse('selftest-cli', true), b = parse('selftest-engine', true);
  console.log(JSON.stringify({cli: [cli.exit, cli.error], engine: [engine.exit, engine.error, engine.commandsFinished, engine.protocol],
    rows: [a.length, b.length], energy: [a[0] && a[0].energy, b[0] && b[0].energy], audit: [a[0] && a[0].audit, b[0] && b[0].audit]}));
}
(process.argv.includes('--selftest') ? selftest() : main()).catch(e => { console.error(e.stack || String(e)); process.exitCode = 2; });
