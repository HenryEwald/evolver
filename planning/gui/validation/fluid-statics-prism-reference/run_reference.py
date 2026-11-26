"""Run and audit the independent axial-vane prism on the 2.70a CLI."""

import argparse
from collections import Counter, defaultdict
from hashlib import sha256
from itertools import pairwise
import json
from math import dist, fsum, isclose
from pathlib import Path
import re
import runpy
import subprocess


EPS = 1e-8
HOST_VOLUME = 96
TRANSLATION = (4, -3, 2)
PLANES = ((1, 0, 1), (0, 1, 1), (1, 0, -1), (0, 1, -1))
WALL_TAGS = {str(i) for i in range(1, 7)}
MEASUREMENT = "PRISM ROW "


def area_vector(a, b, c):
    bx, by, bz = [v - u for u, v in zip(a, b)]
    cx, cy, cz = [v - u for u, v in zip(a, c)]
    return by * cz - bz * cy, bz * cx - bx * cz, bx * cy - by * cx


def integrals(triangles, shift):
    """Integrate signed tetrahedra from the world origin to oriented triangles."""
    volumes, moments = [], []
    for triangle in triangles:
        a, b, c = [tuple(u + d for u, d in zip(point, shift)) for point in triangle]
        dv = fsum(u * v for u, v in zip(a, area_vector(a, b, c))) / 6
        volumes.append(dv)
        moments.append(tuple(dv * (u + v + w) / 4 for u, v, w in zip(a, b, c)))
    return fsum(volumes), tuple(map(fsum, zip(*moments)))


def intersects_material(triangle, plane):
    """Intersect the triangle with an axial plane and test the radial span."""
    perpendicular, radial, direction = plane
    section = []
    for a, b in pairwise((*triangle, triangle[0])):
        da, db = a[perpendicular], b[perpendicular]
        if abs(da) <= EPS:
            section.append(direction * a[radial])
        if (da < -EPS and db > EPS) or (da > EPS and db < -EPS):
            t = -da / (db - da)
            section.append(direction * (a[radial] + t * (b[radial] - a[radial])))
    # The prism bounds check covers z. This sheet has no opening inside r < 1.
    return bool(section) and max(section) >= -EPS and min(section) < 1 - EPS


def self_check():
    # Every vertex has |radial| > 1, yet the plane section runs through r = 0.5.
    crossed = ((-2, 2, 0), (3, -2, 1), (-2, -2, -1))
    clear = ((2, -1, 0), (2, 1, 0), (2, 1, 1))
    coplanar = ((2, 0, 0), (-2, 0, 0), (2, 0, 1))
    assert all(abs(p[0]) > 1 for p in crossed)
    assert intersects_material(crossed, PLANES[0])
    assert not intersects_material(clear, PLANES[0])
    assert intersects_material(coplanar, PLANES[0])


def mesh_from_dump(file, sealed):
    vertices, edges, facets, tags = {}, {}, {}, [Counter() for _ in range(3)]
    bodies = []
    section = ""
    text = re.sub(r"\\\s*\n", " ", file.read_text())
    global_walls = set(re.findall(r"^CONSTRAINT (\d+)\s+NONNEGATIVE\s+GLOBAL\b",
                                  text, re.M | re.I))
    if global_walls != WALL_TAGS:
        raise ValueError(f"Expected six global prism walls in {file}")
    for line in text.splitlines():
        header = re.match(r"^(vertices|edges|faces|bodies|read)\b", line, re.I)
        if header:
            section = header[1].lower()
        if not re.match(r"^\s*\d+\s", line) or section in {"", "read"}:
            continue
        tokens = re.sub(r"/\*.*?\*/", "", line).split()
        if section == "bodies":
            bodies.append([int(token) for token in tokens[1:tokens.index("volume")]])
            continue
        number = int(tokens[0])
        position = tokens.index("constraints") + 1 if "constraints" in tokens else len(tokens)
        constraints = set()
        for token in tokens[position:]:
            if token not in WALL_TAGS | {
                "xpos", "xneg", "ypos", "yneg", "xwindow", "ywindow", "xzero", "yzero"
            }:
                break
            constraints.add(token)
        if section == "vertices":
            vertices[number] = (tuple(map(float, tokens[1:4])), constraints)
            tags[0][str(len(constraints | global_walls))] += 1
        elif section == "edges":
            edges[number] = (tuple(map(int, tokens[1:3])), constraints)
            tags[1][str(len(constraints))] += 1
        else:
            cap = "reference_cap" in tokens and tokens[tokens.index("reference_cap") + 1] == "1"
            facets[number] = (tuple(map(int, tokens[1:4])), cap, constraints)
            tags[2][str(len(constraints))] += 1
    if not vertices or not edges or not facets:
        raise ValueError(f"Incomplete mesh in {file}")
    if len(bodies) != (2 if sealed else 1) or Counter(
        facet for body in bodies for facet in body
    ) != Counter(facets.keys()):
        raise ValueError(f"Gas-body facet ownership changed in {file}")
    return vertices, edges, facets, tags, bodies


def audit(file, sealed=False):
    vertices, edges, facets, tags, bodies = mesh_from_dump(file, sealed)
    triangles = {}
    incidence = defaultdict(list)
    vertex_links = defaultdict(lambda: defaultdict(Counter))
    free_crossings, cap_contacts = Counter(), Counter()
    first_crossings = {}
    facet_areas = []
    intended_caps = 0
    for number, (loop, cap, constraints) in facets.items():
        oriented = []
        for signed in loop:
            ends, _ = edges[abs(signed)]
            oriented.append(ends if signed > 0 else ends[::-1])
            incidence[abs(signed)].append((number, 1 if signed > 0 else -1))
        if any(end != oriented[(i + 1) % 3][0] for i, (_, end) in enumerate(oriented)):
            raise ValueError(f"Facet {number} has a broken edge loop in {file}")
        for i, (vertex, _) in enumerate(oriented):
            left, right = abs(loop[i - 1]), abs(loop[i])
            vertex_links[vertex][left][right] += 1
            vertex_links[vertex][right][left] += 1
        triangle = tuple(vertices[start][0] for start, _ in oriented)
        triangles[number] = triangle
        facet_areas.append(dist(area_vector(*triangle), (0, 0, 0)) / 2)
        intended_caps += cap
        for azimuth, plane in zip((0, 90, 180, 270), PLANES):
            if intersects_material(triangle, plane):
                # An intended cap only excuses contact in its own plane.
                if cap and all(abs(vertex[plane[0]]) <= EPS for vertex in triangle):
                    cap_contacts[azimuth] += 1
                else:
                    free_crossings[azimuth] += 1
                    if azimuth not in first_crossings:
                        first_crossings[azimuth] = dict(
                            facet=number, triangle=triangle, facet_tags=sorted(constraints),
                            vertex_tags=[sorted(vertices[start][1]) for start, _ in oriented])

    neighbors = defaultdict(set)
    for edge, uses in incidence.items():
        if len(uses) != 2 or uses[0][1] == uses[1][1]:
            raise ValueError(f"Edge {edge} lacks opposite incidences in {file}")
        a, b = (use[0] for use in uses)
        neighbors[a].add(b)
        neighbors[b].add(a)
    # Each vertex in a closed triangular surface has a single link cycle.
    bad_links = len(set(vertices) - set(vertex_links))
    for link in vertex_links.values():
        unseen = set(link)
        pending = [unseen.pop()]
        while pending:
            adjacent = link[pending.pop()].keys() & unseen
            unseen -= adjacent
            pending.extend(adjacent)
        bad_links += bool(unseen) or any(sum(adjacent.values()) != 2 for adjacent in link.values())
    unseen = set(facets)
    component_volumes = []
    while unseen:
        pending = [unseen.pop()]
        component = []
        while pending:
            current = pending.pop()
            component.append(triangles[current])
            adjacent = neighbors[current] & unseen
            unseen -= adjacent
            pending.extend(adjacent)
        component_volumes.append(integrals(component, (0, 0, 0))[0])

    openings = {}
    for tag, radial in (("xwindow", 0), ("ywindow", 1)):
        rim_edges = [ends for ends, labels in edges.values() if tag in labels]
        rim_links = defaultdict(set)
        for a, b in rim_edges:
            rim_links[a].add(b)
            rim_links[b].add(a)
        rim = [vertices[n][0] for n in rim_links]
        if rim:
            unseen = set(rim_links)
            pending = [unseen.pop()]
            while pending:
                adjacent = rim_links[pending.pop()] & unseen
                unseen -= adjacent
                pending.extend(adjacent)
            ax = 1 - radial
            radii = [p[radial] for p in rim]
            heights = [p[2] for p in rim]
            openings[tag] = dict(width=min(max(radii) - min(radii), max(heights) - min(heights)),
                                 tip_margin=min(radii) - 1,
                                 max_plane_error=max(abs(p[ax]) for p in rim),
                                 max_edge_length=max(dist(vertices[a][0], vertices[b][0])
                                                     for a, b in rim_edges),
                                 closed_loop=not unseen and all(len(n) == 2 for n in rim_links.values()))

    volume, moments = integrals(triangles.values(), (0, 0, 0))
    translated_volume, translated_moments = integrals(triangles.values(), TRANSLATION)
    liquid_volume = HOST_VOLUME - volume
    centroid = [-m / liquid_volume for m in moments]
    translated_centroid = [(HOST_VOLUME * d - m) / (HOST_VOLUME - translated_volume)
                           for d, m in zip(TRANSLATION, translated_moments)]
    lengths = [dist(*(vertices[n][0] for n in ends)) for ends, _ in edges.values()]
    endpoint_pairs = Counter(tuple(sorted(ends)) for ends, _ in edges.values())
    euler = len(vertices) - len(edges) + len(facets)
    body_volumes = [integrals((triangles[f] for f in body), (0, 0, 0))[0] for body in bodies]
    return dict(vef=[len(vertices), len(edges), len(facets)], components=len(component_volumes),
                component_volumes=sorted(component_volumes),
                body_volumes=body_volumes,
                nonmanifold_vertex_links=bad_links,
                repeated_endpoint_pairs=sum(count - 1 for count in endpoint_pairs.values()),
                euler=euler, volume=volume, moments=moments, liquid_volume=liquid_volume,
                liquid_centroid=centroid, translated_centroid=translated_centroid,
                translation_error=dist(translated_centroid,
                                       [u + d for u, d in zip(centroid, TRANSLATION)]),
                wall_violation=max(abs(v[i]) - bound for v, _ in vertices.values()
                                   for i, bound in enumerate((3, 2, 2))),
                constraints=tags, openings=openings, intended_caps=intended_caps,
                free_material_intersections=free_crossings, cap_material_contacts=cap_contacts,
                first_material_intersections=first_crossings,
                edge_ratio=max(lengths) / min(lengths) if min(lengths) else None,
                area_ratio=max(facet_areas) / min(facet_areas) if min(facet_areas) else None,
                min_facet_area=min(facet_areas), min_edge_length=min(lengths))


def command_stream(rim_size, mesh_policy, sealed):
    volume = "body[1].volume+body[2].volume" if sealed else "body[1].volume"
    target = "body[1].target+body[2].target" if sealed else "body[1].target"
    commands = [
        'procedure prism_row(integer row_id) {',
        f'  printf "{MEASUREMENT}%d %.17g %.17g %.17g %.17g %.17g %.17g %.17g\\n",',
        f'    row_id, {volume}, {target}, total_energy, total_area,',
        '    m_x.value, m_y.value, m_z.value;',
        '}',
        'procedure prism_rim_mesh(real rim_size) {',
        '  local rim_iterations; rim_iterations := 0;',
        '  while rim_iterations < 8 and',
        '    max(edge where on_constraint xwindow or on_constraint ywindow,length) > rim_size do {',
        '      refine edge where (on_constraint xwindow or on_constraint ywindow) and length > rim_size;',
        '      rim_iterations += 1;',
        '  };',
        '}',
    ]
    if mesh_policy == "maintain":
        commands.extend([
            "procedure prism_maintain(real nominal_facets) {",
            "  local hh, vv, ww, neighbor, common;",
            "  hh := sqrt(4*total_area/(sqrt(3)*nominal_facets));",
            "  foreach edge ee where length < 0.35*hh and not on_constraint xwindow and",
            "      not on_constraint ywindow and ee.valence == 2 do {",
            "    vv := ee.vertex[1].id; ww := ee.vertex[2].id; common := 0;",
            "    foreach vertex[vv].edge ve do {",
            "      neighbor := ve.vertex[1].id == vv ? ve.vertex[2].id : ve.vertex[1].id;",
            "      if neighbor != ww then common += sum(vertex[ww].edge we,sum(we.vertex,id == neighbor));",
            "    };",
            "    if common == 2 and sum(ee.facet, reference_cap) != 1 then delete edge[ee.id];",
            "  };",
            "  u; u; u;",
            "  if facet_count < 10000 then refine edge where length > 1.8*hh;",
            "  u; u; u; V;",
            "}",
        ])

    def snapshot(name, row_id):
        commands.extend([f"prism_row({row_id})", f'dump "{name}.dmp"'])

    def prepare(multiplier):
        if sealed:
            commands.extend([f"body[1].target := {multiplier} * full_target * 2/3",
                             f"body[2].target := {multiplier} * full_target / 3"])
        elif multiplier == 1:
            commands.append("body[1].target := full_target")
        else:
            commands.append(f"body[1].target := full_target * {multiplier}")
        commands.append("g 10")

    def relax(start):
        for index in range(1, 11):
            if mesh_policy != "fixed":
                commands.extend(["g 20", "u", "V"] * 5)
            else:
                commands.append("g 100")
            if mesh_policy == "maintain" and index < 8:
                commands.append(f"prism_maintain({1200 if rim_size == 0.05 else 2400})")
            commands.append(f"prism_row({start + index})")

    snapshot("seed", 0)
    commands.extend(["r", f"prism_rim_mesh({rim_size})"])
    snapshot("refined", 1)
    prepare(1)
    snapshot("prepared", 2)
    relax(10)
    snapshot("zero", 21)
    # Upward world z, downward acceleration. Liquid energy drops as gas rises.
    commands.extend(["load_strength := 0.05", "recalc"])
    relax(30)
    snapshot("loaded", 41)
    prepare(1.01)
    relax(50)
    snapshot("fill", 61)
    commands.extend(["q", "q"])
    return "\n".join(commands) + "\n"


def run_case(case_dir, cli, source, capped, rim_size, mesh_policy, sealed):
    case_dir.mkdir()
    seed = case_dir / "base.fe"
    source["write_seed"](seed, capped)
    text = seed.read_text()
    if sealed:
        # The capped fixture numbers the first two 64-facet sectors and
        # their two cap pairs before the separately capped third sector.
        head, body = text.split("\nbodies\n")
        tokens = body.split()
        first = list(range(1, 133))
        second = list(range(133, 201))
        assert [int(number) for number in tokens[1:-2]] == first + second
        volume = float(tokens[-1])
        text = head + "\nbodies\n"
        for index, faces, portion in ((1, first, 2 / 3), (2, second, 1 / 3)):
            text += f"{index} " + " ".join(map(str, faces)) + f" volume {volume * portion:.17g}\n"
    # Stamped facet attributes survive ordinary surface refinement.
    text, caps = re.subn(r" // (?:start|end) cap$", " reference_cap 1", text, flags=re.M)
    assert caps == (8 if capped else 4)
    text = """parameter load_strength = 0
define facet attribute reference_cap integer
quantity load_energy energy method facet_vector_integral global
vector_integrand:
q1: 0
q2: 0
q3: -load_strength*z^2/2
""" + text
    (case_dir / "reference.fe").write_text(text, encoding="ascii", newline="\n")
    commands = command_stream(rim_size, mesh_policy, sealed)
    (case_dir / "run.cmd").write_text(commands, encoding="ascii", newline="\n")
    with (case_dir / "transcript.txt").open("wb") as out:
        try:
            subprocess.run([str(cli), "-p1", "-x", "reference.fe"], cwd=case_dir,
                           input=commands.encode("ascii"), stdout=out, stderr=subprocess.STDOUT,
                           check=True, timeout=240)
        except (subprocess.CalledProcessError, subprocess.TimeoutExpired) as error:
            return dict(error=str(error))


def qualify(case_dir, capped, sealed):
    caps = 8 if capped else 4
    transcript = (case_dir / "transcript.txt").read_text(errors="replace")
    if re.search(r"(?:ERROR|WARNING) \d+", transcript, re.I):
        return dict(error="Evolver error or warning. See transcript.txt.")
    rows = {}
    for match in re.finditer(rf"{MEASUREMENT}(\d+) ([-+.e\d ]+)", transcript, re.I):
        index, values = int(match[1]), list(map(float, match[2].split()))
        rows[index] = dict(zip(("volume", "target", "energy", "area", "mx", "my", "mz"), values,
                               strict=True))
    summary = {}
    preceding_dump = 0
    for stage, index in dict(seed=0, refined=1, prepared=2, zero=21, loaded=41, fill=61).items():
        dump_offset = transcript.index(f"Dumping to {stage}.dmp.", preceding_dump)
        zero_area_warnings = transcript[preceding_dump:dump_offset].count("WARNING! Zero area")
        preceding_dump = dump_offset
        row = rows[index]
        independent = audit(case_dir / f"{stage}.dmp", sealed)
        errors = {
            "signed_volume": independent["volume"] - row["volume"],
            "target_residual": row["volume"] - row["target"],
            "moments": dist(independent["moments"], [row["mx"], row["my"], row["mz"]]),
            "energy": row["energy"] - row["area"]
            + (0.05 * row["mz"] if index >= 41 else 0),
        }
        issues = []
        if any(abs(errors[key]) > EPS for key in ("signed_volume", "moments", "energy")):
            issues.append("Independent volume, moment or energy identity")
        if abs(errors["target_residual"]) > (1e-12 if index < 2 else 1e-7):
            issues.append("Target volume")
        if sealed and any(abs(actual - row["target"] * part) > (1e-12 if index < 2 else 1e-7)
                          for actual, part in zip(independent["body_volumes"], (2 / 3, 1 / 3))):
            issues.append("Individual sealed target volume")
        if (independent["components"] != 1 + capped or independent["euler"] != 2 * (1 + capped)
                or independent["nonmanifold_vertex_links"]
                or min(independent["component_volumes"]) <= EPS):
            issues.append("Topology")
        if independent["intended_caps"] < (1 if index > 2 else caps):
            issues.append("Cap provenance")
        if independent["wall_violation"] > EPS or independent["free_material_intersections"]:
            issues.append("Wall violation or vane-material contact")
        if independent["translation_error"] > EPS:
            issues.append("Translated centroid closure")
        if zero_area_warnings:
            issues.append("Evolver reported zero-area facets during stage")
        expected_openings = {"xwindow"} if capped else {"xwindow", "ywindow"}
        if set(independent["openings"]) != expected_openings or any(
            not edge["closed_loop"] or edge["width"] < 0.01 or edge["tip_margin"] < -EPS
            or edge["max_plane_error"] > EPS
            for edge in independent["openings"].values()
        ):
            issues.append("Window extent or constraint")
        if index > 2:
            energy = [rows[i]["energy"] for i in range(index - 3, index)]
            variation = max(abs(b - a) / abs(a) for a, b in pairwise(energy))
            if variation > 1e-6:
                issues.append("Final energy window")
            if not (independent["min_facet_area"] > 1e-12
                    and independent["edge_ratio"] and independent["edge_ratio"] <= 10
                    and independent["area_ratio"] and independent["area_ratio"] <= 100):
                issues.append("Mesh quality")
            row["energy_window"] = variation
        summary[stage] = dict(engine=row, mesh=independent, errors=errors,
                              zero_area_warnings=zero_area_warnings, issues=issues)
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cli", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--audit-only", action="store_true",
                        help="reaudit existing transcripts and dumps without running Evolver")
    policy = parser.add_mutually_exclusive_group()
    policy.add_argument("--regularize", action="store_const", dest="mesh_policy", const="regularize",
                        help="apply equiangulation and vertex averaging every 20 iterations")
    policy.add_argument("--maintain", action="store_const", dest="mesh_policy", const="maintain",
                        help="also split long edges and remove short edges away from rims")
    parser.set_defaults(mesh_policy="fixed")
    parser.add_argument("--sealed-components", action="store_true",
                        help="give each disconnected capped component a separate gas target")
    parser.add_argument("--case", choices=("w2-0.05", "w2-0.025", "capped-0.05", "capped-0.025"))
    args = parser.parse_args()
    if args.sealed_components and args.case and not args.case.startswith("capped"):
        parser.error("--sealed-components requires a capped case")
    cli = args.cli.resolve(strict=True)
    if not args.audit_only:
        args.out.mkdir(parents=True, exist_ok=False)
    self_check()
    source = runpy.run_path(str(Path(__file__).resolve().parent.parent /
                               "fluid-statics-fs1" / "prism-reference.py"))
    hashes = {"cli": sha256(cli.read_bytes()).hexdigest()}
    results = {}
    summary = args.out / (f"results-{args.case}.json" if args.case else "results.json")
    for capped in (False, True):
        if args.sealed_components and not capped:
            continue
        for rim in (0.05, 0.025):
            name = f"{'capped' if capped else 'w2'}-{rim:g}"
            if args.case and args.case != name:
                continue
            case_dir = args.out / name
            run_error = (None if args.audit_only else
                         run_case(case_dir, cli, source, capped, rim, args.mesh_policy,
                                  args.sealed_components))
            try:
                result = run_error or qualify(case_dir, capped, args.sealed_components)
            except (KeyError, ValueError, OSError) as error:
                result = dict(error=f"{type(error).__name__}: {error}")
            results[name] = result
            hashes[name] = {file: sha256((case_dir / file).read_bytes()).hexdigest()
                            for file in ("reference.fe", "run.cmd")}
            print(name, result.get("error") or {stage: row["issues"]
                                               for stage, row in result.items()}, flush=True)
            summary.write_text(
                json.dumps(dict(hashes=hashes, cases=results), indent=2) + "\n", encoding="utf-8")
    return int(any("error" in case or any(row["issues"] for row in case.values())
                   for case in results.values()))


if __name__ == "__main__":
    raise SystemExit(main())
