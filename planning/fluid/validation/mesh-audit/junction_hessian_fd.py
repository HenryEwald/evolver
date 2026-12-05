"""Check a quadratic junction edge's Cartesian Hessian at fixed pressures.

Usage: python junction_hessian_fd.py bin/evolver /path/to/12.dmp

Make the dump with the first line of the procedure in handoff section 13.
Use EVOLVERPATH for the current checkout. Needs only the standard library.
"""
from itertools import product
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

executable, model = (Path(arg).resolve() for arg in sys.argv[1:])
setup = """
g 1;
pa := body[1].pressure; pb := body[2].pressure;
set body[1] pressure pa; set body[2] pressure pb;
eid := min(edge where valence==3,id);
vone := edge[eid].vertex[1].id; vtwo := edge[eid].midv;
printf "LOCAL %d %d pressures %.12g %.12g\\n",vone,vtwo,pa,pb;
fix vertex where id != vone and id != vtwo;
hessian_normal off
"""
coords = [f"vertex[{vertex}].{axis}" for vertex in ("vone", "vtwo") for axis in "xyz"]


def run(directory, commands):
    path = directory / "check.cmd"
    path.write_text(commands + "\nq\nq\n")
    output = subprocess.run(
        [str(executable), "-q", "-f", path.name, str(model)], cwd=directory,
        stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
        check=True, text=True,
    ).stdout
    if re.search(r"^ERROR", output, re.MULTILINE):
        raise RuntimeError(output[-2000:])
    return output


def stencil(i, j):
    for a, b in product((-1, 1), repeat=2):
        offset = [0]*6
        offset[i] += a
        offset[j] += b
        yield tuple(offset), a*b


with TemporaryDirectory() as tmp:
    directory = Path(tmp)
    output = run(directory, setup + "hessian_menu\n1\nD\ncartesian\n0")
    print(re.search(r"^LOCAL .*$", output, re.MULTILINE)[0])
    matrix = {}
    for row in (directory / "cartesian_H.dat").read_text().splitlines():
        i, j, value = row.split()
        matrix[int(i)-1, int(j)-1] = float(value)

    offsets = {(0,)*6}
    for i in range(6):
        for j in range(i, 6):
            offsets.update(offset for offset, sign in stencil(i, j))
    offsets = sorted(offsets)
    for step in (3e-5, 1e-5, 3e-6):
        commands = [setup] + [f"coord{i}:={coord};" for i, coord in enumerate(coords)]
        for offset in offsets:
            for i, coord in enumerate(coords):
                commands.append(f"{coord} := coord{i} + ({offset[i]})*{step};")
            commands.append('recalc; printf "ENER %.17g\\n",total_energy;')
        output = run(directory, "\n".join(commands))
        values = re.findall(r"^ENER (.+)$", output, re.MULTILINE)
        if len(values) != len(offsets):
            raise RuntimeError("Incomplete energy stencil")
        energy = dict(zip(offsets, map(float, values)))
        for label, rows, cols in (("end", range(3), range(3)),
                                  ("coupled", range(3), range(3, 6)),
                                  ("mid", range(3, 6), range(3, 6))):
            errors, coefficients = [], []
            for i in rows:
                for j in cols:
                    if i > j:
                        continue
                    second = sum(sign*(energy[d]-energy[(0,)*6])
                                 for d, sign in stencil(i, j))/(4*step**2)
                    entry = matrix.get((i, j), 0.0)
                    errors.append(abs(second-entry))
                    coefficients.append(abs(entry))
            print(f"{step:g} {label} max_abs {max(errors):.6g} "
                  f"relative_to_block_max {max(errors)/max(coefficients):.6g}")
