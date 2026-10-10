import hashlib
import json
import pathlib
import subprocess

root = pathlib.Path(__file__).resolve().parent
repo = pathlib.Path.cwd()
results = []
for directory in sorted(root.glob("raw-*")):
    for path in sorted(directory.rglob("*")):
        if not path.is_file():
            continue
        relative = path.relative_to(repo).as_posix()
        oid = subprocess.check_output(["git", "rev-parse", ":" + relative]).strip()
        staged = subprocess.check_output(["git", "cat-file", "blob", oid.decode("ascii")])
        file_hash = hashlib.sha256(path.read_bytes()).hexdigest()
        staged_hash = hashlib.sha256(staged).hexdigest()
        results.append({"path": relative, "copy_sha256": file_hash,
                        "staged_sha256": staged_hash, "verified": file_hash == staged_hash})

payload = {"files": len(results), "all_verified": all(row["verified"] for row in results),
           "results": results}
(root / "staged-raw-integrity.json").write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
print(f"{len(results)} raw files verified against exact staged blob bytes; all_verified={payload['all_verified']}")
raise SystemExit(0 if payload["all_verified"] else 1)
