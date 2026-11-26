"""Check a circular rim correction that preserves the original facet gauge."""

import argparse
from pathlib import Path
import re
import subprocess
import sys


def native_gauge(source):
    """Specialize the original-gauge wall correction to the radius-2 fixture."""
    rho = "sqrt(x^2+y^2)"
    beta = f"((gx*x+gy*y)/{rho})"
    tangent = f"((-gx*y+gy*x)/{rho})"
    height = "(gz*z)"
    gap = f"(2-{rho})"
    # Two radial Gauss points integrate the cubic strip integrand exactly.
    half = f"({gap}/2)"
    nodes = [f"(2-{half}*(1{sign}1/sqrt(3)))" for sign in ("-", "+")]
    fluxes = [f"({height}+{beta}*{r})^2" for r in nodes]
    angular_strip = f"(-gz*{half}*({'+'.join(f'{r}*{f}' for r, f in zip(nodes, fluxes))})/2)"
    axial_strip = f"({tangent}*{half}*({'+'.join(fluxes)})/2)"
    wall = f"(-{beta}*z*((2*{beta})^2+2*{beta}*{height}+{height}^2/3))"
    phi = f"bond_Water*({wall}+{angular_strip})/(x^2+y^2)"
    values = (f"y*({phi})", f"-x*({phi})", f"-bond_Water*{axial_strip}")
    pattern = r"(^method_instance gravity_wall_Water_Tube_0_instance .*\nvector_integrand:\n)q1: .*\nq2: .*\nq3: .*\n"
    source, count = re.subn(pattern, lambda match: match[1] + "".join(
        f"q{i}: {value}\n" for i, value in enumerate(values, 1)), source, flags=re.MULTILINE)
    if count != 1:
        raise ValueError("Expected one gravity wall method")
    return source


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cli", type=Path)
    parser.add_argument("source", type=Path)
    parser.add_argument("out", type=Path)
    args = parser.parse_args()
    output = args.out.resolve()
    output.mkdir(parents=True)
    corrected = output / "native-gauge.fe"
    corrected.write_text(native_gauge(args.source.read_text(encoding="utf-8")),
                         encoding="utf-8", newline="\n")
    probe = Path(__file__).resolve().parent.parent / "fluid-statics-cylinder-moments/check_moments.py"
    return subprocess.call([sys.executable, str(probe), str(args.cli), str(corrected),
                            str(output / "frozen")])


if __name__ == "__main__":
    raise SystemExit(main())
