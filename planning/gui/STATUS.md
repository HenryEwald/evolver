# Integrated GUI implementation status

Updated 2026-12-14 on the shared working tree.

- **Settings overhaul (D-275)** — All 34 tasks done on branch `settings-overhaul`
  (worktree `evolver-settings`, not merged). Final validation in
  `validation/settings-final.md`: no new route failures against the
  merge-base; package built. See the [plan](2026-12-13-settings-overhaul-plan.md),
  `gui/settings/` and the Settings section of `gui/user-guide.html`.

- **Owner** — None active. R1 and R2 (D-273) finished after the G pilot.
  See [R checks](validation/architecture-r/checks.txt).
- **Next card** — Full 175-route matrix on the R candidate, then FIX-070
  (qa-pairwise restart and timeout) and FIX-072 (channel-authoring). Review
  [open issues](fix-ledger.md) and [G checks](validation/architecture-g/checks.txt).
- **Blockers** — The existing per-user installation blocks installer lifecycle
  checks here. The unoptimized unit run failed the elliptic-tube hash check.
  Review outstanding route failures in the
  [archived handoff](STATUS-2026-12-12.md) before declaring a release.
- **Candidate receipt** — [R candidate](validation/architecture-r/receipt.txt),
  uncommitted tree, now in bin/: 25 of 25 routes on the first attempt, with
  named exceptions. It certifies those routes only, not a release. Earlier:
  [local pilot](validation/architecture-g/receipt.txt).

See the [implementation plan](2026-12-11-architecture-review.md),
[proposals and ten-card measurements](proposed-changes.md) and
[accepted decisions](DECISIONS.md). Allocate IDs against the merged branch.
Cite D-259 with CAD import (2026-12-06) or progress ring (2026-12-07),
and D-262 with Where am I (2026-12-09) or visual overhaul (2026-12-10).

[Earlier milestones, checks and handoffs](STATUS-2026-12-12.md) retain
their original paths relative to this directory. Keep new history in the
owning validation folder. Update this pointer when ownership changes.
