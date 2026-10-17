// Run from the repository root. Raw output stays local; fixed 900s budget.
// Usage: node planning/fluid/validation/PT2-ring-run.cjs label command model
const fs = require('node:fs');
const cp = require('node:child_process');
const path = require('node:path');
const [label, command, model] = process.argv.slice(2);
if (!/^[a-zA-Z0-9.-]+$/.test(label || '') || !command || !model)
  throw Error('Supply a filename-safe label, command file and model');
const dir = '.sdd/tank/phaseA-v18';
fs.mkdirSync(dir, {recursive:true});
if (fs.existsSync(`${dir}/${label}.json`)) throw Error('Choose a new label; keep earlier histories');
const out = fs.openSync(`${dir}/${label}.log`, 'w');
const err = fs.openSync(`${dir}/${label}.err`, 'w');
const start = Date.now();
const child = cp.spawn(path.resolve('build-native/bin/evolver.exe'),
  ['-x', '-f', command, model], {cwd:process.cwd(), windowsHide:true,
    env:{...process.env,EVOLVERPATH:`${path.resolve('fe')};${path.resolve('doc')}`},
    stdio:['ignore',out,err]});
let timeout = false;
const timer = setTimeout(()=>{timeout=true;child.kill();},900000);
child.on('error', e=>{clearTimeout(timer);throw e;});
child.on('exit', (code,signal)=>{
  clearTimeout(timer);fs.closeSync(out);fs.closeSync(err);
  const log=fs.readFileSync(`${dir}/${label}.log`,'utf8');
  const errors=fs.readFileSync(`${dir}/${label}.err`,'utf8');
  const warnings={};
  for(const m of (log+errors).matchAll(/(?:WARNING|ERROR)\s+(\d+)/g))
    warnings[m[1]]=(warnings[m[1]]||0)+1;
  const summary={label,code,signal,timeout,seconds:(Date.now()-start)/1000,warnings,
    zeroAreaLines:(log+errors).split(/\r?\n/).filter(x=>/zero area/i.test(x)).length,
    results:log.split(/\r?\n/).filter(x=>/^(AUDIT,|COUNTS,|MAINT,|0\.\d{3},)/.test(x))};
  fs.writeFileSync(`${dir}/${label}.json`,JSON.stringify(summary,null,2)+'\n');
  process.stdout.write(JSON.stringify(summary,null,2)+'\n');
  if (timeout || code!==0) process.exitCode=1;
});
