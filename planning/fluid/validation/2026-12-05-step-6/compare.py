#!/usr/bin/env python3
"""Compare two generated datafiles on the identical mesh (plan step 6, R3).

Runs bin/evolver -p1 on each file with the same command sequence:
  A: recalc                      (seed mesh)
  B: g 20                        (timed, the audit section 3 probe)
  C: r; g 10                     (timed, one refinement)
and prints, at each stage, every named quantity, total_energy, and each body's
volume, target and pressure at %.17g, then the per-stage CPU time.
Quantities present in only one file are reported separately: they must be 0
in the other file's model (dropped zero terms).

  python3 compare.py general.fe special.fe [label]
"""
import re, subprocess, sys, os

def quantities(path):
    return [m.group(1) for l in open(path) for m in [re.match(r'quantity (\S+) ', l)] if m]

def bodies(path):
    text = open(path).read()
    m = re.search(r'^bodies\s*$(.*?)^(?:read|\Z)', text, re.S | re.M)
    if not m: return []
    return [l.split()[0] for l in m.group(1).split('\n') if re.match(r'\s*\d+\s', l)]

def script(qs, bs):
    s = []
    def dump(stage):
        s.append('printf "S %s E %%.17g\\n", total_energy' % stage)
        for q in qs:
            s.append('printf "S %s Q %s %%.17g\\n", %s.value' % (stage, q, q))
        for b in bs:
            s.append('printf "S %s B %s %%.17g %%.17g %%.17g\\n", body[%s].volume, body[%s].target, body[%s].pressure' % (stage, b, b, b, b))
        s.append('printf "S %s F %%d\\n", facet_count' % stage)
    s.append('recalc'); dump('A')
    s.append('t0 := clock; g 20; printf "S B T %.6f\\n", clock-t0'); dump('B')
    s.append('t0 := clock; r; g 10; printf "S C T %.6f\\n", clock-t0'); dump('C')
    s += ['q', 'q']
    return '\n'.join(s) + '\n'

def run(path, cmd):
    env = dict(os.environ, EVOLVERPATH=os.getcwd() + '/fe:' + os.getcwd() + '/doc')
    p = subprocess.run(['bin/evolver', '-p1', path], input=cmd, capture_output=True, text=True, env=env, timeout=3600)
    out = {}
    for l in p.stdout.split('\n'):
        l = l.replace('Enter command: ', '')
        if l.startswith('S '):
            parts = l.split()
            key = tuple(parts[1:-1]) if parts[2] != 'B' else tuple(parts[1:4])
            out[key] = parts[-1] if parts[2] != 'B' else parts[4:]
    if not out:
        sys.exit('no output from %s:\n%s\n%s' % (path, p.stdout[-2000:], p.stderr[-2000:]))
    return out

def rel(a, b):
    a, b = float(a), float(b)
    return abs(a - b) / max(abs(a), abs(b), 1e-300) if a != b else 0.0

def main():
    g, s = sys.argv[1], sys.argv[2]
    label = sys.argv[3] if len(sys.argv) > 3 else os.path.basename(g)
    qg, qs = quantities(g), quantities(s)
    common = [q for q in qg if q in qs]
    bs = bodies(g)
    rg, rs = run(g, script(qg, bs)), run(s, script(qs, bs))
    print('== %s  (%s vs %s)' % (label, g, s))
    for stage in 'ABC':
        worst = 0.0
        e1, e2 = rg[(stage, 'E')], rs[(stage, 'E')]
        print('%s total_energy %s %s rel %.3g' % (stage, e1, e2, rel(e1, e2)))
        for q in common:
            a, b = rg[(stage, 'Q', q)], rs[(stage, 'Q', q)]
            r = rel(a, b); worst = max(worst, r if abs(float(a)) > 1e-14 or abs(float(b)) > 1e-14 else 0)
            if r > 1e-13 and max(abs(float(a)), abs(float(b))) > 1e-14:
                print('%s   Q %s %s %s rel %.3g' % (stage, q, a, b, r))
        for q in qg:
            if q not in qs: print('%s   only-general Q %s %s' % (stage, q, rg[(stage, 'Q', q)]))
        for q in qs:
            if q not in qg: print('%s   only-special Q %s %s' % (stage, q, rs[(stage, 'Q', q)]))
        for b in bs:
            vg, vs = rg[(stage, 'B', b)], rs[(stage, 'B', b)]
            print('%s   body %s V %s/%s rel %.3g  resid %.3g/%.3g  P %s/%s rel %.3g' % (stage, b, vg[0], vs[0], rel(vg[0], vs[0]),
                  float(vg[0]) - float(vg[1]), float(vs[0]) - float(vs[1]), vg[2], vs[2], rel(vg[2], vs[2])))
        print('%s   worst common quantity rel %.3g  facets %s/%s' % (stage, worst, rg[(stage, 'F')], rs[(stage, 'F')]))
        if stage != 'A':
            tg, ts = float(rg[(stage, 'T')]), float(rs[(stage, 'T')])
            print('%s   time %.3f s / %.3f s  speedup %.2fx' % (stage, tg, ts, tg / ts if ts > 0 else float('nan')))

main()
