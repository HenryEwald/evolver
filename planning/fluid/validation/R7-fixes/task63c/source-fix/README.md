# Task 63c: display-entry verifier owner shutdown

The verifier previously returned after the active engine reached NO_MODEL,
while that engine's process and socket were still live. main then called
app.exit, bypassing the normal Shell close/requestExit/pumpExit shutdown.
Pinned Qt 6.8.3 ownership and destructor ordering establish a conditional
socket callback into expired Engine values. Normal interactive shutdown drains
the engine while those values remain alive.

The only product change is gui/verify_displayentry.cpp. It stops and waits for
the active engine after the original model-close and disabled-control checks,
retains the independent engine cleanup, and asserts both engines finished
without failure. The existing checks-file error return also stops and waits
for its active engine before retaining return 2. The wait remains bounded at
30 seconds. No Engine, bridge, protocol, src, public API or UI change was made.

The original heap-corrupting writer has not been localized. Earlier corruption
detectors include paths before Engine child cleanup. This is a verified owner
lifecycle correction, with targeted results only; the complete final 113-route
checkpoint and independent review remain pending.

## Results

All runs used the normal pinned GUI binary, hardware NVIDIA GeForce RTX 4080
SUPER, off-desktop windows, QT_SCALE_FACTOR=1 and Retry=0. The native desktop
DPR remains the brief's 1.5; no software renderer or debugger was used.

| Gate | Checks | Actual GUI/process exit |
| --- | --- | --- |
| Red display-entry, assertions before cleanup | 90/91; only active-engine finished failed | 1 |
| Green display-entry serial | 91/91 | 0 |
| Original eight-route neighborhood, Parallel=4 | 547/547 across eight routes | Every route 0 |
| session / session-files | 77/77 and 70/70 | Both 0 |
| checks.open error path, existing regular file | Expected-error validation; no second engine created | Expected and actual 2 |
| Full GUI units, exactly once | 90 suites, 2805 checks | 0 |
| Native CLI smoke | Energy 6 -> 4.90465376266204 | 0 |

original-assertions-audit.json confirms all 89 original display-entry assertion
lines remain identical in red, serial green and neighborhood green evidence.
Both green lifecycle assertions additionally require !failed. The red and each
green attempt use distinct build output directories. Regression runner retains
Process.Handle before waiting; summary exit fields are actual process exits.
No normal-build abnormal exit occurred and no retry was run.

Both final builds used --parallel 2. GUI was built with Qt 6.8.3/GCC 13.1.0
in build-21-gui; engine/CLI used TDM-GCC 10.3.0 in build-native. Native hashes
match the unchanged baseline. The unit hash also remains unchanged.

| Binary | Final SHA-256 |
| --- | --- |
| GUI | 833D38527B9DC34C92AAED1648B6E4E6C1BCA2B1A22FF5C07A3B2E5C73380858 |
| Unit | FD420E960E0158820A8021050018B9F8693EC8D54ED05E557187D8A86602ACF7 |
| Engine | AA0608CCA3EAEB00AA0C0B75DD958C0D7842D22C7BDA2ADFBED4B5F855E91FC3 |
| CLI | D1F94FFE25383B47891D5894B43EDB96521AE5DB01FD1656F654C4D4A91A44CA |

pinned-qt-existing-evidence.json copies prior safe metadata showing deployed
Qt6Gui/Qt6Widgets hashes equal the installed pinned kit. No kit/dependency or
cache was changed. red-gui-hash.json records the distinct red binary.

## Commands and byte preservation

Run recorded scripts from the repository root in PowerShell 5.1. red.ps1 is
the recorded red-stage command, before the implementation; it must not be
replayed as a retry against the corrected source.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File planning/fluid/validation/R7-fixes/task63c/source-fix/commands/red.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File planning/fluid/validation/R7-fixes/task63c/source-fix/commands/build-final.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File planning/fluid/validation/R7-fixes/task63c/source-fix/commands/gates.ps1 -Phase serial
powershell.exe -NoProfile -ExecutionPolicy Bypass -File planning/fluid/validation/R7-fixes/task63c/source-fix/commands/gates.ps1 -Phase neighborhood
powershell.exe -NoProfile -ExecutionPolicy Bypass -File planning/fluid/validation/R7-fixes/task63c/source-fix/commands/gates.ps1 -Phase owners
powershell.exe -NoProfile -ExecutionPolicy Bypass -File planning/fluid/validation/R7-fixes/task63c/source-fix/commands/error-path.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File planning/fluid/validation/R7-fixes/task63c/source-fix/commands/units-smoke.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File planning/fluid/validation/R7-fixes/task63c/source-fix/commands/preserve.ps1
```

Wrapper invocations capture each command exit under this directory. The error
path records its arguments, cached-handle exit, bounded completion, unchanged
regular-file SHA and absence of checks.txt. The source orders its only return
before independent-engine construction; that path cannot create the second
engine. stderr/stdout are preserved unchanged.

raw/ contains byte copies of 222 fresh route files. source-copy-sha-audit.json
records source and copy SHA-256 equality for every file. The staged-blob SHA
audit compares staged bytes with working files, excluding its own manifest to
avoid a recursive hash; that manifest is checked separately after staging.
Raw trailing whitespace is retained in 45 files and listed separately in
raw-whitespace-audit.json. Source and this README pass git diff --check.
Staging uses command-local core.autocrlf=false without changing Git config.

Previous diagnostics and stopped tracing helpers outside source-fix remain
local, immutable and unstaged. Their session safety block is retained: no
helper was read, executed or committed, and no tracing, registry/PageHeap,
debugger or instrumented run was restarted. Local provenance remains in
.sdd/redesign/task-63c-report.md and task-63c-source-report.md; these excluded
reports are not required to read the results preserved here.
