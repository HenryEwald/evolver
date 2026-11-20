"""Check Task 9's actual slot seed mesh against a closed-form CC-4 oracle.

The fluidshape unit suite exports --mesh when EVOLVER_FLUIDSHAPE_FIXTURE is
set. No equilibrium solve is performed. Raw models/transcripts stay in --output.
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


def cross(a, b):
    return a[0] * b[1] - a[1] * b[0]


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1]


def chord_content(a, b, half_length):
    """Integral of F.dx at z=1, split at the fixture's flat/cap joins.

    On a circular cap put q=a-centre+t*d. Then
    F.dx=-cross(q,d)/3 * (1 + centre.q/(q.q)) dt. The remaining
    rational primitive is a logarithm plus an arctangent. No field
    evaluator, numerical quadrature or engine result enters this oracle.
    """
    middle = (a[0] + b[0]) / 2
    if abs(middle) <= half_length:
        return -cross(a, b) / 3
    centre = (math.copysign(half_length, middle), 0)
    q = (a[0] - centre[0], a[1])
    d = (b[0] - a[0], b[1] - a[1])
    aa, bb, cc = dot(d, d), 2 * dot(q, d), dot(q, q)
    mm, nn = dot(centre, d), dot(centre, q)
    discriminant = math.sqrt(4 * aa * cc - bb * bb)
    reciprocal = 2 / discriminant * (
        math.atan((2 * aa + bb) / discriminant) - math.atan(bb / discriminant))
    integral = (mm / (2 * aa) * math.log((aa + bb + cc) / cc)
                + (nn - mm * bb / (2 * aa)) * reciprocal)
    return -cross(q, d) / 3 * (1 + integral)


def oracle(mesh):
    vertices, loops = mesh['vertices'], mesh['loops']
    require(len(loops) == 2, 'expected two contact loops')
    bottom, top = ([vertices[i] for i in loop] for loop in loops)
    height = top[0][2] - bottom[0][2]
    require(height > 0, 'expected bottom CCW and top CW contact loops')
    area, content = 0, 0
    for a, b in zip(bottom, bottom[1:] + bottom[:1]):
        area += cross(a, b) / 2
        content += chord_content(a, b, mesh['half_length'])
    return height * (area / 3 - content), height * area


def datafile(mesh, spike):
    """Keep the Task2 header/fields; use the actual production mesh topology."""
    vertices, triangles, loops = mesh['vertices'], mesh['triangles'], mesh['loops']
    height = vertices[loops[1][0]][2] - vertices[loops[0][0]][2]
    text = spike.datafile('stadium', count=len(loops[0]))
    header = text.split('\nvertices\n', 1)[0]
    header = header.replace('parameter ell = 1', 'parameter ell = ' + format(height, '.17g'))
    header = header.replace('constraint 1\n', 'constraint 1 convex\n')
    header += '\nGAP_CONSTANT 1\n\nvertices\n'
    contacts = {i for loop in loops for i in loop}
    for i, point in enumerate(vertices):
        header += str(i + 1) + ' ' + ' '.join(format(x, '.17g') for x in point)
        header += (' constraint 1' if i in contacts else '') + '\n'
    edges, ids, constrained = [], {}, set()

    def edge(a, b):
        key = tuple(sorted((a, b)))
        if key not in ids:
            ids[key] = len(edges) + 1
            edges.append((a, b))
        index = ids[key]
        return index if edges[index - 1] == (a, b) else -index

    for loop in loops:
        for a, b in zip(loop, loop[1:] + loop[:1]):
            constrained.add(abs(edge(a, b)))
    faces = [[edge(t[i], t[(i + 1) % 3]) for i in range(3)] for t in triangles]
    text = header + '\nedges\n'
    for i, (a, b) in enumerate(edges, 1):
        text += f'{i} {a+1} {b+1}' + (' constraint 1' if i in constrained else '') + '\n'
    text += '\nfaces\n'
    for i, face in enumerate(faces, 1):
        text += f'{i} ' + ' '.join(map(str, face)) + '\n'
    text += '\nbodies\n1 ' + ' '.join(str(i + 1) for i in range(len(faces))) + ' density 0\n'
    return text + '\nread\nrecalc;\nprintf "CC_SEED %.17g %.17g\\n",total_energy,body[1].volume;\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--mesh', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    root = Path(__file__).resolve().parents[1]
    parser.add_argument('--cli', type=Path, default=root / 'build-native/bin/evolver.exe')
    args = parser.parse_args()
    mesh = json.loads(args.mesh.read_text(encoding='utf-8'))
    radius = math.pi / (1 + math.pi)
    require(abs(mesh['radius'] - radius) <= 1e-12
            and abs(mesh['half_length'] - radius / 2) <= 1e-12,
            'this independent fixture oracle is for the AR1.5/perimeter2pi slot')
    reference, polygon = oracle(mesh)
    require(math.isfinite(reference) and reference > 0, 'invalid closed-form reference')
    sys.dont_write_bytecode = True
    spec = importlib.util.spec_from_file_location('channel_spike', root / 'scripts/channel-spike.py')
    spike = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(spike)
    args.output.mkdir(parents=True, exist_ok=True)
    model = args.output / 'seed.fe'
    model.write_text(datafile(mesh, spike), encoding='utf-8', newline='\n')
    env = dict(os.environ, EVOLVERPATH=str(root / 'fe') + os.pathsep + str(root / 'doc'))
    runs = []
    for number in (1, 2):
        run = subprocess.run([str(args.cli.resolve()), '-x', str(model.resolve())],
                             input='q\nq\n', text=True, capture_output=True, env=env,
                             timeout=60, creationflags=subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0)
        transcript = run.stdout + run.stderr
        (args.output / f'run-{number}.txt').write_text(transcript, encoding='utf-8')
        require(run.returncode == 0 and not re.search(r'\bERROR\b', transcript),
                f'CLI {number} failed: exit{run.returncode}; see transcript')
        match = re.search(r'CC_SEED\s+([-+\deE.]+)\s+([-+\deE.]+)', transcript)
        require(match is not None, f'CLI {number} seed report missing')
        energy, volume = map(float, match.groups())
        require(math.isfinite(energy) and math.isfinite(volume), 'nonfinite engine result')
        runs.append({'energy': energy, 'volume': volume})
    errors = [abs(run['volume'] - reference) / reference for run in runs]
    replay = abs(runs[0]['energy'] - runs[1]['energy']) / max(abs(runs[0]['energy']), abs(runs[1]['energy']), 1e-300)
    seed_error = abs(mesh['seed_volume'] - reference) / reference
    target_errors = [abs(v - mesh['target_volume']) / mesh['target_volume']
                     for v in [mesh['seed_volume']] + [run['volume'] for run in runs]]
    summary = {'reference_volume': reference, 'polygon_volume': polygon,
               'seed_volume': mesh['seed_volume'], 'contact_samples': len(mesh['loops'][0]),
               'runs': runs, 'reference_errors': errors, 'seed_reference_error': seed_error,
               'target_errors': target_errors, 'relative_replay_error': replay,
               'tolerances': {'reference': 1e-9, 'target': 1e-3, 'replay': 1e-12},
               'model_sha256': hashlib.sha256(model.read_bytes()).hexdigest()}
    (args.output / 'summary.json').write_text(json.dumps(summary, indent=2) + '\n', encoding='utf-8')
    require(max(errors + [seed_error]) <= 1e-9, 'CC-4 chord-content reference gate failed')
    require(max(target_errors) <= 1e-3, 'requested seed volume gate failed')
    require(replay <= 1e-12, 'fresh CLI replay gate failed')
    print(json.dumps(summary))


if __name__ == '__main__':
    main()
