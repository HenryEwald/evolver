"""SE-FIT A5: rebuild recorded families from family.csv alone, then compare with the evidence.

  py -I check-family-csv.py PROJECT_OR_PARENT...
Reads every runs/*/family.csv below the given folders, for example the output
folder of check-predict.py. rebuild() sees only the CSV text. compare() then
opens family.json, the searches and the run folders, and must find the same
data. Edited copies of each CSV must fail, so a silent loss is detected.
"""
import csv
import io
import json
from pathlib import Path
import sys

FIELDS = ("geometry,angle,angle_unit,trace,branch,event,parameter,parameter_unit,"
          "lower,upper,lower_run,upper_run,status,reason,attempts").split(",")


def require(ok, why):
    if not ok:
        raise ValueError(why)


def rebuild(text):
    """Traces in run order, each with cases and gap-broken segments."""
    table = list(csv.reader(io.StringIO(text, newline=""), strict=True))
    require(table and table[0] == FIELDS, "header")
    traces = {}
    for cells in table[1:]:
        require(len(cells) == len(FIELDS), "ragged row")
        row = dict(zip(FIELDS, cells))
        for key in ("geometry", "angle_unit", "branch", "event", "parameter", "parameter_unit", "status", "attempts"):
            require(row[key], "missing " + key)
        require(row["trace"] in ("forward", "reverse"), "direction")
        row["angle"] = float(row["angle"])
        row["attempts"] = row["attempts"].split(";")
        ends = [row[k] for k in ("lower", "upper", "lower_run", "upper_run")]
        if row["status"] == "done":
            require(all(ends) and ends[2] != ends[3], "interval without two bounds and two runs")
            row["interval"] = float(ends[0]), float(ends[1])
            require(row["interval"][0] < row["interval"][1], "bound order")
        else:
            require(not any(ends) and row["reason"], "gap with bounds or without a reason")
            row["interval"] = None
        traces.setdefault((row["geometry"], row["trace"]), []).append(row)
    for (_, trace), rows in traces.items():
        angles = [r["angle"] for r in rows]
        require(angles == sorted(set(angles), reverse=trace == "reverse"), "angle order")
    return traces


def segments(rows):
    """Angles joined by the plot: consecutive intervals on one branch."""
    out, last = [], None
    for row in rows:
        if row["interval"]:
            if last and last["interval"] and last["branch"] == row["branch"]:
                out[-1].append(row["angle"])
            else:
                out.append([row["angle"]])
        last = row
    return out


def compare(traces, folder):
    """Schedule, rows, attempts and endpoint runs agree with the saved evidence."""
    record = json.loads((folder / "family.json").read_bytes())
    spec = json.loads((folder / "family-spec.json").read_bytes())
    angles = [float(a) for a in spec["angles"]]
    wanted = {"forward": [angles], "reverse": [angles[::-1]], "both": [angles, angles[::-1]]}[spec["traces"]]
    require([[r["angle"] for r in rows] for rows in traces.values()] == wanted, "schedule")
    require(all(geometry == spec["geometry"] for geometry, _ in traces), "geometry")
    rows = [r for trace in traces.values() for r in trace]
    require(len(rows) == len(record["rows"]), "row count")
    for row, saved in zip(rows, record["rows"]):
        for key in ("geometry", "trace", "branch", "status", "attempts"):
            require(row[key] == saved[key], key)
        require(row["reason"] == (saved.get("reason") or ""), "reason")
        require(row["angle"] == float(saved["angle"]) and row["angle_unit"] == spec["angle_unit"], "angle")
        require((row["event"], row["parameter"], row["parameter_unit"])
                == (record["event"] + ": " + record["event_definition"], record["parameter"], record["units"]["bond"]), "event or parameter")
        interval = (float(saved["lower"]), float(saved["upper"])) if saved["lower"] is not None else None
        require(row["interval"] == interval, "interval")
        attempts, probes = [], {}
        for search in dict.fromkeys(a.split("/")[0] for a in row["attempts"]):
            result = json.loads((folder.parent / search / "limit-search.json").read_bytes())
            require(result["spec"]["family"]["case"] == saved["case"], "attempt of another case")
            attempts += [f"{search}/{a['attempt_id']}" for a in result["attempts"]]
            probes.update((p["run_id"], p) for p in result["probes"])
        require(row["attempts"] == attempts, "attempt references")
        if interval:
            for run, bound in zip((row["lower_run"], row["upper_run"]), interval):
                require(run in probes and float(probes[run]["bond"]) == bound, "endpoint run")
                require((folder.parent / run / "solved.dmp").is_file(), "endpoint artifacts")


def refused(text, folder):
    try:
        compare(rebuild(text), folder)
    except ValueError:
        return True
    return False


def edits(text):
    """One changed cell for every column of every row, plus lost and swapped rows."""
    table = list(csv.reader(io.StringIO(text, newline="")))
    def write(rows):
        out = io.StringIO(newline="")
        csv.writer(out).writerows(rows)
        return out.getvalue()
    require(rebuild(write(table)) == rebuild(text), "rewriting changed the CSV")
    for i in range(1, len(table)):
        yield f"row {i} lost", write(table[:i] + table[i + 1:])
        for j, name in enumerate(FIELDS):
            row = list(table[i])
            row[j] = {"trace": "reverse" if row[j] == "forward" else "forward"}.get(name, row[j] + "9")
            yield f"row {i} {name}", write(table[:i] + [row] + table[i + 1:])
    if len(table) > 2:
        yield "rows swapped", write([table[0], table[2], table[1], *table[3:]])


files = sorted({f for root in sys.argv[1:] for f in Path(root).resolve(strict=True).rglob("family.csv")})
require(files, "no family.csv found")
both_with_gap = 0
for file in files:
    text = file.read_bytes().decode("utf-8")
    traces = rebuild(text)
    compare(traces, file.parent)
    count = 0
    for name, edited in edits(text):
        require(refused(edited, file.parent), "edit not detected: " + name)
        count += 1
    print(f"PASS {file.parents[2].name}: {count} edits refused")
    for (geometry, trace), rows in traces.items():
        gaps = [(r["angle"], r["reason"]) for r in rows if not r["interval"]]
        print(f"  {geometry} {trace}: {[(r['angle'], r['interval']) for r in rows]} segments {segments(rows)} gaps {gaps}")
        for i in range(1, len(rows) - 1):
            if not rows[i]["interval"] and rows[i - 1]["interval"] and rows[i + 1]["interval"]:
                ends = {rows[i - 1]["angle"], rows[i + 1]["angle"]}
                require(not any(ends <= set(s) for s in segments(rows)), "segment crosses the gap")
                both_with_gap += len(traces) == 2
print(f"{len(files)} families, {both_with_gap} middle gaps in two-trace families")
