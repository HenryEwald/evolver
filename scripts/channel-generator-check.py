"""Check Task 10's exported production datafiles in two fresh native CLIs.

Generate inputs with CC_PRISM_EMIT_DIR and the generatorPrism unit suite.
The load gate compares a circular plug with its smooth geometric reference,
and slot content with the independent Task 9 closed-form chord oracle.
"""
import argparse
import hashlib
import importlib.util
import json
import math
import os
from pathlib import Path
import re
import subprocess
import sys


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def slot_reference(text, oracle):
    vertices, edges = {}, []
    section = ''
    for line in text.splitlines():
        if line in ('vertices', 'edges', 'faces', 'bodies', 'read'):
            section = line
            continue
        tokens = line.split()
        if not tokens or not tokens[0].isdigit():
            continue
        if section == 'vertices':
            vertices[int(tokens[0])] = tuple(map(float, tokens[1:4]))
        if section == 'edges' and re.search(r'\bconstraint 1\b', line):
            edges.append(tuple(map(int, tokens[1:3])))
    low = min(v[2] for v in vertices.values())
    high = max(v[2] for v in vertices.values())
    next_vertex = {a: b for a, b in edges
                   if abs(vertices[a][2] - low) < 1e-12 and abs(vertices[b][2] - low) < 1e-12}
    require(len(next_vertex) >= 24, 'missing bottom contact loop')
    start = min(next_vertex)
    loop, current = [], start
    while current not in loop:
        loop.append(current)
        current = next_vertex[current]
    require(current == start and len(loop) == len(next_vertex), 'invalid oriented contact loop')
    radius = math.pi / (1 + math.pi)
    area, content = 0., 0.
    for a, b in zip(loop, loop[1:] + loop[:1]):
        va, vb = vertices[a][:2], vertices[b][:2]
        area += (va[0] * vb[1] - va[1] * vb[0]) / 2
        content += oracle.chord_content(va, vb, radius / 2)
    require(area > 0, 'bottom contact orientation must be CCW')
    return (high - low) * (area / 3 - content), len(loop)


def main():
    root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--fixtures', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--cli', type=Path, default=root / 'build-native/bin/evolver.exe')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    sys.dont_write_bytecode = True
    spec = importlib.util.spec_from_file_location('seed_oracle', root / 'scripts/channel-seed-check.py')
    oracle = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(oracle)
    env = dict(os.environ, EVOLVERPATH=str(root / 'fe') + os.pathsep + str(root / 'doc'))
    summary = {'tolerances': {'smooth_energy': 1e-3, 'target_volume': 1e-3,
                              'slot_content': 1e-9, 'replay_energy': 1e-12}, 'cases': {}}
    for name in ('slot', 'slot-gap0', 'slot-evolve', 'circle'):
        model = (args.fixtures / (name + '.fe')).resolve()
        text = model.read_text(encoding='utf-8')
        expected, samples = slot_reference(text, oracle) if name != 'circle' else (None, None)
        runs = []
        for number in (1, 2):
            run = subprocess.run([str(args.cli.resolve()), '-x', str(model)],
                                 input='recalc\nprintf "CC_GENERATOR %.17g %.17g\\n",total_energy,body[1].volume\nq\nq\n',
                                 text=True, capture_output=True, env=env, timeout=90,
                                 creationflags=subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0)
            transcript = run.stdout + run.stderr
            (args.output / f'{name}-{number}.txt').write_text(transcript, encoding='utf-8')
            require(run.returncode == 0 and not re.search(r'\bERROR\b', transcript),
                    f'{name} CLI {number} failed: exit{run.returncode}; see transcript')
            match = re.search(r'CC_GENERATOR\s+([-+\deE.]+)\s+([-+\deE.]+)', transcript)
            require(match is not None, f'{name}: missing authoritative result')
            energy, volume = map(float, match.groups())
            require(math.isfinite(energy) and math.isfinite(volume), 'nonfinite result')
            require(abs(volume - 2) / 2 <= 1e-3, f'{name}: target-volume gate failed')
            if expected is not None:
                require(abs(volume - expected) / expected <= 1e-9, f'{name}: slot content gate failed')
            runs.append({'energy': energy, 'volume': volume})
        replay = abs(runs[0]['energy'] - runs[1]['energy']) / max(abs(runs[0]['energy']), 1e-300)
        require(replay <= 1e-12, f'{name}: fresh CLI replay failed')
        if name == 'circle':
            # R=1, V=2, theta=60: two disks minus cos(theta)*2*pi*R*ell.
            tension = re.search(r'^parameter tension_Water = ([-+\deE.]+)', text, re.M)
            require(tension is not None, 'missing generated model tension')
            smooth_energy = float(tension[1]) * (2 * math.pi - 2)
            require(abs(runs[0]['energy'] - smooth_energy) / smooth_energy <= 1e-3,
                    'circle: smooth known-energy gate failed')
        else:
            smooth_energy = None
        summary['cases'][name] = {'runs': runs, 'reference_volume': expected,
                                 'smooth_energy': smooth_energy, 'contact_samples': samples,
                                 'replay_error': replay, 'sha256': hashlib.sha256(model.read_bytes()).hexdigest()}
    (args.output / 'summary.json').write_text(json.dumps(summary, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(summary))


if __name__ == '__main__':
    main()
