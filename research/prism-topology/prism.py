"""Liquid in a square prism: mesh state, checks and relaxation with Surface Evolver.

A state holds the free surface only. Walls: 0 is the base z = 0; 1 to 4 are x = 1, y = 1, x = -1,
y = -1. Free triangles are ordered so that their normal leaves the liquid. A contact edge is a
boundary edge of the free surface and carries its wall. `wet` lists the wetted parts of the
prism's own edges as (a, b, wall, other): a to b runs along the boundary of `wall`, b to a along
that of `other`. Together these close the liquid boundary.
"""
from collections import Counter, defaultdict
import hashlib
import json
from math import cos, pi
import re
import subprocess

import numpy as np

NORMAL = np.array([[0, 0, -1], [1, 0, 0], [0, 1, 0], [-1, 0, 0], [0, -1, 0]], float)   # out of the liquid
OFFSET = np.array([0, 1, 1, 1, 1], float)
CORNERS = {(1, 2): (1, 1), (2, 3): (-1, 1), (3, 4): (-1, -1), (4, 1): (1, -1)}


class Refused(Exception):
    """A check failed or a choice was not unique: the caller keeps the saved state."""


class State:
    def __init__(self, xyz, walls, tris, contact, wet, volume, theta):
        self.xyz = {int(k): np.array(v, float) for k, v in xyz.items()}
        self.walls = {int(k): frozenset(v) for k, v in walls.items()}
        self.tris = [tuple(t) for t in tris]
        self.contact = dict(contact)          # (a, b) along the wetted wall area -> wall
        self.wet = [tuple(w) for w in wet]
        self.volume, self.theta = float(volume), theta     # target volume, degrees

    def text(self):
        return json.dumps(dict(
            xyz={k: list(map(float, v)) for k, v in sorted(self.xyz.items())},
            walls={k: sorted(v) for k, v in sorted(self.walls.items())}, tris=self.tris,
            contact=[[a, b, w] for (a, b), w in sorted(self.contact.items())], wet=self.wet,
            volume=self.volume, theta=self.theta))

    @staticmethod
    def load(text):
        d = json.loads(text)
        d["contact"] = {(a, b): w for a, b, w in d["contact"]}
        return State(**d)

    def copy(self):
        return State.load(self.text())

    def digest(self):
        return hashlib.sha256(self.text().encode()).hexdigest()

    def new(self, xyz, walls):
        key = max(self.xyz) + 1
        self.xyz[key], self.walls[key] = np.array(xyz, float), frozenset(walls)
        return key

    def normal(self, tri):
        a, b, c = (self.xyz[v] for v in tri)
        return np.cross(b - a, c - a) / 2

    def boundary(self):
        """Directed edges round the wetted area of each wall."""
        out = defaultdict(list)
        for edge, wall in self.contact.items():
            out[wall].append(edge)
        for a, b, wall, other in self.wet:
            out[wall].append((a, b))
            out[other].append((b, a))
        return out

    def wetted(self):
        """Signed wetted area of each wall."""
        return {w: sum(NORMAL[w] @ np.cross(self.xyz[a], self.xyz[b]) for a, b in edges) / 2
                for w, edges in self.boundary().items()}

    def measured(self):
        """Volume between the free surface and the plane of the base."""
        return sum(self.normal(t)[2] * sum(self.xyz[v][2] for v in t) / 3 for t in self.tris)

    def energy(self):
        return sum(np.linalg.norm(self.normal(t)) for t in self.tris) - cos(self.theta * pi / 180) * sum(
            self.wetted().values())

    def loops(self):
        """Contact loops as lists of (a, b, wall). A vertex passed twice is refused."""
        after = {}
        for (a, b), wall in self.contact.items():
            if a in after:
                raise Refused(f"contact line branches at vertex {a}")
            after[a] = (b, wall)
        loops = []
        while after:
            start = v = min(after)
            loop = []
            while True:
                if v not in after:
                    raise Refused(f"contact line is open at vertex {v}")
                b, wall = after.pop(v)
                loop.append((v, b, wall))
                v = b
                if v == start:
                    break
            loops.append(loop)
        return loops

    def area_on_base(self, loop):
        return sum(np.cross(self.xyz[a], self.xyz[b])[2] for a, b, _ in loop) / -2


def neck(s):
    """Shortest distance between a base-only contact vertex and a wall-only one."""
    ends = {v for e in s.contact for v in e}
    low = [s.xyz[v] for v in ends if s.walls[v] == {0}]
    high = [s.xyz[v] for v in ends if s.walls[v] and 0 not in s.walls[v]]
    return min((float(np.linalg.norm(p - q)) for p in low for q in high), default=float("inf"))


def touching(s):
    """Number of vertices that rest on a wall without belonging to its contact line."""
    return sum(any(g > -1e-9 and w not in s.walls[v] for w, g in enumerate(NORMAL @ p - OFFSET))
               for v, p in s.xyz.items())


def verify(s, loops=None, euler=None, volume_tol=None):
    """Independent test of a state; returns its numbers or raises Refused."""
    used = {v for t in s.tris for v in t} | {v for w in s.wet for v in w[:2]}
    if used != set(s.xyz):
        raise Refused("unused or missing vertices")
    for t in s.tris:
        if len(set(t)) < 3 or np.linalg.norm(s.normal(t)) < 1e-14:
            raise Refused(f"degenerate triangle {t}")
    # Close the liquid: each wetted wall area becomes a fan about a point of that wall.
    closed, apex, xyz = list(s.tris), {}, dict(s.xyz)
    for wall, edges in s.boundary().items():
        key = -1 - wall
        xyz[key] = NORMAL[wall] * OFFSET[wall]
        closed += [(key, a, b) for a, b in edges]
    directed = Counter((t[i], t[(i + 1) % 3]) for t in closed for i in range(3))
    bad = [e for e, n in directed.items() if n != 1 or directed.get((e[1], e[0])) != 1]
    if bad:
        raise Refused(f"{len(bad)} unmatched directed edges, for example {bad[0]}")
    for (a, b), wall in s.contact.items():
        if wall not in s.walls[a] & s.walls[b]:
            raise Refused(f"contact edge {a},{b} is not on wall {wall}")
    # One liquid component, by joining triangles across edges.
    root = list(range(len(closed)))

    def find(i):
        while root[i] != i:
            root[i] = root[root[i]]
            i = root[i]
        return i
    owner = {(t[i], t[(i + 1) % 3]): n for n, t in enumerate(closed) for i in range(3)}
    for (a, b), n in owner.items():
        root[find(n)] = find(owner[b, a])
    parts = len({find(i) for i in range(len(closed))})
    if parts != 1:
        raise Refused(f"{parts} liquid components")
    # Euler number: the free surface, plus 1 for each piece of wetted wall, less 1 for each hole in one.
    edges = {frozenset(e) for e in owner if min(e) >= 0}
    chi = len(s.xyz) - len(edges) + len(s.tris)
    for wall, rim in s.boundary().items():
        step = dict(rim)
        if len(step) != len(rim):
            raise Refused(f"the wetted area of wall {wall} touches itself")
        while step:
            first = a = next(iter(step))
            area = 0.0
            while a in step:
                b = step.pop(a)
                area += NORMAL[wall] @ np.cross(s.xyz[a], s.xyz[b]) / 2
                a = b
            if a != first:
                raise Refused(f"open boundary on wall {wall}")
            chi += 1 if area > 0 else -1
    if euler is not None and chi != euler:
        raise Refused(f"Euler number {chi}, expected {euler}")
    found = s.loops()
    if loops is not None and len(found) != loops:
        raise Refused(f"{len(found)} contact loops, expected {loops}")
    for v, p in s.xyz.items():
        gap = NORMAL @ p - OFFSET
        if gap.max() > 1e-6:
            raise Refused(f"vertex {v} is {gap.max():.2g} beyond wall {gap.argmax()}")
        if any(abs(gap[w]) > 1e-9 for w in s.walls[v]):
            raise Refused(f"vertex {v} is off its wall")
    wet = s.wetted()
    if min(wet.values(), default=1) <= 0:
        raise Refused(f"wetted areas {wet}")
    shift = np.array([0.3, -0.2, 5.0])
    second = sum(np.dot(xyz[a] - shift, np.cross(xyz[b] - shift, xyz[c] - shift)) for a, b, c in closed) / 6
    volume = s.measured()
    if volume <= 0 or abs(second - volume) > 1e-9:
        raise Refused(f"volumes {volume} and {second}")
    if volume_tol is not None and abs(volume / s.volume - 1) > volume_tol:
        raise Refused(f"volume {volume}, target {s.volume}")
    return dict(volume=volume, second=second, energy=s.energy(), loops=len(found), euler=chi,
                facets=len(s.tris), wetted=wet, touching=touching(s))


def pool(h, theta, height):
    """Flat pool of the given height on the whole base."""
    n = round(2 / h)
    xyz, walls = {}, {}
    for i in range(n + 1):
        for j in range(n + 1):
            k = i * (n + 1) + j + 1
            xyz[k] = (2 * i / n - 1, 2 * j / n - 1, height)
            walls[k] = [w for w, on in ((1, i == n), (2, j == n), (3, i == 0), (4, j == 0)) if on]
    tris = []
    for i in range(n):
        for j in range(n):
            a = i * (n + 1) + j + 1
            b, c, d = a + n + 1, a + n + 2, a + 1
            tris += [(a, b, c), (a, c, d)] if (i + j) % 2 else [(a, b, d), (b, c, d)]
    have = {(t[i], t[(i + 1) % 3]) for t in tris for i in range(3)}
    contact = {}
    for a, b in have:
        if (b, a) not in have:
            wall, = set(walls[a]) & set(walls[b])
            contact[b, a] = wall
    s = State(xyz, walls, tris, contact, [], 4.0 * height, theta)
    foot = {}
    for pair, (x, y) in CORNERS.items():
        top = next(k for k, w in s.walls.items() if set(pair) <= w)
        foot[pair] = s.new((x, y, 0), (0,) + pair)
        s.wet.append((foot[pair], top, *pair))      # up the vertical edge: first wall, then second
    pairs = list(CORNERS)
    for i, pair in enumerate(pairs):                # base edge of the wall shared by two corners
        nxt = pairs[(i + 1) % 4]
        s.wet.append((foot[pair], foot[nxt], pair[1], 0))
    return s


FE = """gravity_constant 0
{constraints}
{quantities}
define edge attribute drop integer
define vertex attribute nwall integer
vertices
{vertices}
edges
{edges}
faces
{faces}
bodies
1 {body} volume {volume!r}
read
procedure tidy (real hh) {{
  set vertex nwall 0;
{count}
  refine edge ee where ee.valence > 0 and ee.length > 1.5*hh;
  set vertex nwall 0;
{count}
  set edge drop 0;
  foreach edge ee where ee.valence > 0 and ee.length < 0.5*hh do {{
    if ee.valence == 1 and ee.vertex[1].nwall + ee.vertex[2].nwall <= 3 then ee.drop := 1;
    if ee.valence == 2 and (ee.vertex[1].nwall == 0 or ee.vertex[2].nwall == 0) then ee.drop := 1; }};
  delete edge ee where ee.drop == 1;
  u; vertex_average vertex vv where vv.nwall == 0; u;
}}
"""


def write_fe(s, path):
    index = {v: i for i, v in enumerate(s.xyz, 1)}
    formula = ["z", "x-1", "y-1", "x+1", "y+1"]
    walls = "\n".join(f"constraint {w+1}\nformula: {f}" for w, f in enumerate(formula))
    walls += "".join(f"\nconstraint {w+6} {'nonpositive' if f[1:2] == '-' else 'nonnegative'}\nformula: {f}"
                     for w, f in enumerate(formula))           # no other vertex may pass a wall
    modulus = -cos(s.theta * pi / 180) / 2
    # area = 1/2 integral of (n x r) . dr round the wetted part
    field = [("y", "-x", "0"), ("0", "-z", "y"), ("z", "0", "-x"), ("0", "z", "-y"), ("-z", "0", "x")]
    quantities = "\n".join(
        f"quantity wet{w} energy modulus {modulus!r} method edge_vector_integral\nvector_integrand:\n"
        + "\n".join(f"q{i+1}: {c}" for i, c in enumerate(f)) for w, f in enumerate(field))
    on = lambda ws: "constraints " + " ".join(str(w + 1 if w in ws else w + 6) for w in range(5))
    vertices = [f"{index[v]} {p[0]:.17g} {p[1]:.17g} {p[2]:.17g} {on(s.walls[v])}"
                + (" fixed" if len(s.walls[v]) == 3 else "") for v, p in s.xyz.items()]
    edges, number = [], {}
    for (a, b), wall in s.contact.items():
        number[a, b] = len(edges) + 1
        edges.append(f"{len(edges)+1} {index[a]} {index[b]} {on({wall})} wet{wall}")
    faces = []
    for t in s.tris:
        row = []
        for i in range(3):
            e = t[i], t[(i + 1) % 3]
            if e not in number and e[::-1] not in number:
                number[e] = len(edges) + 1
                edges.append(f"{len(edges)+1} {index[e[0]]} {index[e[1]]} {on(())}")
            row.append(number[e] if e in number else -number[e[::-1]])
        faces.append(f"{len(faces)+1} " + " ".join(map(str, row)) + " " + on(()))
    for a, b, wall, other in s.wet:
        edges.append(f"{len(edges)+1} {index[a]} {index[b]} wet{wall} no_refine bare")
        edges.append(f"{len(edges)+1} {index[b]} {index[a]} wet{other} no_refine bare")
    count = "\n".join(f"  set vertex vv nwall vv.nwall+1 where on_constraint {w+1};" for w in range(5))
    path.write_text(FE.format(constraints=walls, quantities=quantities, vertices="\n".join(vertices),
                              edges="\n".join(edges), faces="\n".join(faces), count=count,
                              body=" ".join(str(i + 1) for i in range(len(s.tris))), volume=s.volume))


SHOW = """
printf "E %.17g\\n",total_energy;
foreach vertex vv do { printf "V %d %.17g %.17g %.17g",vv.id,vv.x,vv.y,vv.z;
""" + "\n".join(f'if vv.on_constraint {w+1} then printf " {w}";' for w in range(5)) + """
printf "\\n"; };
foreach facet ff do printf "F %d %d %d\\n",ff.vertex[1].id,ff.vertex[2].id,ff.vertex[3].id;
foreach edge ee where valence == 1 do { printf "C %d %d",ee.vertex[1].id,ee.vertex[2].id;
""" + "\n".join(f'if ee.on_constraint {w+1} then printf " {w}";' for w in range(5)) + """
printf "\\n"; };
foreach edge ee where valence == 0 do printf "W %d %d\\n",ee.vertex[1].id,ee.vertex[2].id;
"""


def evolve(exe, s, folder, name, commands):
    """Run commands on a state in a fresh engine and read the state back."""
    folder.mkdir(parents=True, exist_ok=True)
    fe, cmd = folder / f"{name}.fe", folder / f"{name}.cmd"
    write_fe(s, fe)
    cmd.write_text("quiet on;\n" + commands + SHOW)
    run = subprocess.run([exe, "-x", "-f" + cmd.name, fe.name], cwd=folder, input="q\nq\n",
                         capture_output=True, text=True, timeout=600)
    rows = defaultdict(list)
    for line in run.stdout.splitlines():
        m = re.match(r"(?:Enter command: )*([EVFCW]) (.*)$", line)
        if m:
            rows[m[1]].append(m[2].split())
    if not rows["F"] or not rows["W"] and s.wet:
        raise RuntimeError(f"{name}: " + (run.stderr or run.stdout)[-600:])
    out = State({r[0]: tuple(map(float, r[1:4])) for r in rows["V"]},
                {r[0]: [int(w) for w in r[4:]] for r in rows["V"]},
                [tuple(map(int, r)) for r in rows["F"]], {}, [], s.volume, s.theta)
    have = {(t[i], t[(i + 1) % 3]) for t in out.tris for i in range(3)}
    for a, b, wall in rows["C"]:
        a, b = int(a), int(b)
        out.contact[(a, b) if (b, a) in have else (b, a)] = int(wall)
    # Each wetted prism edge was written twice, once per wall, in the order of s.wet.
    pairs = [tuple(map(int, r)) for r in rows["W"]]
    if len(pairs) != 2 * len(s.wet):
        raise Refused("a wetted prism edge was lost")
    for (a, b), back, (_, _, wall, other) in zip(pairs[::2], pairs[1::2], s.wet):
        if back != (b, a):
            raise Refused("wetted prism edges were reordered")
        out.wet.append((a, b, wall, other))
    if abs(float(rows["E"][0][0]) - out.energy()) > 1e-8:
        raise Refused(f"engine energy {rows['E'][0][0]}, recomputed {out.energy()}")
    return out


def relax(exe, s, folder, name, h, steps, newton=False, clean=True):
    """Clean the mesh and iterate; the steps of size zero at the end only restore the volume.

    `steps` 0 means one step of at most a tenth of the usual size.
    """
    return evolve(exe, s, folder, name, (f"tidy({h}); " if clean else "") + (f"g {steps}; " if steps else "optimize 0.05; g 1; ") + (
        "hessian; hessian; hessian; " if newton else "") + "m 0; g 4;\n")


def modes(exe, s, folder):
    """Number of (negative, zero) modes of the energy at fixed volume, on the mesh as it is."""
    write_fe(s, folder / "modes.fe")
    run = subprocess.run([exe, "modes.fe"], cwd=folder, capture_output=True, text=True, timeout=600,
                         input="g 1\nhessian\neigenprobe 0\nq\nq\n")
    found = re.search(r"Eigencounts:\s*(\d+) <,\s*(\d+) ==", run.stdout)
    return (int(found[1]), int(found[2])) if found else None


def settle(exe, s, folder, name, h):
    """Relax a state that is known to have a minimum: clean, iterate, then Newton steps."""
    return evolve(exe, s, folder, name, f"tidy({h}); g 50; tidy({h}); g 100; hessian; hessian; hessian;\n")


def exact(theta):
    """Volume at which the pool's lowest point reaches the base, and the pool's energy there."""
    c = abs(cos(theta * pi / 180))
    x, w = np.polynomial.legendre.leggauss(60)
    r2 = x[:, None] ** 2 + x[None, :] ** 2
    ww = w[:, None] * w[None, :]
    dome = np.sqrt(1 / c**2 - r2)
    low = 4 / c - (ww * dome).sum() if theta < 90 else (ww * dome).sum() - 4 * np.sqrt(1 / c**2 - 2)
    return float(low)
