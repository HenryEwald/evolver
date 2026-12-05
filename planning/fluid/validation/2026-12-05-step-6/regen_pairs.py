#!/usr/bin/env python3
"""Regenerate step-6 comparison pairs with the scratch regen suite (plan step 6, R3).

For each case it writes <out>/<case>-spec.fe (the design as given: fixed
fields, specialized by the C++ generator) and <out>/<case>-gen.fe (the same
design plus an unused runtime parameter r3_live, which keeps the D-144 general
form). The mesh does not depend on parameters, so the two files share it.
Run from the scratch tree root; UNIT is the evolver-gui-unit binary built with
../mesh-audit/regen_driver.cpp.

  python3 regen_pairs.py UNIT OUTDIR [case ...]
"""
import json, os, subprocess, sys, uuid

TILT = {'x': '0.3', 'y': '0.2', 'z': '-0.93'}
CASES = {f'{t}': (f'gui/fluid/templates/{n}.fe', {}) for t, n in [
    ('01', '01-sessile-drop'), ('02', '02-pendant-drop'), ('03', '03-inclined-drop'), ('04', '04-sphere-drop'),
    ('05', '05-plate-bridge'), ('06', '06-rod-bridge'), ('07', '07-sphere-bridge'), ('08', '08-solder-column'),
    ('09', '09-tank-ring'), ('10', '10-two-layer'), ('11', '11-bubble-in-drop'), ('12', '12-double-bubble'),
    ('13', '13-spline-tank')]}
# 16 and 17 declare th at run time; fix it to exercise the zero-Bond prism drop.
CASES['16'] = ('gui/fluid/templates/16-flattened-tube.fe', {'fix_th': True})
CASES['17'] = ('gui/fluid/templates/17-elliptic-tube.fe', {'fix_th': True})
# Axis-aligned off -z and general directions.
CASES['05x'] = ('gui/fluid/templates/05-plate-bridge.fe', {'gravity': {'direction': {'x': '1', 'y': '0', 'z': '0'}}})
CASES['01t'] = ('gui/fluid/templates/01-sessile-drop.fe', {'gravity': {'direction': TILT}})
CASES['03t'] = ('gui/fluid/templates/03-inclined-drop.fe', {'gravity': {'direction': TILT}})
CASES['06t'] = ('gui/fluid/templates/06-rod-bridge.fe', {'gravity': {'direction': TILT}})
CASES['09t'] = ('gui/fluid/templates/09-tank-ring.fe', {'gravity': {'direction': TILT}})
CASES['10t'] = ('gui/fluid/templates/10-two-layer.fe', {'gravity': {'direction': TILT}})
CASES['13t'] = ('gui/fluid/templates/13-spline-tank.fe', {'gravity': {'direction': TILT}})

def design(path):
    s = open(path).read()
    return json.loads(s[s.index('/* evolver-design 1') + len('/* evolver-design 1'):s.rindex('*/')])

def regen(unit, src, out, patch):
    env = dict(os.environ, REGEN_IN=src, REGEN_OUT=out, REGEN_PATCH=json.dumps(patch), QT_QPA_PLATFORM='offscreen')
    p = subprocess.run([unit, 'regen'], env=env, capture_output=True, text=True)
    if 'FAIL' in p.stdout or not os.path.exists(out):
        sys.exit('regen failed %s:\n%s' % (out, p.stdout[-3000:]))

def main():
    unit, outdir = sys.argv[1], sys.argv[2]
    os.makedirs(outdir, exist_ok=True)
    for case in (sys.argv[3:] or CASES):
        src, extra = CASES[case]
        params = design(src).get('parameters', [])
        if extra.get('fix_th'):
            params = [dict(p, runtime=False) if p['name'] == 'th' else p for p in params]
        patch = {k: v for k, v in extra.items() if k != 'fix_th'}
        regen(unit, src, f'{outdir}/{case}-spec.fe', dict(patch, parameters=params))
        live = params + [{'id': str(uuid.uuid4()), 'name': 'r3_live', 'expression': '1', 'runtime': True}]
        regen(unit, src, f'{outdir}/{case}-gen.fe', dict(patch, parameters=live))
        print('regenerated', case)

main()
