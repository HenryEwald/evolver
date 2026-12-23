"""Replay trusted native G-2 endpoint runs in fresh private directories.

Pass the private regression working directory containing bin, fe, doc and
native/limit-search, or specify a private finished retry route as argument two.
Run only on locally generated fixtures. Datafiles and
command files execute Evolver code.
"""

import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile


def replay(work, route, report, end, bond):
    run = report["bracket"][end + "_run"]
    if not re.fullmatch(r"\d{8}-\d{6}-\d+", run):
        raise ValueError(run)
    row, = [p for p in report["probes"] if p["run_id"] == run]
    if row["bond"] != bond or row["delivery"] != "accepted":
        raise ValueError(end)
    source, = route.glob("limit-search-*/runs/" + run)

    def verified(name, field):
        data = (source / name).read_bytes()
        if hashlib.sha256(data).hexdigest() != row["provenance"][field]:
            raise ValueError(source / name)
        return data

    scratch = Path(tempfile.mkdtemp(prefix="cli-" + end + "-", dir=work))
    (scratch / "model.fe").write_bytes(verified("model.fe", "datafile_sha256"))
    commands = verified("run.cmd", "commands_sha256")
    # G-2 has one gas body. Restrict the maximum to its boundary vertices.
    commands += (b'\nprintf "G2 %.17g %.17g %.17g\\n",max(body[1].facet ff,'
                 b'max(ff.vertex,z)),body[1].volume,body[1].target\nq\nq\n')
    env = dict(os.environ, EVOLVERPATH=os.pathsep.join(str(work / p) for p in ("fe", "doc")))
    result = subprocess.run([work / "bin/evolver.exe", "-x", "model.fe"],
                            input=commands, cwd=scratch, env=env, timeout=1200,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    (scratch / "cli.log").write_bytes(result.stdout)
    result.check_returncode()
    energy, = re.findall(rb"EVOLVER_REPLAY_ENERGY\s+([-+0-9.eE]+)", result.stdout)
    measured, = re.findall(rb"G2 ([-+0-9.eE]+) ([-+0-9.eE]+) ([-+0-9.eE]+)", result.stdout)
    z, volume, target = map(float, measured)
    reference = float(row["energy"])
    error = abs(float(energy) - reference) / abs(reference)
    print(end, run, bond, "energy", float(energy), "relative", error,
          "zmax", z, "volume", volume, "residual", volume - target, scratch.name, flush=True)
    if not (error <= 1e-12 and z == float(row["extreme"]) and volume == float(row["gas_volume"])):
        raise ValueError("CLI disagreement for " + run)


if __name__ == "__main__":
    work = Path(sys.argv[1]).resolve()
    if len(sys.argv) == 3:
        route = Path(sys.argv[2]).resolve()
        route.relative_to(work)
        # The route's family checks also leave cancelled searches.
        record, = [p for p in route.glob("limit-search-*/runs/*/limit-search.json")
                   if json.loads(p.read_bytes()).get("qualified")]
    else:
        route = work / "native/limit-search"
        record = route / "g2.json"
    report = json.loads(record.read_bytes())
    if report["qualified"] is not True or report["state"] != "done":
        raise ValueError("Expected qualified G-2 search")
    replay(work, route, report, "lower", "0.375")
    replay(work, route, report, "upper", "0.4375")
