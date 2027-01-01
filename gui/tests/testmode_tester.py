"""Local testloop client for crash capture and the dark-theme card dry run."""

import json
import os
from pathlib import Path
import subprocess
import sys


def rpc(process, request_id, method, params):
    message = {"jsonrpc": "2.0", "id": request_id, "method": method, "params": params}
    process.stdin.write(json.dumps(message) + "\n")
    process.stdin.flush()
    for line in process.stdout:
        reply = json.loads(line)
        if reply.get("id") == request_id:
            return reply["result"]
    raise RuntimeError("relay closed before the reply")


def dark_theme(process):
    request_id = 3

    def tool(name, arguments):
        nonlocal request_id
        request_id += 1
        response = rpc(process, request_id, "tools/call", {"name": name, "arguments": arguments})
        assert not response.get("isError"), response
        return response["structuredContent"]

    listed = rpc(process, 2, "tools/list", {})["tools"]
    assert "ui_capture" not in {entry["name"] for entry in listed}
    guide = rpc(process, 3, "resources/read", {"uri": "evolver://guide/testing"})
    assert "Run one workflow card" in guide["contents"][0]["text"]
    described = tool("tool_describe", {"tools": ["ui_capture"]})
    assert described["loaded"] == ["ui_capture"]
    state_args = {"session": "gui", "fields": ["counts", "energy", "revision"]}
    before = tool("state_get", state_args)
    assert int(before["counts"]["facets"]) > 0, before
    images = {}
    findings = []
    for scheme in ("light", "dark"):
        capture = tool("ui_capture", {"target": "window", "theme": scheme})
        assert 0 < max(capture["width"], capture["height"]) <= 1024, capture
        images[scheme] = Path(capture["path"]).read_bytes()
        assert images[scheme].startswith(b"\x89PNG\r\n\x1a\n")
        findings.extend((scheme, capture["path"], row) for row in capture["findings"])
    assert images["light"] != images["dark"], "theme captures must differ"
    assert tool("state_get", state_args) == before, "capture changed engine state"
    notes = f"Two native PNGs. {len(findings)} automated findings to review. The engine state stayed unchanged."
    report_ids = []
    if findings:
        scheme, capture_path, row = findings[0]
        result = tool("issue_record", {
            "target": row["object_path"], "kind": "layout", "triage": "unconfirmed", "card": "dark-theme",
            "capture": capture_path, "observed": f"{scheme} capture reported {row['kind']}",
            "expected": "In card dark-theme: Labels remain readable in both themes.",
            "repro_steps": ["Open cube.fe in Evolve.", f"Capture the Evolve window in the {scheme} theme.",
                            f"Inspect {row['object_path']} in the capture."],
        })
        report_ids.append(result["id"])
    summary = tool("session_summary", {"done": ["Captured and compared the light and dark Evolve window."], "notes": notes})
    assert summary["posted"] and summary["recorded"] == report_ids, summary
    workspace = Path(os.environ["EVOLVER_TEST_PROFILE"]) / "workspace"
    (workspace / "dark-theme-dry-run.json").write_text(json.dumps({
        "card": "dark-theme", "checks": ["embedded guide", "two bounded native PNGs", "state unchanged", "session summary"],
        "findings": len(findings), "recorded": report_ids,
    }, indent=2), encoding="utf-8")


def main():
    repo = Path(__file__).resolve().parents[2]
    relay = os.environ.get("EVOLVER_TEST_MCP") or str(repo / "bin" / "evolver-mcp.exe")
    command = [relay, "--mode", "attach",
               "--attach", os.environ["EVOLVER_GUI_PID"], "--client", "testloop-fixture"]
    if sys.argv[1:] == ["dark-theme"]:
        command.extend(["--profile", "lean"])
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True) as process:
        try:
            initialized = rpc(process, 1, "initialize", {
                "protocolVersion": "2025-11-25", "capabilities": {},
                "clientInfo": {"name": "testloop-fixture", "version": "1"},
            })
            assert "Test mode" in initialized["instructions"]
            if sys.argv[1:] == ["dark-theme"]:
                dark_theme(process)
            else:
                response = rpc(process, 2, "tools/call", {"name": "ui_snapshot", "arguments": {"limit": 20}})
                assert not response.get("isError"), response
                if sys.argv[1:] == ["hang"]:
                    # The GUI thread blocks once the first call is answered;
                    # this call waits on it, as a tester does during a hang.
                    rpc(process, 3, "tools/call", {"name": "ui_snapshot", "arguments": {"limit": 1}})
        finally:
            process.stdin.close()
            try:
                process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                process.terminate()
                process.wait(timeout=5)
    return 0


if __name__ == "__main__":
    sys.exit(main())
