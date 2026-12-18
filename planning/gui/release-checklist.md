# Desktop release audit

The current candidate, its checks and its open exceptions are in the
[release index](release-index.md). Everything below is historical and keeps its date.

Redesign checkpoint (historical): **R7 approval pending; final branch review pending.**
The phase-24 distribution below is historical; it does not accept the current R7 candidate.

Phase 24, 2026-10-04. **Final local distribution complete for the selected
matrix.** The runtime and
performance defects from the first audit are fixed; three isolated repeats and
the full 94-route matrix pass on the rebuilt files. Installation is
accepted under [D-140](DECISIONS.md), which waives the separate clean-machine
run; no other release requirement is waived.

## Selected matrix

Native Windows 11 Home x64, build 26200, NVIDIA RTX 4080 SUPER, desktop
OpenGL 4.6.0 NVIDIA 591.86, desktop scale 1.5. GUI: Qt 6.8.3/MinGW-w64
13.1. Engine and CLI: TDM-GCC 10.3, default double precision, `-p1`, no
METIS and no MPI. This is the hardware/fixture configuration named by D-137.
Windows 10, other GPUs, all-users installs and non-ASCII user profiles are
not claimed as tested. DPI factors 1, 1.5 and 2 are exercised on this host.

## Gate checklist

1. Run `gui/mcp/python/test_mcp.py` (after Task 13) and the MCP routes
   listed in `gui/mcp/AGENTS.md` (routes after Task 51).

| Requirement | Result | Evidence / remaining work |
| --- | --- | --- |
| Native engine/CLI and GUI builds | PASS | [Engine/CLI](validation/24-native/fixed-engine-build.txt) and [GUI](validation/24-native/fixed-gui-build.txt) rebuilt; final routes explicitly select build-native/bin, and root copies match by SHA-256. |
| Numerical equivalence | PASS | [Nine rebuilt fixtures](validation/24-native/fixed-numerical.txt): identical CLI/bridge commands and every printed report at 17 digits, zero comparison tolerance; consistency counts zero. |
| CLI smoke | PASS | Cube g 10, r, g 10; energy 6 to 4.90465376266204. |
| Protocol framing, scheduling and recovery | PASS | [Rebuilt real-engine 47 groups](validation/24-native/fixed-protocol.txt) and [CTest 2/2](validation/24-native/fixed-ctest.txt). |
| GUI and authoring journeys | PASS | [Final 94-route run](validation/24-native/regressions-complete.txt), 94 PASS, 0 FAIL, no retries or known-failure whitelist. Original failed attempts remain archived. |
| Real graphics | PASS in selected matrix | Exposed Qt windows report real NVIDIA/OpenGL contexts; viewport, geometry, periodic and higher-dimensional routes pass. |
| Crash/checkpoint recovery and portable replay | PASS | Checkpoints 113/113 and integration 50/50 in the final full run. |
| Operational coverage | PASS inventory audit | [196/196](coverage-operational.md), two reviewed exclusions. Inventory closure does not override failed runtime gates. |
| Visual authoring coverage | PASS inventory audit | [80/80](coverage-authoring.md), separate denominator and current corpus tally. |
| Usability and performance | PASS | Three isolated runs 68/68; heavy-output gaps 71.91, 73.25 and 65.09 ms, target under 100 ms. Exact last-2000-block preservation and DPI 1/1.5/2 pass. [24b](sessions/24b.md). |
| Output-settings real-engine parity | PASS | Three isolated runs 197/197 after the Windows heap-report traversal fix; independent p1 engine and fresh CLI parity retained. [24a](sessions/24a.md). |
| Installation | ACCEPTED / matching candidate PASS | D-140 acceptance retained. Matching rebuilt installer: [Unicode](validation/24-fixed/package-unicode/checks.txt) 14/14 and [ASCII](validation/24-fixed/package-ascii/checks.txt) 17/17 including CLI; GUI 22/22 each. Raw evidence remains labelled developer-machine pre-check. |
| Tutorials and terminal reference | PASS | [Offline guide](../../gui/user-guide.html), included by Windows staging with a Start menu entry; local navigation anchors and installed manifest verified. |
| Candidate artifact hashes and package checks | PASS | [Matching build/hashes](validation/24-native/fixed-package-build.txt), 183 files including the guide, installed manifest checks pass in both paths. Installer SHA-256 dafd46a90c0f77745f9570b91f94682f826e24ee03a660f72cab121dd67315bf. |
| Local links and whitespace | PASS | [Local Markdown and HTML anchors](validation/24-native/fixed-links.txt), plus git diff --check. |

## Numerical matrix

`validation/24-numerical.py` compares fresh single-threaded CLI and bridge
processes. Every fixture reports initial/final energy, counts, consistency,
body volumes, targets and pressures, and every final coordinate in all ambient
dimensions. Output comparison ignores prompt echo and keeps all report digits.
No random operation is used. GUI form versus typed-command and fresh CLI parity
is also checked by the operational routes.

| Fixture | Commands between reports |
| --- | --- |
| cube.fe, mound.fe | g 10; r; g 10 |
| knotty.fe, twointor.fe | g 5 |
| quad.fe, qmound.fe | g 5 |
| simplex3.fe | Load/count/coordinate capture; existing GUI projection/capability tests cover supported behavior |
| 100grain.fe | g 1 |
| cube.fe, Lagrange order 2 | lagrange 2; g 5 |

Body volume/target values are retained in the transcripts; constraint and
quantity authoring/parity routes additionally test their configured residuals.
Exact CLI/bridge equality on this matrix is not a cross-toolchain tolerance
or a promise of identical results with other thread counts.

## Exclusions and limits

- Reviewed exclusions: binary save S is nonfunctional; restore R is
  discontinued. Use ASCII dump/reload or a validated checkpoint.
- Legacy CLI file names and EVOLVERPATH require the ANSI code page; the
  non-ANSI install test skips it. GUI/engine paths use UTF-8.
- No METIS or MPI in this build; controls publish accurate unavailable reasons.
- Demonstrated legacy defects stay disabled with explanations. The operational
  inventory links their family gates and manual references.
- Rendering uses complete tessellated display snapshots with a 16 MiB cap,
  and higher-dimensional projection drops components. Published numerical
  state is authoritative.
- Checkpoints restore a validated subset, not arbitrary Undo or external side
  effects. Author/Program Undo affects documents, not the live simulation.
- Existing round-trip CRLF failures are replaced by exact newline-aware
  assertions and a separator-preservation fix. Original evidence is retained;
  [CRLF](validation/24-native/roundtrip-crlf.txt) and
  [LF](validation/24-native/roundtrip-lf.txt) both pass 72/72. The extra opaque
  transcript mismatch in the first batch passes on the isolated final runs.
  The regression runner no longer whitelists the archived CRLF failures.

## Release completion

[24a](sessions/24a.md) and [24b](sessions/24b.md) are closed, and the final
94-route audit passes on the rebuilt files. The matching installer and final
handoff checks pass. [Fixes and detailed evidence](validation/24-fixed/summary.md).
No terminated attempt or expected failure is counted as a passing gate.

**Finalized locally on 2026-10-04:**
`build-release/SurfaceEvolver-2.30c-win64/SurfaceEvolver-2.30c-win64-setup.exe`
(19,776,837 bytes), copied without modification from the matching audited
candidate. SHA-256 remains
`dafd46a90c0f77745f9570b91f94682f826e24ee03a660f72cab121dd67315bf`.
The distribution folder includes release notes, build provenance, the installed
payload manifest and distribution checksums.

At finalization both native Release builds succeeded with no rebuild needed;
GUI, engine and CLI hashes still matched the audit. All 183 staged files
matched the manifest with no extra payload files. A fresh CLI smoke check
passed (energy 6 to 4.90465376266204), and `git diff --check` passed. The
existing numerical, installation and 94-route results apply to these identical
executables; those gates were not rerun. No executable source was changed.

Any later executable change needs matching validation and package hashes.
Public distribution/publishing has not been performed. The exclusions and
untested platforms above remain explicit; D-140 is the only waived requirement.

## VP2 local package refresh (2026-10-04)

The post-release VP2 navigation build is staged separately in
`build-package-vp2/SurfaceEvolver-2.30c-win64-setup.exe` (19,985,848 bytes).
Installer SHA-256:
`4a6738603bdaf53706fb2ef31d55fbd70ceb3c58fd4265b3cf436f00dd79ca00`.
GUI SHA-256:
`efec0a47ff8654c4988cfa88ea793c894e106236c9e007d1b8312a27110ffce4`.
Engine and CLI hashes are unchanged. All 184 payload hashes match, and the
packaged GUI matches the validated build. The real-window staged package gate
passes 22/22 with Windows-only PATH and no EVOLVERPATH. Install/uninstall
selftest is blocked by its existing per-user installation guard; no new
installation pass is claimed. The original distribution remains preserved.
[VP2 checks, regression retries and package evidence](../viewport/validation/VP2.txt).

## FM2 local package refresh (2026-10-04)

The Design workspace build is staged separately in
`build-package-fm2/SurfaceEvolver-2.30c-win64-setup.exe`.
Installer SHA-256:
`1023f8bfa41e869fe0e551e6a5e38b6b5119f3229aaa8c4466dcb0f2a97e0e37`.
GUI SHA-256:
`94d07b7c229df013c568aca6a6ac39e273a17cb571eb908ab8c2e4bda1215ff5`.
Engine and CLI hashes are unchanged. All 184 payload hashes match, and the
packaged GUI matches the validated build. The staged real-window package gate
passes 22/22 with Windows-only PATH and no EVOLVERPATH. The install/uninstall
self-test stopped at its existing per-user-install guard; its failure is
retained, and no new installation pass is claimed. The existing installation
and original distribution remain preserved. No publishing was performed.
[FM2 checks, retained attempts and package evidence](../fluid/validation/FM2.txt).

## Viewport refresh (VP7, 2026-10-06)

VP7 updated the documentation for the viewport plan and reran the full
matrix on the FM6 executables: 106 routes with zero FAIL and no retries,
24-numerical 9/9 at 17 digits, protocol ctest/mock/real-engine tests and the
CLI smoke. The package rebuild, selftest and new hashes are deferred to FM7,
which stages Qt6Svg and its plugins; no VP7 package or hash is claimed.
[VP7 checks](../viewport/validation/VP7.txt).

## FM7 local package refresh (2026-10-06)

FM7 adds the fluid template library and rebuilds the package with Qt6Svg and
its icon-engine and image-format plugins, which `stage.ps1` now requires, and
the earcut license file. `NOTICES.txt` lists Lucide 0.468.0 and earcut 2.2.4.
Staged locally in `build-package-fm7/SurfaceEvolver-2.30c-win64-setup.exe`
(20,574,388 bytes); nothing was published.
Installer SHA-256:
`24d838465b23bd61c21c9b0517e78fd02483186c9ecb66befe88d42fda04e62a`.
GUI SHA-256:
`8cd6a9897b69c132336b9de6a11314e395a40eed755484eef25189fe872c20a5`.
Engine SHA-256:
`632b62df072a62f0fd10a356f4f78592be09b23a0e1430b1947b3f2faa0dcd60`.
CLI SHA-256:
`ea6319afdbe512c07e1f50c93b3442b1faad47359aa21b9e6b7c9660264aea4b`.
All 185 manifest files install with matching hashes. `selftest.ps1` passes
17/17 (installed GUI 22/22) in an ASCII path and in a Unicode path with
U+00DC, including the packaged CLI energy and manual checks; both are
developer-machine pre-checks, and D-140 still governs the clean-machine run.
The full 107-route batch has zero FAIL (three routes passed on the runner's
isolated retry, recorded), 24-numerical 9/9 at 17 digits, protocol ctest,
mock and real-engine tests and the CLI smoke pass.
[FM7 checks, hashes and retained attempts](../fluid/validation/FM7.txt).

## R7 release validation (2026-10-09)

R7 reran the gates on the design-workspace redesign (HEAD 7e70e13): unit suite
2721/2721, CLI smoke, protocol ctest/mock/real-engine tests and 24-numerical
9/9 at 17 digits pass. The 113-route batch has 6 FAIL routes (flow-models,
presentation, fluid-results, design-datafile, sketch-tools, design-commands),
so this is not a release candidate. The package was staged locally in
`build-package-r7/` (installer SHA-256
`18d7e6be2553d72b255faa4915d98b47b83a50ab7c069aa17651df78748b2323`, 185 files);
`selftest.ps1` was not run because a per-user install is present on the host.
Nothing was published. [R7 checks](../fluid/validation/R7-validation/summary.txt).

## R7 native checkpoint prepared (2026-10-11; approval pending)

Validated source `e06407af60cb4bb1dde0a0fb873d48a939c94268` on the pinned Windows/NVIDIA kit. The fresh exhaustive
matrix is 113 PASS / 13538 checks, every actual GUI exit 0, no retries/KNOWN/null
exits. Original verified focus 27 and resumed complement 86 are disjoint;
the interrupted complement and earlier failed packets remain non-acceptance
provenance. Final units: 90 suites/2805 checks; protocol 2/2 + 22 + 50;
24-numerical 9/9 exact at 17 digits/tolerance 0; exact native smoke energy
6 -> 4.90465376266204; coverage 202/202 operational and 80/80 authoring.

Latest local stage: `build-package-r7-final-post63c/`; installer
23350640 bytes, SHA256 `3a96f637b58ea17cb73fb4387825d44b37577c6afb89cf961631d8141110dcf2`.
All 185 payload entries match the manifest; staged GUI/engine/CLI match the
validated hashes. Real-window staged package pre-check: 22/22, actual exit 0,
Windows-only PATH and no EVOLVERPATH. Installer/install/uninstall selftest and
clean-machine gate were **NOT RUN** because the user's per-user installation
remains present. This is a developer-machine pre-check only.

[Fresh R7 results, hashes, copy/staged audits and limitations](../fluid/validation/R7.txt).
[Native capture packet](../fluid/validation/R7-captures/index.md): requested
factors 1/1.5/2, actual DPR 1.5/2.25/3; DPR 1 NOT RUN. R6 is actual Front,
expanded Properties, pre-Apply authoring with prior-engine status; state/replay
is numerical evidence and capped solves are unconverged. D-178 failed Boundary
and spline-wall families stay experimental/unaccepted. The original heap writer
is unidentified; the prior aggregate audit issue and Fillet extra-Tab/spec 6.8
discrepancy remain deferred. Checkpoint/user capture approval and final branch
review are pending. Nothing was merged, pushed or published.
