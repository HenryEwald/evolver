"""Check models with a metric: measures, gravity, refused metrics and threads.

py -3 scripts/metric-check.py <evolver> [--repeat N] [--no-races]

  measure   total length or area, the stored ones of edges and facets, and the metric methods equal general integrals of
            the same metric, for every order, tension and declaration; also after moving the surface without recalc
  default   models whose default quantity gives no measure (conformal, Klein, Wulff), or has modulus 0
  gravity   a metric changes nothing in the force of gravity
  refused   a metric that is not positive definite is an error, a degenerate element is not
  races     1, 2 and 8 threads print the same digits in many passes, while other copies of the engine load the processor
Exit code 0: all pass. About a minute.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
import itertools
import math
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

TOL = 1e-11
# Metric components g11 g12 g22 g33, all functions of the position
A, H, B, C = '(1+x^2)', '(0.2*x*y)', '(1+0.5*y^2)', '(1.5+0.3*x)'
CONFORMAL = '(1+x^2+0.5*y)'
FILM = '1 0 0 1\n2 1 0 1\n3 0 1 1.2\n4 1.1 0.9 0.8\nedges\n1 1 2{e}\n2 2 3\n3 3 1\n4 2 4\n5 4 3\nfaces\n1 1 2 3{f}\n2 4 5 -2{f}\n'
STRING = '1 0 0\n2 1 0.2\n3 1.3 1\nedges\n1 1 2{e}\n2 2 3{e}\n'
MOVE = 'foreach vertex vv do { vv.x := vv.x + 0.05*sin(3*vv.y+1); vv.y := vv.y + 0.04*cos(2*vv.x); }'


def metric_text(kind, dim):
    if kind == 'conformal':
        return f'conformal_metric {CONFORMAL}\n'
    rows = [[A, H], [H, B]] if dim == 2 else [[A, H, '0'], [H, B, '0'], ['0', '0', C]]
    return 'metric\n' + ''.join(' '.join(r) + '\n' for r in rows)


def edge_integrand(kind, dim):
    t = [f'x{dim + i + 1}' for i in range(dim)]
    if kind == 'conformal':
        return f'sqrt({CONFORMAL}*({"+".join(f"{x}^2" for x in t)}))'
    return f'sqrt({A}*{t[0]}^2+2*{H}*{t[0]}*{t[1]}+{B}*{t[1]}^2{f"+{C}*{t[2]}^2" if dim == 3 else ""})'


def facet_integrand(kind):  # the normal n gives the area form sqrt(n adj(g) n)
    if kind == 'conformal':
        return f'{CONFORMAL}*sqrt(x4^2+x5^2+x6^2)'
    return f'sqrt({B}*{C}*x4^2-2*{H}*{C}*x4*x5+{A}*{C}*x5^2+({A}*{B}-{H}^2)*x6^2)'


class Failure(Exception):
    pass


class Engine:
    def __init__(self, exe, folder):
        self.exe, self.folder, self.count = exe, folder, itertools.count()

    def run(self, text, commands, threads=1, error=None, timeout=120):
        """Numbers printed after @, or with error: this error must come."""
        f = self.folder/f'm{next(self.count)}.fe'
        f.write_text(text, encoding='ascii')
        done = subprocess.run([self.exe, f'-p{threads}', f.name], input='\n'.join([*commands, 'q', 'q', '']), text=True, cwd=self.folder,
                              env=dict(os.environ, EVOLVER_THREAD_LIMIT='0'), capture_output=True, timeout=timeout, errors='replace')
        out = done.stdout + done.stderr
        found = re.findall(r'ERROR:? *(\d+)', out)
        if error:
            if error not in found:
                raise Failure(f'no ERROR {error}, but {found or "no error"}')
        elif found or 'rror:' in out or done.returncode:
            raise Failure(f'errors {found}, exit code {done.returncode}')
        return [[float(x) for x in line.split()] for line in re.findall(r'@([^\n]*)', out)]


def same(what, got, want, scale=None):
    if len(got) != len(want) or not want:
        raise Failure(f'{what}: {len(got)} numbers, not {len(want)}')
    for g, w in zip(got, want):
        if not abs(g - w) <= TOL*max(abs(w), scale or 0, 1e-300):
            raise Failure(f'{what}: {g!r}, not {w!r}')


def show(*names):
    return f'printf "@{" %.17g"*len(names)}\\n", {", ".join(names)}'


def measure(e, dim, kind, order, tension, extra):
    el = 'edge' if dim == 2 else 'facet'
    head = ('string\n' if dim == 2 else '') + f'space_dimension {dim}\n' + metric_text(kind, dim)
    ref = (f'quantity ref info_only method edge_general_integral global\nscalar_integrand: {edge_integrand(kind, dim)}\n' if dim == 2 else
           f'quantity ref info_only method facet_general_integral global\nscalar_integrand: {facet_integrand(kind)}\n')
    lengths = f'quantity lens info_only method edge_general_integral global\nscalar_integrand: {edge_integrand(kind, dim)}\n'
    names = ['ref', 'lens']
    if kind == 'general':   # the metric methods, once and a second time
        lengths += 'quantity mel info_only modulus 2 method metric_edge_length global\n'
        names.append('mel')
        if extra:
            lengths += f'quantity twice energy modulus 2 method metric_{"edge_length" if dim == 2 else "facet_area"} global\n'
    t = f' tension {tension}'
    text = head + ref + lengths + 'vertices\n' + (STRING if dim == 2 else FILM).format(e=t if dim == 2 else '', f=t)
    reads = [show('total_energy', 'total_area', f'sum({el},{"length" if dim == 2 else "area"})', 'sum(edge,length)', *(f'{n}.value' for n in names))]
    commands = ['metric_conversion off', 'r', *([order] if order else []), 'convert_to_quantities', MOVE, 'recalc', *reads, MOVE,
                show(f'sum({el},{"length" if dim == 2 else "area"})', 'sum(edge,length)'), 'recalc', *reads]
    first, stale, last = e.run(text, commands)
    for at, r in (('first', first), ('moved', last)):
        energy, total, stored, edges, ref_value, lens = r[:6]
        same(f'{at} total', [total], [ref_value])
        same(f'{at} stored', [stored], [ref_value])
        same(f'{at} edges', [edges], [lens])
        factor = tension + (2 if extra and kind == 'general' else 0)
        same(f'{at} energy', [energy], [factor*ref_value])
        if kind == 'general':
            same(f'{at} metric_edge_length', [r[6]], [2*lens])
    same('read without recalc', stale, [last[2], last[3]])


def default(e, head, dim, want, lengths, commands=()):
    """want, lengths: total measure and sum of edge lengths of one element with corners 0, (0.5,0), (0,0.5)"""
    body = '1 0 0\n2 0.5 0\nedges\n1 1 2 tension 3\n' if dim == 2 else '1 0 0 0\n2 0.5 0 0\n3 0 0.5 0\nedges\n1 1 2\n2 2 3\n3 3 1\nfaces\n1 1 2 3 tension 3\n'
    text = ('string\n' if dim == 2 else '') + f'space_dimension {dim}\n' + head + 'vertices\n' + body
    got = e.run(text, ['convert_to_quantities', *commands, 'recalc', 'recalc', show('total_area', 'edge[1].length', *(['facet[1].area'] if dim == 3 else []))])[0]
    same('total, stored', got, [want, lengths, *([want] if dim == 3 else [])])


def gravity(e, head, order, convert):
    def forces(metric, g):
        text = f'gravity_constant {g}\n{metric}vertices\n' + '1 0.1 0 0.2\n2 0.4 0.1 0.3\n3 0 0.5 0.1\nedges\n1 1 2\n2 2 3\n3 3 1\nfaces\n1 1 2 3\nbodies\n1 1 density 1.5\n'
        out = e.run(text, ['metric_conversion off', *([order] if order else []), *(['convert_to_quantities'] if convert else []), 'recalc', show('total_energy'), 'm 0; g',
                           'foreach vertex vv do printf "@ %.17g %.17g %.17g\\n", __force[1], __force[2], __force[3]'])
        return [x for line in out for x in line]
    parts = [[a - b for a, b in zip(forces(m, 1), forces(m, 0))] for m in (head, '')]
    if max(map(abs, parts[1])) < 1e-3:
        raise Failure('no gravity')
    same('gravity', *parts, scale=1)


def refused(e, dim, metric, convert, error):
    body = '1 0 0\n2 0.5 0.7\nedges\n1 1 2\n' if dim == 2 else '1 0 0 0\n2 0.5 0 0\n3 0 0.5 0\nedges\n1 1 2\n2 2 3\n3 3 1\nfaces\n1 1 2 3\n'
    text = ('string\n' if dim == 2 else '') + f'space_dimension {dim}\nparameter pp = 1\n' + metric + 'vertices\n' + body
    e.run(text, [*(['convert_to_quantities'] if convert else []), 'pp := -1', 'recalc'], error=error)


def degenerate(e, convert):
    text = 'metric 1 0 0 0 1 0 0 0 1\nvertices\n1 0 0 0\n2 1 0 0\n3 2 0 0\nedges\n1 1 2\n2 2 3\n3 3 1\nfaces\n1 1 2 3\n'
    same('area', e.run(text, [*(['convert_to_quantities'] if convert else []), 'recalc', show('total_area')])[0], [0.0])


def simplex_edges(e):
    text = ('space_dimension 4\nsurface_dimension 3\nsimplex_representation\nmetric\n1 0 0 0\n0 1 0 0\n0 0 1 0\n0 0 0 1\n'
            'quantity lens info_only method metric_edge_length global\nvertices\n1 0 0 0 0\n2 1 0 0 0\n3 0 1 0 0\n4 0 0 1 0\nfacets\n1 1 2 3 4\n')
    e.run(text, ['recalc'], error='5909')


def race_model(dim, kind):
    if dim == 3:
        return metric_text(kind, 3) + 'vertices\n' + FILM.format(e='', f=''), ['r', 'r', 'r', 'r', 'r']
    return 'string\nspace_dimension 2\n' + metric_text(kind, 2) + 'vertices\n' + STRING.format(e=''), ['r']*9


def race(e, dim, kind, threads, repeat, hessian=3):
    """Different lines printed by all passes with this number of threads"""
    text, refine = race_model(dim, kind)
    printed = show('total_energy', 'total_area')
    sums = 'printf "@ %.17g %.17g\\n", sum(vertex,__force[1]^2+__force[2]^2), sum(vertex,abs(__force[1]))'
    commands = ['metric_conversion off', *refine, 'convert_to_quantities', MOVE, 'm 0', f'for ( nn := 0 ; nn < {repeat} ; nn++ ) {{ recalc; {printed}; }}',
                f'for ( nn := 0 ; nn < {repeat//2} ; nn++ ) {{ g; {sums}; }}',
                f'for ( nn := 0 ; nn < {hessian} ; nn++ ) {{ hessian_seek; }}', 'recalc', printed]
    out = e.run(text, commands, threads, timeout=600)
    if len(out) != repeat + repeat//2 + 1:
        raise Failure(f'{len(out)} lines')
    return out


def races(e, repeat):
    """All runs at the same time: 1, 2 and 8 threads compete for the processor."""
    cases = [(3, 'general'), (3, 'conformal'), (2, 'general')]
    with ThreadPoolExecutor(9) as pool:
        runs = {(c, p): pool.submit(race, e, *c, p, repeat) for c in cases for p in (1, 2, 8)}
    for c in cases:
        base = runs[c, 1].result()
        for p in (2, 8):
            bad = sum(a != b for a, b in zip(runs[c, p].result(), base))
            yield f'races {c} -p{p}', f'{bad} of {len(base)} passes differ from -p1' if bad else None


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('evolver')
    parser.add_argument('--repeat', type=int, default=800)
    parser.add_argument('--no-races', action='store_true')
    o = parser.parse_args()
    half = 0.5*0.5/2
    hyper = 0.5493061443340548457  # atanh(1/2)
    hyper_area = math.pi/2 - 2*math.atan(math.sqrt(0.75))  # pi minus the three angles
    cases = [(measure, c) for c in itertools.product((2, 3), ('conformal', 'general'), (None, 'quadratic', 'lagrange 3'), (1, 3), (False, True))]
    cases += [(default, c) for c in (('conformal_metric 4\n', 2, 1.0, 1.0), ('conformal_metric 4\n', 3, 4*half, 1.0), ('klein_metric\n', 2, hyper, hyper), ('klein_metric\n', 3, hyper_area, hyper),
              ('wulff "lens"\n', 3, half, 0.5), ('', 2, 0.5, 0.5), ('', 3, half, 0.5),
              *[('metric 4 0 0 0 4 0 0 0 4\n', 3, 4*half, 1.0, x) for x in ((), ('default_area.modulus := 0',))],
              ('', 3, half, 0.5, ('default_area.modulus := 0',)), ('', 2, 0.5, 0.5, ('default_length.modulus := 0',)),
              ('klein_metric\n', 2, hyper, hyper, ('default_length.modulus := 0',)), ('conformal_metric 4\n', 3, 4*half, 1.0, ('default_area.modulus := 0',)))]
    identity = 'metric 1 0 0 0 1 0 0 0 1\n'
    cases += [(gravity, (m, order, convert)) for m in ('conformal_metric 1\n', 'conformal_metric 1+x^2+z\n', identity, 'klein_metric\n')
              for order, convert in ((None, False), (None, True), ('quadratic', True)) if not (order and 'klein' in m)]
    cases += [(refused, (*m, convert, '2170')) for convert in (False, True) for m in (
        (3, 'metric 1 0 0 0 pp 0 0 0 1\n'), (3, 'metric pp 0 0 0 pp 0 0 0 1\n'), (3, 'metric 1 1-pp 0 1-pp 1 0 0 0 1\n'))]
    cases += [(refused, (2, 'metric 1 0 0 pp\n', False, '2170')), (refused, (3, 'conformal_metric pp\n', False, '2170'))]
    cases += [(degenerate, (c,)) for c in (False, True)] + [(simplex_edges, ())]
    bad = 0
    with tempfile.TemporaryDirectory(prefix='evmetric') as folder:
        e = Engine(str(Path(o.evolver).resolve(strict=True)), Path(folder))

        def one(case):
            try:
                case[0](e, *case[1])
            except (Failure, IndexError, ValueError, subprocess.TimeoutExpired) as failure:
                return f'{type(failure).__name__}: {failure}'
        with ThreadPoolExecutor(8) as pool:
            results = [(f'{f.__name__} {a}', r) for (f, a), r in zip(cases, pool.map(one, cases))]
        if not o.no_races:
            results += races(e, o.repeat)
    for name, failure in results:
        if failure:
            bad += 1
            print('X ', name, '\n     ', failure)
    print(f'{len(results)} cases, {bad} fail')
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
