"""Check that dumps are complete, safely replaced and reload exactly.

py -3 scripts/dump-check.py <evolver CLI> [--objects <evolver.dir> --cc <gcc>]

--objects is the CMake object directory of the same CLI build. With it, the
check links a second CLI containing scripts/dump-fault.c and makes writes, the
flush, the sync, the close and the rename fail.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import math
import os
from pathlib import Path
import random
import re
import shutil
import struct
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
arg = argparse.ArgumentParser()
arg.add_argument('evolver')
arg.add_argument('--objects')
arg.add_argument('--cc', default='gcc')
arg = arg.parse_args()
exe = str(Path(arg.evolver).resolve())
env = dict(os.environ, EVOLVERPATH=os.pathsep.join([str(root/'fe'), str(root/'doc')]))
env.pop('DUMP_FAULT', None)
work = Path(tempfile.mkdtemp(prefix='evdump'))
results = []


def check(ok, name, detail=''):
    results.append(bool(ok))
    print(('ok   ' if ok else 'FAIL ') + name + ('' if ok else ': ' + str(detail)[-400:]), flush=True)


def run(model, commands, cwd, program=exe, options=(), **extra):
    p = subprocess.run([program, '-p1', *options, str(model)], input=commands + '\nq\nq\n', text=True,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, cwd=cwd, env=dict(env, **extra), timeout=120, errors='replace')
    return p.returncode, p.stdout


def folder(name):
    path = work/name
    path.mkdir()
    return path


def leftovers(path):
    return [f.name for f in path.iterdir() if re.fullmatch(r'ev[0-9a-f]{5}\.tmp', f.name)]


# ---- exact reload -----------------------------------------------------------
def doubles(count):
    rng = random.Random(216217219)
    one = [1.0, math.nextafter(1, 2), math.nextafter(1, 0), 0.1, 0.1 + 0.2, 1/3, 1e-7, 1.5e-300, 2.5e200,
           123456789.12345679, 2147483649.0, 9007199254740993.0, 1e22, 5e-324]
    while len(one) < count:
        x = struct.unpack('d', rng.randbytes(8))[0]
        if math.isfinite(x) and 1e-30 < abs(x) < 1e30:
            one.append(x)
    return one


SHOW = r'printf "@%s=%%.17g\n",%s;'


def values(text):
    return {k: float(v) for k, v in re.findall(r'@([\w.\[\]]+)=(-?[\d.]+(?:e[-+]\d+)?)\b', text)}


def exact():
    d = folder('exact')
    x = doubles(120)
    names = {'num%d' % i: v for i, v in enumerate(x)}
    points = {i + 1: (x[i], x[i + 40], -x[i + 80]) for i in range(40)}
    lines = ['parameter %s = %r' % p for p in names.items()]
    lines += ['define vertex attribute va real', 'define vertex attribute vb real[2]', 'define arr real[2] = {%r,%r}' % (x[1], x[4]),
              'optimizing_parameter opt = %r pscale = %r' % (x[1], x[4]),
              'boundary 1 parameters 1', 'x1: p1', 'x2: p1 * %r' % x[1], 'x3: 0',
              'constraint 1', 'formula: z = %r' % x[4], 'quantity quan info_only modulus %r method edge_length global' % x[4],
              'string', 'space_dimension 3', 'gravity_constant %r' % x[1]]
    # the declarations that select the model come first
    lines = lines[-3:] + lines[:-3]
    lines.append('vertices')
    lines += ['%d %r %r %r fixed va %r vb {%r,%r}' % (i, *p, p[0], p[1], p[2]) for i, p in points.items()]
    lines += ['41 %r boundary 1 fixed' % x[1], '42 %r boundary 1 fixed' % x[0]]
    lines += ['edges'] + ['%d %d %d' % (i, i, i + 1) for i in range(1, 40)] + ['40 41 42 density %r' % x[4]]
    lines += ['read', 'function real same() { return %r - 1; }' % x[1]]
    (d/'m.fe').write_text('\n'.join(lines) + '\n')
    wanted = dict(names)
    show = '\n'.join(SHOW % (n, n) for n in names) + '\n'
    for i, p in points.items():
        for c, v in zip(('x', 'y', 'z', 'va', 'vb[1]', 'vb[2]'), (*p, *p)):
            wanted['%d.%s' % (i, c)] = v
            show += SHOW % ('%d.%s' % (i, c), 'vertex[%d].%s' % (i, c))
        show += '\n'
    extra = {'bp1': ('vertex[41].p1', x[1]), 'bp2': ('vertex[42].p1', x[0]), 'density': ('edge[40].density', x[4]),
             'arr1': ('arr[1]', x[1]), 'arr2': ('arr[2]', x[4]), 'opt': ('opt', x[1]), 'pscale': ('opt.pscale', x[4]),
             'modulus': ('quan.modulus', x[4]), 'grav': ('gravity_constant', x[1]), 'const': ('same()', x[1] - 1)}
    for k, (e, v) in extra.items():
        wanted[k] = v
        show += SHOW % (k, e) + '\n'
    script = show + '\ndump "a.dmp"'
    code, out = run('m.fe', script, d)
    first = values(out)
    wrong = {k: (v, first.get(k)) for k, v in wanted.items() if first.get(k) != v}
    check(not wrong, 'the model holds the written numbers (%d)' % len(wanted), str(wrong)[:150] + ' '.join(re.findall('.*ERROR.*\n.*\n.*', out)[:2]))
    code, out = run('a.dmp', show + '\ndump "b.dmp"', d)
    again = values(out)
    wrong = {k: (v, again.get(k)) for k, v in first.items() if again.get(k) != v}
    check(first and not wrong, 'every number reloads exactly (%d differ)' % len(wrong), str(wrong)[:380])
    if (d/'b.dmp').exists():
        a, b = ((d/n).read_text().split('\n', 3)[3] for n in ('a.dmp', 'b.dmp'))
        check(a == b, 'a dump of the reloaded dump has the same text')
    else:
        check(False, 'a dump of the reloaded dump has the same text', out)


SAMPLES = {'cube.fe': 'r; g 5; r; g 5', 'mound.fe': 'r; g 5', 'quad.fe': 'g 3', 'twointor.fe': 'g 5', 'cat.fe': 'r; g 5',
           'knotty.fe': 'g 2', 'simplex3.fe': 'g 2', 'tankex.fe': 'g 2', 'phelanc.fe': 'g 3', 'ringblob.fe': 'g 5'}


def sample(name):
    d = folder(name[:-3])
    show = ('\nforeach vertex vv do { for ( ii := 1 ; ii <= space_dimension ; ii += 1 ) '
            'printf "@%d.%d=%.17g\\n",vv.id,ii,vv.x[ii]; }\n')
    c1, out1 = run(root/'fe'/name, SAMPLES[name] + '\ndump "%s/s.dmp"' % d.as_posix() + show, d, options=['-i'])
    c2, out2 = run('s.dmp', show, d, options=['-i'])
    a, b = values(out1), values(out2)
    worst = max((abs(a[k] - b.get(k, math.inf)) for k in a), default=math.inf)
    differ = sum(a[k] != b.get(k) for k in a)
    check(a and a.keys() == b.keys() and not differ, '%s: %d coordinates reload exactly' % (name, len(a)),
          '%d differ, worst %.3g %s' % (differ, worst, out2[-200:] if not b else ''))


# ---- names ------------------------------------------------------------------
def names():
    d = folder('n')
    cube = (root/'fe'/'cube.fe').read_text()
    top = 190 if os.name == 'nt' else 240
    for length in (94, 95, 96, 100, 150, top):
        name = 'n' * (length - 3) + '.fe'
        (d/name).write_text(cube)
        for how, command in (('dump', 'dump'), ('d', 'd\n')):
            code, out = run(name, command, d)
            made = [f for f in d.iterdir() if f.name != name]
            check([f.name for f in made] == [name + '.dmp'] and 'bodies' in made[0].read_text(),
                  'default name from %d characters (%s)' % (length, how), [f.name for f in made])
            for f in made:
                f.unlink()
        (d/name).unlink()
    if os.name != 'nt':
        deep = d.joinpath(*['s' * 200] * 4)
        deep.mkdir(parents=True)
        name = os.path.relpath(deep/'cube.fe', d)
        (deep/'cube.fe').write_text(cube)
        run(name, 'dump', d)
        check((deep/'cube.fe.dmp').exists(), 'default name from %d characters with folders' % len(name))


# ---- replacing --------------------------------------------------------------
def replace():
    d = folder('r')
    cube = root/'fe'/'cube.fe'
    old = d/'t.dmp'

    def reset():
        old.write_text('old complete file\n')
    reset()
    code, out = run(cube, 'dump "t.dmp"', d, options=['-x'])
    check(code == 0 and old.read_text().startswith('// t.dmp: Dump of structure.') and not leftovers(d),
          'a dump replaces an existing file', out)
    code, out = run(cube, 'dump "none/t.dmp"\nprint 5+6', d)
    check('Cannot open file none/t.dmp' in out and '11' in out, 'a missing folder is reported', out)
    (d/'dir').mkdir()
    code, out = run(cube, 'dump "dir"\nprint 5+6', d)
    check('Cannot open file dir' in out, 'a folder as target is reported', out)
    code, out = run(cube, 'dump "%s"\nprint 5+6' % os.devnull, d, options=['-x'])
    check(code == 0 and '11' in out and not leftovers(d), 'the null device accepts a dump', out)
    reset()
    old.chmod(0o444)
    if os.name == 'nt' or os.geteuid():
        code, out = run(cube, 'dump "t.dmp"', d)
        check('Cannot open file t.dmp' in out and old.read_text() == 'old complete file\n' and not leftovers(d),
              'a read-only file is kept', out)
    old.chmod(0o644)
    if os.name == 'nt':
        with open(old):  # Python shares reading and writing, but not replacing
            code, out = run(cube, 'dump "t.dmp"\nprint 5+6', d)
        check('Cannot replace dump file t.dmp' in out and '11' in out and not leftovers(d)
              and old.read_text() == 'old complete file\n', 'a file open elsewhere is kept', out)
    else:
        os.symlink('t.dmp', d/'link.dmp')
        old.chmod(0o640)
        run(cube, 'dump "link.dmp"', d)
        check((d/'link.dmp').is_symlink() and 'bodies' in old.read_text() and old.stat().st_mode & 0o777 == 0o640,
              'a link and the permissions are kept')
        if os.path.exists('/dev/full'):
            code, out = run(cube, 'dump "/dev/full"\nprint 5+6', d)
            check('Error writing dump file /dev/full' in out and '11' in out, 'a full device is reported', out)
        reset()
        limited = d/'limited.sh'
        limited.write_text('#!/bin/bash\ntrap "" XFSZ\nulimit -f 1\nexec "%s" "$@"\n' % exe)
        limited.chmod(0o755)
        code, out = run(cube, 'dump "t.dmp"', d, program=str(limited))
        check('Error writing dump file t.dmp' in out and old.read_text() == 'old complete file\n'
              and not leftovers(d), 'a real file size limit keeps the old file', out)


def faults():
    objects = Path(arg.objects).resolve()
    program = work/('faulty.exe' if os.name == 'nt' else 'faulty')
    libs = ['-lpsapi'] if os.name == 'nt' else ['-lm', '-lpthread']
    wraps = ['fputs', 'fwrite', 'fflush', 'fclose'] + (['__imp__commit', '__imp_MoveFileExW'] if os.name == 'nt' else ['fsync', 'rename'])
    suffix = '*.obj' if os.name == 'nt' else '*.o'
    listing = work/'objects.rsp'
    listing.write_text('\n'.join('"%s"' % f.as_posix() for f in objects.glob(suffix)))
    p = subprocess.run([arg.cc, '-O1', '-fno-lto', str(root/'scripts'/'dump-fault.c'), '@' + str(listing), '-o', str(program),
                        *('-Wl,--wrap=' + w for w in wraps), *libs], capture_output=True, text=True, cwd=work)
    if p.returncode:
        check(False, 'the fault build links', p.stderr)
        return

    def one(kind):
        d = folder('f' + kind.replace(':', ''))
        old = d/'t.dmp'
        old.write_text('old complete file\n')
        code, out = run(root/'fe'/'cube.fe', 'dump "t.dmp"\nprint 5+6', d, str(program), DUMP_FAULT=kind)
        message = 'Cannot replace dump file' if kind == 'rename' else 'Error writing dump file'
        check(message in out, 'fault %s: reported' % kind, out)
        check(old.read_text() == 'old complete file\n', 'fault %s: the old file is unchanged' % kind, old.read_text()[:80])
        check('11' in out.split(message)[-1] and not leftovers(d), 'fault %s: the session goes on, no stray file' % kind,
              out[-300:] + str(leftovers(d)))
        old.unlink()
        code, out = run(root/'fe'/'cube.fe', 'dump "t.dmp"', d, str(program), ['-x'], DUMP_FAULT=kind)
        check(code != 0 and not old.exists() and not leftovers(d), 'fault %s: -x fails and leaves no partial file' % kind,
              (code, os.listdir(d)))
        # the fault happens once: a retry in the same session succeeds
        code, out = run(root/'fe'/'cube.fe', 'dump "t.dmp"\ndump "t.dmp"', d, str(program), DUMP_FAULT=kind)
        check(old.exists() and 'bodies' in old.read_text(), 'fault %s: a second dump succeeds' % kind, out[-300:])
    list(pool2.map(one, ['write:1', 'write:3', 'write:20', 'block:1', 'block:3', 'block:4', 'flush:1', 'flush:5',
                         *(['flush:9'] if os.name == 'nt' else []), 'sync', 'close', 'rename']))


try:
    with ThreadPoolExecutor(6) as pool, ThreadPoolExecutor(4) as pool2:
        jobs = [pool.submit(f) for f in [exact, names, replace] + ([faults] if arg.objects else [])]
        jobs += [pool.submit(sample, s) for s in SAMPLES if (root/'fe'/s).exists()]
        for j in jobs:
            j.result()
finally:
    shutil.rmtree(work, ignore_errors=True)
print('%d checks, %d failed%s' % (len(results), results.count(False), '' if arg.objects else '; faults not run (no --objects)'))
sys.exit(not results or False in results)
