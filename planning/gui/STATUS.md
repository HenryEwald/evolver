# Integrated GUI implementation status

Implementation handoff from 2026-12-12. Architecture review added 2026-12-13.
Settings overhaul merged 2026-12-14.

Independent stabilization on 2026-12-15 verified S01 consent and S02 checkpoint
ownership on main. S03 through S05 verified MCP capture and restart messaging,
thin fillet recognition and Evolution receipts. CAD viewport picking still
fails under FIX-069 (R2). See the [campaign record](../development/STABILIZATION-STATUS.md).
S06 corrected the Editor folding test geometry. S07 could not reproduce
FIX-101 in [six Settings runs](validation/stabilization-s06-s07/checks.txt).
S08 verified viewport contrast. S09 verified the History truncation boundary
locally. The S04 dome regression is corrected. [Results and open checks](validation/stabilization-s08-s09/checks.txt)
include FIX-105 through FIX-107. S10 verified explicit facet boundaries.
S11 verified FIX-109 through FIX-120 locally. The isolated pair rejects text
assigned to numeric variables with 6003 and keeps the value. [Eight routes
passed](validation/stabilization-s11/checks.txt) with 439/439 checks.
S11 also verified FIX-121/122/132/133 locally. The Editor flags discarded
facet tags and invalid vertex qualifiers and retains color and opacity
expressions. Six routes passed 192/192. FIX-123 through FIX-127 verified locally with 304/304 checks on ten routes. Variable writes, point flags and wetfoam2 now match 2.70a. FIX-128 through FIX-131 passed 185/185 checks on five routes, including 34 integrand probes and 234 method comparisons. S11 is verified locally for all 25 issues.

S12 verified FIX-103 and FIX-134 through FIX-139 locally. Action search no longer sends settings while typing. Section angles follow the slider and Design faces take priority over origin guides. FIX-105 verified locally with the documented bounds-centre pivot. FIX-107 passed grouped replays with tracing but remains open after S13. R2 owns the remaining Design layout failures under FIX-140. [S12 evidence](validation/stabilization-s12/checks.txt)

[S13 integrated validation](validation/stabilization-s13/checks.txt) exercised 49/49 planned routes with 47 passes. R2 retains CAD conversion (FIX-069), Design layout (FIX-140) and intermittent Apply focus (FIX-106). The [follow-up merge](validation/stabilization-finish/checks.txt) at 2a81d194 verified same-name reattachment, six Settings windows and request-specific History checks. Reopen FIX-101 or FIX-107 on recurrence. [R3 handoff and follow-up](../development/NEXT-SESSION.md).

SE-FIT 1a remains open on `claude/admiring-dirac-vdqef6`. The Windows Study and Results controls use the shared signed-Bond job. The native G-2 run reproduced Bo [0.375, 0.4375] at z = 0.413 L0 with an unchanged 0.001 L0 event tolerance. Both linked CLI energies matched exactly. The mesh sensitivity check preserves the bracket through 26,112 facets. Mesh resolution, Hessian stability and the physical interpretation of the combined acceleration field remain open. See the [handoff](SE-FIT-1A-IMPLEMENTATION.md) and [Windows evidence and remaining gates](validation/se-fit-1a/checks.txt).

[Event traces](validation/stabilization-events/checks.txt) matched all 54 popup samples and all three History completions by request. Both issues remain open pending a traced recurrence.

- **Settings overhaul (D-275)** — All 34 tasks done on branch `settings-overhaul`,
  merged into main 2026-12-14 (93d20f1e). Final validation in
  `validation/settings-final.md`: no new route failures against the
  merge-base; package built. See the [plan](2026-12-13-settings-overhaul-plan.md),
  `gui/settings/` and the Settings section of `gui/user-guide.html`.

- **Owner** — 13 December review cards, in the main working tree. H1
  (FIX-073) done uncommitted, see [H1 checks](validation/architecture-h1/checks.txt).
  H2 (FIX-074) fixed in the working tree, see [H2 checks](validation/architecture-h2/checks.txt).
  H3 (FIX-075) fixed in the working tree on 14 December, see [H3 checks](validation/architecture-h3/checks.txt).
  H4 (FIX-076, D-277) implemented in the working tree, see [H4 checks](validation/architecture-h4/checks.txt).
  I1 steps 1 and 2 (FIX-077) guard History retries and require matching prompt
  identity in the shared dispatcher. See [I1 checks](validation/architecture-i1/checks.txt).
  I1 step 3 implemented on 14 December. Seven routes pass, tutorial still
  fails on FIX-039. Keep the tutorial exit check open.
  I2 (FIX-078) implemented in the working tree on 14 December. See
  [I2 checks](validation/architecture-i2/checks.txt). Continue with I3
  (FIX-079), interrupted programs and deferred continuations.
  R1 and R2 (D-273) finished earlier, see
  [R checks](validation/architecture-r/checks.txt).
- **Release follow-up** — After R0 and S5 isolation, run the 175-route matrix on the R candidate, then FIX-070
  (qa-pairwise restart and timeout) and FIX-072 (channel-authoring). Review
  [open issues](fix-ledger.md) and [G checks](validation/architecture-g/checks.txt).
- **Blockers** — The existing per-user installation blocks installer lifecycle
  checks here. The unoptimized unit run failed the elliptic-tube hash check.
  Review outstanding route failures in the
  [archived handoff](STATUS-2026-12-12.md) before declaring a release.
- **Candidate receipt** — The [R candidate](validation/architecture-r/receipt.txt)
  from the uncommitted tree passed 25 selected routes on the first attempt,
  with named exceptions. The receipt covers those routes only. See also the
  [local pilot](validation/architecture-g/receipt.txt).

The [13 December architecture review](2026-12-13-architecture-review.md)
recommends checking History cleanup and restart (H1–H2) before broad GUI
runs. Its cards are proposals. The [review checks](validation/architecture-2026-12-13/checks.txt)
show that the GUI and unit binaries in `bin/` differed from the R candidate
at inspection. Recheck hashes before running the matrix.

See the [11 December implementation plan](2026-12-11-architecture-review.md),
[proposals and ten-card measurements](proposed-changes.md) and
[accepted decisions](DECISIONS.md). Allocate IDs against the merged branch.
Cite D-259 with CAD import (2026-12-06) or progress ring (2026-12-07),
and D-262 with Where am I (2026-12-09) or visual overhaul (2026-12-10).

[Earlier milestones, checks and handoffs](STATUS-2026-12-12.md) retain
their original paths relative to this directory. Keep new history in the
owning validation folder. Update this pointer when ownership changes.
