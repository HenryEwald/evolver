# Fix round1: propagate regression-runner failure

The review finding was correct: invoking a PowerShell script with & allows
control to resume after that script's exit 1. gates.ps1's unconditional exit 0
could therefore hide a runner failure. The wrapper now initializes LASTEXITCODE
to zero before invocation and exits with the runner's LASTEXITCODE afterward.
Initialization handles the runner's successful path, which returns normally
without an explicit exit, even if a stale exit code was present beforehand.

The only existing file corrected is commands/gates.ps1. Product source and
all original raw route outputs remain unchanged. The original successful route
summaries already record actual GUI process exits of zero; this fix verifies
the wrapper's propagation contract and does not replace or repeat those gates.

Bounded controls reproduce the actual PowerShell script-call behavior. The
verification harness copies the wrapper, substitutes only the runner call with
a failure or success fixture, redirects evidence to distinct control folders,
and seeds LASTEXITCODE=75. The failure fixture uses exit 1, matching the real
runner's failure path. The success fixture returns without an explicit exit,
matching its normal path. Each child PowerShell retains Process.Handle and
has a 15-second wait bound. No GUI, engine, tracing or debugger is launched.

| Control | Runner expected | Before actual wrapper | After actual wrapper |
| --- | --- | --- | --- |
| Failure script uses exit 1 | 1 | 0: bug reproduced | 1: propagated |
| Success script returns normally | 0 | 0 | 0: propagated, stale75 cleared |

The before/after harness commands both returned zero because every observation
matched its stage's expectation. before-results.json explicitly records the
failure as PropagatesRunner=false; after-results.json records both true.
Exact fixture/wrapper hashes, arguments, expected/actual exits, stdout/stderr,
controlled wrapper copies and summaries are retained in this directory.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File planning/fluid/validation/R7-fixes/task63c/source-fix/fix-round1/verify-wrapper.ps1 -State before
powershell.exe -NoProfile -ExecutionPolicy Bypass -File planning/fluid/validation/R7-fixes/task63c/source-fix/fix-round1/verify-wrapper.ps1 -State after
```

The before command is recorded historical evidence against the original wrapper;
it should not be replayed against the corrected wrapper expecting the old bug.
No full matrix, already-passing product route/unit/native gate or stopped helper
was repeated. Original heap-writer localization, independent review and final
113-route checkpoint remain pending. The separate minor preserve.ps1 audit
finding is deferred by the controller and was not changed here.

The updated source-fix/staged-blob-sha-audit.json checks exact bytes for existing
and newly staged artifacts, excluding only its own manifest. Its self-blob is
checked separately after staging. Prior raw transcripts remain unnormalized;
the original 222 source/copy SHA records and 45-file trailing-whitespace report
remain intact. README/helper-source diff checks pass; original raw-whitespace
limitations are unchanged. No Git config was changed.

Default full staged diff-check reports preserved CRLF ends in the new raw
control copies/JSON and updated audit metadata (exit 2). Authored wrapper,
fixture/harness scripts and this README pass their scoped diff-check (exit 0).
A command-local cr-at-eol whitespace setting accepts those existing line ends
and the full staged check passes (exit 0); this changes no bytes or Git config.
Exact results and outputs are in diff-check-results.json and *diff-check.txt.
