"""Read-only cross-check of native G-2 searches, including --finished-retry ROUTE."""

import hashlib
import json
from pathlib import Path
import re
import sys


def require(condition, detail):
    if not condition:
        raise ValueError(detail)


def verify(path, digest):
    require(hashlib.sha256(path.read_bytes()).hexdigest() == digest, path)


def audit(route, retry, results_logs=False, finished=False):
    stopped = retry and not finished
    checks = (route / "checks.txt").read_text(encoding="utf-8-sig").splitlines()

    def passed(message):
        require("PASS " + message in checks, message)

    require(checks[-1] == "ROUTE-EXIT 0" and not any(
        line.startswith("FAIL") for line in checks), route)
    reports = list(route.glob("limit-search-*/runs/*/limit-search.json"))
    if finished:   # the route's family checks also leave cancelled searches
        report, = [p for p in reports if json.loads(p.read_bytes()).get("qualified")]
    elif retry:
        report, = reports
    else:
        exported = json.loads((route / "g2.json").read_bytes())
        report, = [p for p in reports if p.parent.name == exported["search_id"]]
        require(exported.pop("artifacts")[0]["uri"] == report.resolve().as_uri(), report)
    result = json.loads(report.read_bytes())
    require(result["search_id"] == report.parent.name, report)
    require(result["qualified"] is (not stopped), "qualification")
    require(result["state"] == ("cancelled" if stopped else "done"), "terminal state")
    spec = json.loads((report.parent / "spec.json").read_bytes())
    require(spec == result["spec"], "frozen spec")
    compact = json.dumps(spec, sort_keys=True, separators=(",", ":"), ensure_ascii=False)
    require(hashlib.sha256(compact.encode()).hexdigest() == result["spec_sha256"], "spec digest")
    expected = {f"p{i:02}.a1" for i in range(5 if stopped else 7)}
    if retry:
        expected.add("p03.a2")
    for key in ("attempts", "probes"):
        require(sorted(row["attempt_id"] for row in result[key]) == sorted(expected), key)
    rows = {p["attempt_id"]: p for p in result["probes"]}
    require(len({p["run_id"] for p in rows.values()}) == len(expected), "run reuse")
    # Initial endpoints can complete in either order.
    schedule = {"p00": ("-1", "below"), "p01": ("1", "above"), "p02": ("0", "below"),
                "p03": ("0.5", "above"), "p04": ("0.25", "below"),
                "p05": ("0.375", "below"), "p06": ("0.4375", "above")}
    for attempt in result["attempts"]:
        key = attempt["attempt_id"]
        row = rows[key]
        probe = key.split(".")[0]
        bond, side = schedule[probe]
        require(row["probe"] == probe and row["bond"] == bond, key)
        run = row["run_id"]
        require(re.fullmatch(r"\d{8}-\d{6}-\d+", run), key)
        folder = report.parent.parent / run
        require(attempt["charged_s"] == row["seconds"] >= 0, key)
        if (retry and key == "p03.a1") or (stopped and key == "p04.a1"):
            failed = key == "p03.a1"
            require(attempt["status"] == ("failed" if failed else "cancelled")
                    and attempt["retryable"] is failed
                    and row["verdict"] == ("worker_exit" if failed else "stopped")
                    and row["stage_log"][-1]["stage"] == "solve"
                    and not row.get("side"), key)
            failure = json.loads((folder / "failure.json").read_bytes())
            require(failure["run_id"] == run and failure["stage_log"] == row["stage_log"]
                    and failure["retryable"] is failed and failure["stage"] == "solve"
                    and failure["attempt_log_sha256"] == row["attempt_log_sha256"], key)
            verify(folder / "attempt-log.txt", row["attempt_log_sha256"])
            if failed:
                replacement = rows["p03.a2"]["provenance"]
                verify(folder / "model.fe", replacement["datafile_sha256"])
                verify(folder / "run.cmd", replacement["commands_sha256"])
            continue
        require(attempt["status"] == "completed" and row["delivery"] == "accepted" and row["side"] == side
                and row["convergence_known"] and row["converged"], key)
        if retry or results_logs:
            verify(folder / "transcript.txt", row["transcript_sha256"])
        proof = row["provenance"]
        require(proof["spec_sha256"] == result["spec_sha256"], key)
        for name, field in (("model.fe", "datafile"), ("run.cmd", "commands"),
                            ("solved.dmp", "dump")):
            verify(folder / name, proof[field + "_sha256"])

    interval = result["last_supported" if stopped else "bracket"]
    bounds = (("p02.a1", "0"), ("p03.a2", "0.5")) if stopped else (
        ("p05.a1", "0.375"), ("p06.a1", "0.4375"))
    for (key, bond), end, side in zip(bounds, ("lower", "upper"), ("below", "above")):
        row = rows[key]
        require(interval[end + "_run"] == row["run_id"] and row["side"] == side
                and interval[end] == row["bond"] == bond, end)
    require(interval["width"] == ("0.5" if stopped else "0.0625"), "width")
    if retry:
        require(rows["p03.a2"]["retry_verified"], "replacement")
        passed("active solve p04.a1")
        for key in ("p03.a1", "p03.a2"):
            passed(f"selected verified log {key} {rows[key]['run_id']}")
        if stopped:
            require(rows["p04.a1"]["delivery"] == "stale", "Stop")
            passed("next solve active through inspection")
            passed("Stop leaves live design unchanged")
        else:
            passed("seven successful probes after one worker exit")
            passed("G-2 bounds link successful runs")
            passed("completed retry leaves live design unchanged")
    else:
        require(exported == result, "export differs from persisted report")
        for field in ("mesh_resolution", "hessian"):
            require(result[field].startswith("not_evaluated"), field)
        for screen in ("03", "03-reopened"):
            for theme in ("dark", "light"):
                prefix = f"{screen}-{theme} "
                passed(prefix + "verified reload")
                for key, _ in bounds:
                    for name in ("model.fe", "solved.dmp"):
                        passed(prefix + f"verified read-only {name} {rows[key]['run_id']}")
                    if results_logs:
                        passed(prefix + f"verified read-only transcript.txt {rows[key]['run_id']}")
        if results_logs:
            passed("Worker log unavailable.")
            passed("Worker log verification failed.")
            passed("restore private transcript")
            # The post-orbit search has its own workers and a narrower spec.
            replay, = [p for p in reports if p != report]
            other = json.loads(replay.read_bytes())
            require(other["qualified"] is True and other["state"] == "done"
                    and other["search_id"] == replay.parent.name, replay)
            require(len(other["probes"]) == 2, "post-orbit probes")
            seen = {row["run_id"] for row in rows.values()}
            for (key, bond), end in zip(bounds, ("lower", "upper")):
                probe, = [p for p in other["probes"] if p["bond"] == bond]
                run = probe["run_id"]
                require(re.fullmatch(r"\d{8}-\d{6}-\d+", run) and run not in seen
                        and other["bracket"][end + "_run"] == run
                        and probe["delivery"] == "accepted"
                        and probe["extreme"] == rows[key]["extreme"], end)
                seen.add(run)
                verify(replay.parent.parent / run / "transcript.txt", probe["transcript_sha256"])
        passed("edit marks unchanged report historical")
        passed("undo restores current design")
        passed("no live model revision change")
    print(report.parent.name, result["state"], len(rows), interval)


if __name__ == "__main__":
    _, first, qualified = sys.argv
    if first == "--finished-retry":
        audit(Path(qualified), True, finished=True)
    elif first == "--results-logs":
        audit(Path(qualified), False, results_logs=True)
    else:
        audit(Path(first), True)
        audit(Path(qualified), False)
