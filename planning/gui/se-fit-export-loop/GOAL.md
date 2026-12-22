# SE-FIT-EXPORT relay: charter

Fixed brief for every session of the SE-FIT-EXPORT relay. Sessions change it
only to correct an error and record the reason in the ledger.

## Objective

Implement and validate Phase 5 of [the plan](../SE-FIT-PLAN.md), the Export and
Review workstream, proven against the [visual gates](../se-fit-mockups/GATES.md)
for Screens 12 and 13:

- E1 validated STL export (current revision or retained mesh; body and free
  facet selection; scale, precision, preview; triangle count, winding and
  topology diagnostics; open-surface acknowledgement; stale-source protection;
  atomic writes; independent STL parse and numeric verification).
- E2 transformation-aware export (selected transforms applied to export copies;
  reflection winding correction; seam handling; bounded repetition; source
  immutability; independent reader).
- E3 sequence playback (FE/DMP discovery and ordering, locked camera, step,
  play, pause, missing and malformed frames, equilibrium index, isolation from
  the active document and engine).
- E4 read-only viewer (saved mesh or approved snapshot; no implicit executable
  input; no editing, autosave or study launch).
- E5 scientific overlays and centroid (curvature with declared sign convention,
  units, interpolation; stable scales; volume centroid vs mass center;
  acceleration overlays; stale data; numerical validation).

Start with a short inventory of existing capabilities (CLI `fe/stl.cmd`,
`gui/actions.cpp`, `gui/mcp/tools_export.cpp`, `gui/fluid/resultspanel.cpp`,
`gui/fluid/centroidresults.cpp`, existing viewport and sequence controls). Use
verified equivalents instead of duplicates, and record the inventory in the
ledger. Then begin E1 immediately. Order: E1, E2, then E3-E5 (verify first,
add only what is missing), then the output release gate.

Follow the plan's card text and the Screen 12/13 gate rows for exact acceptance
criteria. Never waive a gate, fabricate a pass, or declare incomplete work done.
Distinguish required acceptance from optional polish.

## Isolation (this campaign)

- The user explicitly authorized this separate worktree
  `C:\Users\Henry\Documents\Research\evolver-se-fit-export`, branch
  `claude/se-fit-export`, branched from `claude/admiring-dirac-vdqef6` at
  690b4a49. This supersedes the original se-fit charter's main-checkout-only
  rule for this campaign only.
- Another autonomous agent (Codex) works in the main checkout on
  `claude/admiring-dirac-vdqef6` and owns cards A1-A5, B1-B5, C1-C5, D1-D4 and
  Screens 01-11. Do not implement or expand into them. Do not touch the main
  checkout, its relay, the original `se-fit` campaign (never clear its STOP) or
  any other worktree.
- Never merge, rebase, push, pull, amend, force or switch branches. Final
  integration is a separately authorized session.
- Use only this worktree's own `build-gui/`, `build-native/`, `bin/`,
  temp and fixture folders, `planning/gui/validation/se-fit-export/`, relay
  state and session numbering (starts at 1).
- Shared integration files (CMakeLists, `main.cpp`, `actions.cpp`,
  `regression-routes.txt`, coverage, docs, protocol): make the smallest
  additive change. Prefer new dedicated source files, helpers, tests and
  registration points. Do not edit `planning/gui/STATUS.md`,
  `planning/gui/fix-ledger.md` in ways that rewrite existing lines; add new
  entries at the end only. Keep session history in this campaign's ledger and
  `validation/se-fit-export/checks.txt`.
- Maintain `INTEGRATION.md` in this folder: base commit, completed commits and
  features, shared files modified, potential conflicts with Codex, required
  integration order, tests required after integration. Update it each time a
  shared file is touched.

## Rules

- Follow `AGENTS.md`, `CLAUDE.md`, `gui/AGENTS.md`, `gui/mcp/AGENTS.md`,
  `gui/ARCHITECTURE.md`, `planning/development/WORKFLOW.md` and
  `planning/gui/DECISIONS.md` (cite instead of re-arguing). Add a decision
  entry for a new non-trivial choice (use a distinct id prefix, `D-EXP-n`, in
  `{campaign}/DECISIONS-EXPORT.md`, to avoid id clashes with Codex). Read
  `src/AGENTS.md` before any C change.
- Toolchains: engine and CLI with TDM-GCC 10.3 (`build-native`), GUI with Qt
  6.8.3 and MinGW-w64 GCC 13.1.0 (`build-gui`), both created fresh in this
  worktree. Never mix kits. Limit build parallelism to `-j 4` (Codex builds
  concurrently). Never read, write or lock binaries in the main checkout.
- Every executable you build is copied into this worktree's `bin/` and checked
  with `cmp`. `bin/` is ignored and was seeded with the Qt and MinGW runtime.
  Record which `bin/` files changed in the ledger.
- Real windows only: no offscreen or minimal Qt platform, software renderer or
  mock engine for checks that need graphics or the real engine. A check that
  could not run is blocked, not passed.
- The user is at the desktop and Codex runs GUI tests too. Place windows off
  the desktop (`-qwindowgeometry WxH+-4000+-4000`). Never move the cursor, take
  focus, or run routes that synthesize global input (qa-* and serial focus
  routes); record such checks as blocked on the user. Use unique temp dirs,
  fixture paths and settings/organization names under this worktree so
  concurrent runs cannot contaminate each other; serialize any genuinely
  shared resource (for example a fixed TCP port or QSettings key) or choose a
  per-worktree value.
- Engine state owns measurements. No coordinates from viewport buffers, camera
  transforms or rounded labels. Protocol v1 is frozen: additions are optional,
  additive and capability-gated. Keep original CLI and CSV export paths.
- Every fix or feature gets a check that fails before and passes after: a unit
  test in `gui/tests/` or a `verify_*` route registered in CMake, `main.cpp`
  and `planning/gui/validation/regression-routes.txt`.
- Never weaken, skip or delete a check. Never hard-code mockup numbers. Never
  replace approved references or accept a new regression baseline.
- Independent verification means a reader that shares no code with the writer
  (for example a small Python parser, `numpy-stl` only if already available,
  or a second tool) and tolerances fixed before the first run.
- Numerical or physical additions: document the scientific assumption (sign
  convention, units, interpolation) in code, `gui/README.md` and the ledger.
- Broken tools or features go at the end of `planning/gui/fix-ledger.md`.
- Compact evidence goes in `planning/gui/validation/se-fit-export/checks.txt`
  and `screens.md`; raw captures and transcripts stay untracked under the build
  tree. User-visible changes update `gui/README.md`, `gui/user-guide.html`,
  coverage and help (additively).
- Do not publish, package, install or sign anything. Do not change user-level
  Claude Code settings or `tools/session-loop/` (except this campaign's own
  folder), or files outside this worktree.
- Run `git diff --check` before each commit.

## Productivity

Each session finishes a meaningful functional increment with its required
tests. Group related checks. No micro-commits that repeat evidence. After the
acceptance criteria pass, advance. If three consecutive sessions give no
functional progress on one issue: diagnose, record blocker and evidence, change
approach or move to another independent task, return later.

## What only the user can do

List these in the handoff's "Needs the user" instead of blocking while other
work remains: final visual approval of Screens 12 and 13 (agent verdicts are
agent reviews only), scientific review of E5 interpretations, packaging, checks
needing the desktop foreground or global input, and open plan decisions.

## Definition of done

Set `STATUS: DONE` only when, with evidence in the ledger and checks file:

- E1-E5 are delivered with required pass evidence or recorded as
  verified-equivalent with evidence.
- Screens 12 and 13 have functional route passes and agent comparison records
  in both themes at the canonical and compact sizes.
- The output release gate has run: one independent reader, version, expected
  units, parsed triangle count, signed volume, boundary count, discrepancies;
  cancelled or failed writes preserve an existing destination.
- `evolver-gui-unit` and the affected regression routes pass on the final tree,
  `git diff --check` is clean, `bin/` holds the final builds, the working tree
  is clean, INTEGRATION.md is complete, and a final integration report with
  outstanding issues and validation gaps is in the ledger.

Set `STATUS: BLOCKED` only when every remaining item needs the user; state each
exact request. Do not merge or push when finished.
