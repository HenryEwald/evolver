"""An expression error in a worker thread must return to the prompt (FIX-329),
and a formula that starts a pass over the elements must not hang (FIX-472).

    py -3 -X utf8 scripts/thread-error-check.py EVOLVER [--repeat 10] [--jobs 6]

Each case fails inside a threaded loop, repairs the model and calculates
again.  The "reads" cases have no error: a formula of the vertex loops reads the
value of a quantity or a body volume, which can be out of date.  Every run has a time limit.  A threaded run must report the same error
numbers and call trace, and print the same values, as the serial run.
"""
import argparse, collections, concurrent.futures, os, pathlib, re, subprocess
import tempfile
os.environ.setdefault('EVOLVER_THREAD_LIMIT', '0')  # threads on small meshes, too

ap = argparse.ArgumentParser()
ap.add_argument("evolver")
ap.add_argument("--repeat", type=int, default=10)
ap.add_argument("--jobs", type=int, default=6)
ap.add_argument("--timeout", type=float, default=20)
args = ap.parse_args()
repo = pathlib.Path(__file__).resolve().parent.parent
evolver = str(pathlib.Path(args.evolver).resolve())

CUBE = """vertices
1 0 0 0
2 1 0 0
3 1 1 0
4 0 1 0
5 0 0 1
6 1 0 1
7 1 1 1
8 0 1 1
edges
1 1 2
2 2 3
3 3 4
4 4 1
5 5 6
6 6 7
7 7 8
8 8 5
9 1 5
10 2 6
11 3 7
12 4 8
faces
1 1 10 -5 -9
2 2 11 -6 -10
3 3 12 -7 -11
4 4 9 -8 -12
5 5 6 7 8
6 -4 -3 -2 -1
bodies
1 1 2 3 4 5 6 volume 1
"""
FACET = """parameter shift = 2
quantity qlog energy method facet_scalar_integral global
scalar_integrand: log(z+shift)
"""
VERTEX = """parameter shift = 2
quantity qlog energy method vertex_scalar_integral global
scalar_integrand: log(z+shift)
"""
# Only the derivative fails: sqrt(0) is a value, but has no slope.
SLOPE = """parameter shift = 2
quantity qlog energy method vertex_scalar_integral global
scalar_integrand: (z+shift)**0.5
"""
# A drop on a table whose height depends on a quantity or a volume.
MOUND = """quantity film info_only method facet_area global
parameter unused = 0
%s
constraint 1
formula: z = %s
""" + CUBE.replace("1 0 0 0", "1 0 0 0 constraint 1").replace(
    "2 1 0 0", "2 1 0 0 constraint 1").replace(
    "3 1 1 0", "3 1 1 0 constraint 1").replace(
    "4 0 1 0", "4 0 1 0 constraint 1").replace(
    "1 1 2\n", "1 1 2 constraint 1\n").replace(
    "2 2 3\n", "2 2 3 constraint 1\n").replace(
    "3 3 4\n", "3 3 4 constraint 1\n").replace(
    "4 4 1\n", "4 4 1 constraint 1\n").replace("6 -4 -3 -2 -1\n", "").replace(
    "1 1 2 3 4 5 6 volume", "1 1 2 3 4 5 volume")
LIFT = "define vertex attribute lift real"
READS = ["r 3", "g 5", 'printf "VALUE %.10f %.10f\\n",film.value,total_energy']
SHOW = 'printf "VALUE %.10f %.10f\\n",qlog.value,total_energy'
slide = (repo / "fe" / "slidestr.fe").read_text()
CASES = {
    # name: (datafile, options, commands, error numbers of the serial run)
    "slidestr": (slide, [], ["convert_to_quantities", "set vertex x -5",
        "recalc", "set vertex x 0.5", "recalc",
        'printf "VALUE %.10f\\n",total_energy'], ["1264", "1264"]),
    "facet": (FACET + CUBE, [], ["r", "r", "shift := -0.5", "recalc", "g",
        "shift := 2", "recalc", SHOW, "g 2", SHOW], ["1264", "1264", "2577"]),
    "vertex": (VERTEX + CUBE, [], ["r", "r", "shift := -0.5", "recalc",
        "recalc", "shift := 2", "recalc", SHOW, "g 2", SHOW], ["1264", "1264", "1264"]),
    "slope": (SLOPE + CUBE, [], ["r", "r", "shift := 0", "recalc", "g",
        "hessian", "shift := 2", "recalc", SHOW, "g 2", SHOW],
        ["1024", "1606"]),
    "load": (FACET.replace("= 2", "= -0.5") + CUBE, [], [], ["1264"]),
    "exit": (FACET + CUBE, ["-x"], ["r", "r", "shift := -0.5", "recalc",
        'printf "VALUE after exit\\n"'], ["1264"]),
    "reads-quantity": (MOUND % ("", "0.001*film.value"), [], READS, []),
    "reads-function": (MOUND % (
        "function real lift(real amount) { return amount*film.value; }",
        "lift(0.001)"), [], READS, []),
    "reads-attribute": (MOUND % (LIFT, "lift") + "read\n" + LIFT +
        " function { self.lift := 0.001*film.value }\n", [], READS, []),
    "reads-volume": (MOUND % (LIFT, "lift") + "read\n" + LIFT +
        " function { self.lift := 0.001*body[1].volume }\n", [], READS, []),
}


def run(folder, name, threads):
    _, options, commands, _ = CASES[name]
    text = "\n".join(commands + ["print 1234+1", "q", "q", "q"]) + "\n"
    env = dict(os.environ, EVOLVERPATH=str(repo / "fe"))
    try:
        done = subprocess.run(
            [evolver, "-p%d" % threads] + options + [str(folder / (name + ".fe"))],
            input=text, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            text=True, errors="replace", timeout=args.timeout, env=env,
            cwd=repo)
    except subprocess.TimeoutExpired:
        return "no answer in %g s" % args.timeout, ""
    out = done.stdout
    # The element that fails first depends on how the work is shared.
    return (done.returncode, re.findall(r"ERROR (\d+): (\w+)", out),
            len(re.findall(r"Called from:", out)),
            re.findall(r"(?:VALUE|\s1235).*", out)), out


problems = 0
with tempfile.TemporaryDirectory() as tmp:
    folder = pathlib.Path(tmp)
    for name, case in CASES.items():
        (folder / (name + ".fe")).write_text(case[0])
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        serial = dict(zip(CASES, pool.map(lambda n: run(folder, n, 1), CASES)))
        jobs = {pool.submit(run, folder, n, p): (n, p)
                for _ in range(args.repeat) for p in (2, 4) for n in CASES}
        results = collections.defaultdict(list)
        for job in concurrent.futures.as_completed(jobs):
            results[jobs[job]].append(job.result())
for name, case in CASES.items():
    want, out = serial[name]
    if len(want) != 4 or [n for n, _ in want[1]] != case[3]:
        problems += 1
        print("FAIL %s: the serial run is not as planned: %s\n%s"
              % (name, want, out[-1500:]))
        continue
    for threads in (2, 4):
        bad = [r for r in results[name, threads] if r[0] != want]
        print("%s %s -p%d: %d of %d runs agree with serial (%d errors, %d values)"
              % ("FAIL" if bad else "ok  ", name, threads,
                 len(results[name, threads]) - len(bad),
                 len(results[name, threads]), len(want[1]), len(want[3])))
        if bad:
            problems += 1
            print("  wanted %s\n  got    %s\n%s" % (want, bad[0][0], bad[0][1][-600:]))
print("RESULT", "FAIL" if problems else "PASS")
raise SystemExit(bool(problems))
