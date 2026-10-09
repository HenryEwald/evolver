"""Preserve validated bytes and disclose scoped versus standard whitespace checks."""
import gzip
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import zipfile
sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[4]
BASE = "b03346911c3803931f69326e18afc717b7eeb446"


def sha(data):
    return hashlib.sha256(data).hexdigest()


def git(*args):
    return subprocess.run(["git", *args], cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.PIPE)


if sys.argv[1:] == ["--archive"]:
    files = [f for f in HERE.iterdir() if f.is_file() and f.suffix in {".txt", ".fe", ".evfd", ".cmd", ".json"}
             and not f.name.startswith(("validated-", "diff-check", "archive-validation", "generated-whitespace"))]
    with zipfile.ZipFile(HERE / "validated-original-bytes.zip", "w", zipfile.ZIP_DEFLATED) as archive:
        for file in sorted(files):
            archive.writestr(file.name, file.read_bytes())
elif sys.argv[1:] == ["--check"]:
    manifest = {}
    with zipfile.ZipFile(HERE / "validated-original-bytes.zip") as archive:
        assert archive.testzip() is None
        for name in archive.namelist():
            original = archive.read(name)
            assert original == (HERE / name).read_bytes(), name
            path = (HERE / name).relative_to(ROOT).as_posix()
            staged = git("show", ":" + path)
            assert staged.returncode == 0, staged.stderr
            manifest[name] = dict(validated_original_sha256=sha(original), staged_blob_sha256=sha(staged.stdout),
                                  git_staged_bytes_differ=original != staged.stdout)
    (HERE / "validated-original-bytes.json").write_text(json.dumps(manifest, indent=2) + "\n")
    original_manifest = json.loads((HERE.parent / "validated-original-bytes.json").read_text())
    original_archive_hash = original_manifest.pop("archive_sha256")
    assert sha((HERE.parent / "validated-original-bytes.zip").read_bytes()) == original_archive_hash
    with zipfile.ZipFile(HERE.parent / "validated-original-bytes.zip") as archive:
        assert archive.testzip() is None
        assert set(archive.namelist()) == set(original_manifest)
        for name, data in original_manifest.items():
            assert sha(archive.read(name)) == data["validated_original_sha256"], name
    for name, expected in json.loads((HERE / "provenance.json").read_text()).items():
        file = ROOT / "build-native/bin/evolver.exe" if name == "CLI" else HERE / name
        assert sha(file.read_bytes()) == expected, name
    for file in HERE.glob("*.fe"):
        header = re.search(rb"sha256 ([0-9a-f]{64})", file.read_bytes())
        assert header and header[1].decode() == sha(file.with_suffix(".evfd").read_bytes()), file.name
    summary = (f"PASS new archive CRC/member bytes/hashes/index normalization: {len(manifest)} members; "
               f"{sum(v['git_staged_bytes_differ'] for v in manifest.values())} normalized by Git\n"
               f"PASS immutable original archive CRC/all {len(original_manifest)} member hashes\n"
               "PASS new CLI/input provenance and both design-header hashes\n")
    (HERE / "archive-validation.txt").write_text(summary)
    print(summary, end="")
    prefix = HERE.relative_to(ROOT).as_posix()
    raw = sorted(prefix + "/" + f.name for f in HERE.glob("*.txt"))
    generated = sorted(prefix + "/" + f.name for f in HERE.glob("*.fe"))
    standard = git("diff", "--cached", BASE, "--check")
    generated_check = git("diff", "--cached", BASE, "--check", "--", *generated)
    scoped = git("diff", "--cached", BASE, "--check", "--", ".", *[":(exclude)" + p for p in raw + generated])
    with gzip.open(HERE / "diff-check-standard.txt.gz", "wb") as out:
        out.write(standard.stdout + standard.stderr)
    (HERE / "generated-whitespace-check.txt").write_bytes(generated_check.stdout + generated_check.stderr)
    (HERE / "diff-check-scoped.txt").write_bytes(scoped.stdout + scoped.stderr)
    result = dict(base=BASE, standard_exit=standard.returncode, generated_exit=generated_check.returncode,
                  scoped_exit=scoped.returncode, exact_raw_exclusions=raw, exact_generated_exclusions=generated)
    (HERE / "diff-check.json").write_text(json.dumps(result, indent=2) + "\n")
    assert standard.returncode == 2 and generated_check.returncode == 2 and scoped.returncode == 0, result
    print("Standard raw/generated whitespace FAIL(2); generated emitter EOF FAIL(2); scoped code/harness/docs/design JSON PASS(0)")
else:
    raise SystemExit("Use --archive, stage task files, then --check")
