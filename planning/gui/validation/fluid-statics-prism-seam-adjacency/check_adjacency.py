"""Check side bounds on a refined prism seam and its adjacent free facet."""

import argparse
from hashlib import sha256
from pathlib import Path
import re
import runpy
import subprocess


TOL = 1e-12
COMMANDS = r'''inspect := {
    printf "MESH %d %d %d\n",vertex_count,edge_count,facet_count;
    printf "TAGS %d %d %d %d %d %d %d %d %d\n",
        sum(vertex,on_constraint seam),sum(edge,on_constraint seam),sum(facet,on_constraint seam),
        sum(vertex,not on_constraint seam and not on_constraint 4),
        sum(edge,not on_constraint seam and not on_constraint 4),
        sum(facet,not on_constraint seam and not on_constraint 4),
        sum(vertex,on_constraint seam and on_constraint 4),
        sum(edge,on_constraint seam and on_constraint 4),
        sum(facet,on_constraint seam and on_constraint 4);
    printf "EXTENTS %.17g %.17g %.17g %.17g %.17g %.17g\n",
        min(vertex,x),max(vertex,x),min(vertex,y),max(vertex,y),min(vertex,z),max(vertex,z);
    printf "SEAM %.17g\n",max(vertex where on_constraint seam,abs(2*x-3*y));
}
inspect
r
inspect
r
inspect
printf "TARGETS %d %d\n",
    sum(vertex,on_constraint seam and abs(x-3)<1e-12 and abs(z-1.75)<1e-12),
    sum(vertex,not on_constraint seam and abs(x-2.25)<1e-12 and abs(z-1.5)<1e-12);
// Setting an already-carried constraint projects against the current set.
foreach vertex vv where on_constraint seam and abs(x-3)<1e-12 and abs(z-1.75)<1e-12 do {
    vv.x := 3.125; vv.y := 25/12; vv.z := 2.125;
    set vv constraint 6;
    printf "SEAM_POINT %.17g %.17g %.17g %d %d %d\n",
        vv.x,vv.y,vv.z,vv.hit_constraint 2,vv.hit_constraint 4,vv.hit_constraint 6;
}
foreach vertex vv where not on_constraint seam and abs(x-2.25)<1e-12 and abs(z-1.5)<1e-12 do {
    vv.y := 2.125; vv.z := 2.125;
    set vv constraint 6;
    printf "FREE_POINT %.17g %.17g %.17g %d %d %d\n",
        vv.x,vv.y,vv.z,vv.hit_constraint 2,vv.hit_constraint 4,vv.hit_constraint 6;
}
inspect
q
q
'''
FLIP_COMMANDS = r'''edge_pair := {
    printf "SHARED %d %d\n",edge[2].vertex[1].id,edge[2].vertex[2].id;
    printf "INTERIOR %d %d %d %d\n",edge[5].vertex[1].id,edge[5].vertex[2].id,
        edge[5].on_constraint seam,edge[5].on_constraint 4;
}
edge_pair
verbose on
edgeswap edge[2]
edge_pair
edgeswap edge[5]
edge_pair
q
q
'''


def adjacent_panel(corner, source, tag_free_facet):
    panel = corner(source, 2 / 3, 3.125, True)
    vertices, rest = panel.decode("ascii").split("\nedges\n")
    edges, faces = rest.split("\nfaces\n")
    return (vertices + "5 1.5 1.75 1.5 constraint 4\n\n"
            "edges\n" + edges + "6 2 5 constraint 4\n7 5 3 constraint 4\n\n"
            "faces\n" + faces + "3 -2 6 7" + (" constraint 4" if tag_free_facet else "") + "\n")


def rows(transcript, label, convert):
    return [tuple(map(convert, line.split()))
            for line in re.findall(rf"^(?:(?:Enter command:|more>) )*{label} ([^\r\n]+)",
                                    transcript, re.MULTILINE)]


def check_run(cli, out, name, panel, tag_free_facet):
    model = out / f"{name}.fe"
    data = panel.encode("ascii")
    model.write_bytes(data)
    run = subprocess.run([str(cli), "-p1", "-x", model.name], cwd=out,
                         input=COMMANDS.encode("ascii"), stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT, timeout=15)
    transcript = run.stdout.decode(errors="replace")
    (out / f"{name}.txt").write_text(transcript, encoding="utf-8")
    assert run.returncode == 0 and "Surface Evolver Version 2.70a" in transcript, name
    assert not re.search(r"(?:ERROR|WARNING) \d+:", transcript), name
    assert rows(transcript, "MESH", int) == [(5, 7, 3), (12, 23, 12), (35, 82, 48), (35, 82, 48)]
    expected_seam = [(4, 5, 2), (9, 16, 8), (25, 56, 32), (25, 56, 32)]
    expected_missing = ([(0, 0, 0)] * 4 if tag_free_facet else
                        [(0, 0, 1), (0, 3, 4), (3, 18, 16), (3, 18, 16)])
    tags = rows(transcript, "TAGS", int)
    assert tags == [seam + missing + (0, 0, 0)
                    for seam, missing in zip(expected_seam, expected_missing, strict=True)], tags
    assert rows(transcript, "TARGETS", int) == [(1, 1)]
    assert rows(transcript, "SEAM", float) == [(0.0,)] * 4
    extents = rows(transcript, "EXTENTS", float)
    assert len(extents) == 4
    for index, bounds in enumerate(extents):
        expected = (1, 3, 2 / 3, 2.125 if index == 3 and not tag_free_facet else 2, 1, 2)
        assert all(abs(a - b) < TOL for a, b in zip(bounds, expected, strict=True)), bounds
    for label, point, hits in (
        ("SEAM_POINT", (3, 2, 2), (1, 0, 1)),
        ("FREE_POINT", (2.25, 2 if tag_free_facet else 2.125, 2), (0, int(tag_free_facet), 1)),
    ):
        measured = rows(transcript, label, float)
        assert len(measured) == 1 and measured[0][3:] == hits, measured
        assert all(abs(a - b) < TOL for a, b in zip(measured[0][:3], point, strict=True)), measured
    print(name, sha256(data).hexdigest(), "missing +y tags", [row[3:6] for row in tags],
          "y max", [row[3] for row in extents])


def check_flips(cli, out):
    commands = FLIP_COMMANDS.encode("ascii")
    (out / "flip.cmd").write_bytes(commands)
    run = subprocess.run([str(cli), "-p1", "-x", "complete.fe"], cwd=out, input=commands,
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=15)
    transcript = run.stdout.decode(errors="replace")
    (out / "flip.txt").write_text(transcript, encoding="utf-8")
    assert run.returncode == 0 and not re.search(r"(?:ERROR|WARNING) \d+:", transcript)
    assert "Not swapping edge 2. Unequal edge and facet constraints." in transcript
    assert rows(transcript, "SHARED", int) == [(2, 3)] * 3
    diagonals = rows(transcript, "INTERIOR", int)
    assert diagonals[:2] == [(1, 3, 1, 0)] * 2
    assert len(diagonals) == 3 and set(diagonals[2][:2]) == {2, 4} and diagonals[2][2:] == (1, 0)
    print("Flip commands SHA-256", sha256(commands).hexdigest(), "seam diagonals", diagonals)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cli", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    cli = args.cli.resolve(strict=True)
    args.out.mkdir(parents=True)
    root = Path(__file__).resolve().parent.parent
    corner = runpy.run_path(str(root / "fluid-statics-prism-trace/check_corner.py"))["make_panel"]
    source = runpy.run_path(str(root / "fluid-statics-prism-wall-probe/check_prism_wall.py"))["panel"]("global")
    commands = COMMANDS.encode("ascii")
    (args.out / "run.cmd").write_bytes(commands)
    print("CLI SHA-256", sha256(cli.read_bytes()).hexdigest())
    print("Commands SHA-256", sha256(commands).hexdigest())
    for name, tag_free_facet in (("complete", True), ("edge-only", False)):
        check_run(cli, args.out, name, adjacent_panel(corner, source, tag_free_facet), tag_free_facet)
    check_flips(cli, args.out)


if __name__ == "__main__":
    main()
