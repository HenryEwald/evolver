# Current release index

Version 2, 2026-12-17. Architecture review card R3, branch `architecture-review`.
Version 2 adds the interim candidate 2 (below); the tables after it are
candidate 1 and stay as recorded.

This file is the one current record of what the release candidate is, what
was run on it, and what is still open. Older counts in
[the release checklist](release-checklist.md), `gui/ARCHITECTURE.md` and
[STATUS](STATUS.md) are historical results of earlier candidates and keep
their dates:

| Count | Date | Meaning |
|---|---|---|
| 94 routes | 2026-10-04 | Phase 24 distribution matrix, accepted under D-140 |
| 107 routes | 2026-10-06 | FM7 package refresh after the viewport and fluid plans |
| 175 routes | 2026-12-12 | D-273 inventory used by R1 and R2 |
| 176 routes | 2026-12-17 | This candidate (181 declared = 176 matrix + 2 alias + 1 child + 2 harness) |

## Authority

The engine is the numerical authority. A result below certifies only the
executables with the hashes listed here; any later executable change
invalidates it (R3 step 4). Evidence: [R3 checks](validation/architecture-r3/checks.txt).
Raw logs stay untracked under `build-r3/logs/` and `build-r3/matrix/`.

Release decision and external publishing are separate from this record.
Nothing was published, tagged, uploaded or installed.

## Candidate

Source frozen at `f60a497b`. Commit `4ea9f097` changes only `test_mcp.py`,
the ledger and `coverage-operational.md`. `src/` is unchanged since
`75933a6e`.

| File | sha256 |
|---|---|
| evolver-gui.exe | f89a62ae78576403a546565386948cad4a1da99ee88f0ad72105301b91fa1f6a |
| evolver-gui-unit.exe | b6d0b2a64cda969f3bd2d9c8af3e12c8bed1662b9480eaf35a6be384e7429108 |
| evolver-mcp.exe | 65169a4a5ae2e1f838bca9fed536dc1b4235d5e6d0b28cf82d6684a23cb39f75 |
| evolver-cadimport.exe | 3042253d44668030260a9c24fa05b521bf44243aeadff7ad96d57baf84bf6778 |
| evolver-engine.exe | d7e596741ffbf79b3d3d4fd5ab1379ad27a94f9233890ddce6a20ed044a81cf3 |
| evolver.exe | 7c5a3cfe3b054cda631c1aaaf2904796eff943b51afdc4516cbd43b314311414 |
| SurfaceEvolver-2.70a-win64-setup.exe | 4fc2b2331fa55f6dc9716ef7b283998ab1070092a4317886b2a89d80aa69b56a |

Kits: Qt 6.8.3 with MinGW-w64 GCC 13.1.0 (`build-r3`, MCP and OCCT 7.8.1
CAD helper on); TDM-GCC 10.3 for engine and CLI (`build-native`). Host:
Windows 11 Home x64, NVIDIA RTX 4080 SUPER, desktop OpenGL, scale 1.5.
Staged files and repo `bin/` copies are `cmp` equal to the tested
executables.

## Interim candidate 2 (source `b8fb9f5a`)

Rebuilt in a fresh `build-r3` (candidate 1 tree kept as `build-r3-c1`) at
`b8fb9f5a`, which adds the FIX-133, FIX-134, FIX-136, FIX-137 and FIX-121
route and wording fixes. Engine and CLI unchanged (`build-native`, hashes as
in candidate 1). Phase 2 step 4 rebuilds once more after later fixes, so
this candidate is interim.

| File | sha256 |
|---|---|
| evolver-gui.exe | ff54317f3e581cbf33b3c621be03da3bd002c9a880b32c66768d2ee78a345704 |
| evolver-cadimport.exe | 0bd210cffa4a2bc3320af13b87cc7f7a1a75f7115d0f028276850335099e9d6c |
| SurfaceEvolver-2.70a-win64-setup.exe | c5224ad1b4bbaf5783a7e2bc94227efb026bcb2f299fd65ab3750907f33374a8 (50076166 bytes, 213 staged files) |

| Check | Result |
|---|---|
| evolver-gui-unit | 426 suites, 14469 passed, 0 failed |
| Python MCP test_mcp.py | RESULT PASS, 11 groups (moments group 9 passes with the FIX-133 hint) |
| second-order, memory-diagnostics, optional-builds, evolve-start | 344/344, 109/109, 58/58, 13/13 (FIX-134 fixed) |
| agent-attach | 81/81 |
| section | 62/63 (slider residual, fixed after this candidate: FIX-132) |
| fluid-vanes | 259/266: ZV3 isolation now passes (FIX-136). FAIL: the two W4 ring ERROR 5883 lifecycle checks and three scale totals (same as the base build), one ZV3 event-loop gap of 131 ms while builds ran at idle priority on the same host, and "ZV3 Results keyboard focus visible" (passed in the three earlier runs; recheck in the final matrix) |
| Staged GUI `--verify-package` (stage folder, Windows-only PATH, no EVOLVERPATH) | RESULT PASS 25 checks (FIX-137 fixed); energy after g 5 5.1124931277273991 |

Evidence untracked: `build-r3/routes2/`, `build-r3/pkgtest-s43/`,
`build-r3/package/build.txt`. Installer lifecycle on a clean account not
run (user step).

## Results on these executables

| Check | Result |
|---|---|
| CLI smoke | pass |
| evolver-gui-unit | 426 suites, 14469 passed, 0 failed |
| Protocol CTest; test_real_engine.py | 2/2; 58 pass |
| 24-numerical.py | 9 fixtures pass, tolerance 0 at 17 digits |
| Python MCP test_mcp.py | 11/11 after the test fix in 4ea9f097 (FIX-133) |
| test_recover_cli.py, test_replay.py | pass |
| Coverage, final-post63c tally | authoring 77/77, operational 218/218 |
| Package stage | 213 files, CAD component 28 files, version 2.70a / 2.70.0.0 |
| Staged evolver-cli.cmd, foreign directory, no EVOLVERPATH | cube.fe opens by name, g 10 runs, exit 0 |
| Full matrix, 176 routes, `-Retry 0 -Parallel 2` | 143 PASS, 33 FAIL, 0 FLAKY, 10389 s; session and startup pass. Every FAIL is classified below |

## Exceptions

- Installer lifecycle (selftest.ps1 clean install, launch from another
  directory, upgrade, uninstall, leftover audit) not run: it needs a clean
  Windows account with no per-user install, and the user's installation must
  not be removed. D-140 cannot certify this candidate. The R3 exit is
  therefore not met.
- test_regime_schema.py not run: `jsonschema` is not installed.
- build.txt in the package says "working tree modified: yes"; the
  modification is the three non-executable files of `4ea9f097`.
- Matrix FAIL routes on this branch, each pre-existing:
  - Fixed on main after this branch's base `75933a6e` (stabilization S01-S13, not merged here):
    ide-port-strings, -references, -integrands, -element-values,
    -element-flags, -attributes, -quantity-methods, -selectors,
    -element-ops, -arrays, -targets, -output, -file-commands and
    -physical-settings (2.70a migration items open in
    `validation/engine-270/checks.txt`); display, display-entry, section
    (FIX-132) and sketch (S12); ui-sweep `model.new_facet` (S10).
  - FIX-134 History anchor dump in compared output or History counts:
    second-order, memory-diagnostics, optional-builds, evolve-start.
  - FIX-135 ui-sweep `delete edges` engine ERROR 2480.
  - Ledger entries already open: visual-styles FIX-097, motion FIX-097 and
    FIX-100, fluid-multiphase FIX-105, design-interaction FIX-115,
    fluid-walls FIX-108, channel-physics FIX-107, qa-pairwise FIX-015 and
    FIX-112, visual-overhaul FIX-123; workspace-visual Apply focus check,
    the same 230/231 as `validation/architecture-f/checks.txt`.
  - FIX-136 fluid-vanes 244/266: 19 ZV3 isolation checks compared
    snapshot fields that a same-revision element read changes (route fixed
    after the candidate; PID, revision, energy and model were unchanged);
    two lifecycle checks fail on W4 ring ERROR 5883, the same on the base
    build (pre-existing). The single 143 ms event-loop gap did not recur in
    the diagnosis run (max 84 ms).
- Staged GUI package self-test (`--verify-package`, the call selftest.ps1
  makes) fails 25 checks with the candidate: FIX-137, the self-test sends
  cube.fe as a command at the file-name prompt. The base build fails the same
  way. Fixed in the self-test after the candidate; the staged package with
  the rebuilt GUI passes 25/25. The installer lifecycle therefore needs a
  rebuilt candidate GUI.
- After the candidate, repo `bin/evolver-gui.exe` holds the build-arch GUI
  with the FIX-136 and FIX-137 route fixes (sha256 02062fa0...5a4f), not the
  candidate GUI; the candidate GUI stays in `build-r3/gui/bin` and the
  package.
- Release receipt: [receipt](validation/architecture-r3/receipt.txt), written
  after `release-receipt.ps1` read untracked paths as UTF-8. It lists 33
  route flags, so it says "incomplete"; each flag is classified above.

## Residual warnings and open issues

Open ledger entries at this candidate (see [fix ledger](fix-ledger.md)):
FIX-007 (not reproduced), 009 (partly), 015, 028, 050, 059 (qualified),
061 (partly), 068 (partly), 071, 077, 078, 081, 086, 097-101, 103, 105-110,
112-115, 118, 121, 123, 125, 127, 129, 131-135, 136 (partly). FIX-001 and 017-021 are
implemented in shared work and await their own verification.
