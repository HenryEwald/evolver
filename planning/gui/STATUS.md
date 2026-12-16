# Integrated GUI implementation status

Implementation handoff from 2026-12-12. Architecture review added 2026-12-13.
Settings overhaul merged 2026-12-14.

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
  [I2 checks](validation/architecture-i2/checks.txt). H1-I2 checkpointed as 5c2e40e9.
  On branch architecture-review (worktree evolver-arch): FIX-102 committed
  a78bd330; I3 (FIX-079) fixed 15 December, see
  [I3 checks](validation/architecture-i3/checks.txt); I4 (FIX-080) fixed 15 December, see
  [I4 checks](validation/architecture-i4/checks.txt); I5 (FIX-092) fixed 15 December, see
  [I5 checks](validation/architecture-i5/checks.txt); F3 (FIX-085) fixed 15 December, see
  [F3 checks](validation/architecture-f3/checks.txt); F1 slices 1-2 (FIX-081 Editor Save, Design Save and Design
  Apply preconditions; FIX-071 logging) see [F1 checks](validation/architecture-f1/checks.txt). F1 remainder (compare/reload choices, handoff, windows) recorded there; F2 (FIX-082, FIX-095) fixed 15 December, see [F2 checks](validation/architecture-f2/checks.txt); F4 slice 1 (FIX-086 Save As cache resolution and safe copy) see [F4 checks](validation/architecture-f4/checks.txt), rest open; N1 slice 1 (FIX-083 compatible transitions, per-operation availability) see [N1 checks](validation/architecture-n1/checks.txt), steps 1 and 3 open; N4 (FIX-088 rounding bound, body ID set) see [N4 checks](validation/architecture-n4/checks.txt), probe-3 desktop rerun open; N5 (FIX-090 cache hit replay evidence, FIX-104 replay watch) see [N5 checks](validation/architecture-n5/checks.txt); N3 (FIX-087 pair tension at the study reference, FIX-089 explicit Bond fields, step 3 shared base Bond and gap scalar) done 16 December, see [N3 checks](validation/architecture-n3/checks.txt); N2a (FIX-048 fixed-curve wetted area, analytic disk/annulus/dry-floor/shared-corner controls in both orientations; fluid-walls 38/39 pre-existing FIX-108) and N2b (FIX-059 absolute neutral threshold named, near-zero cluster qualified) done 16 December, see [N2 checks](validation/architecture-n2/checks.txt); next N2c slice 1 (FIX-008 exact quarter-turn rotations, hashes 02/05/09/12 updated after CLI comparison) done 16 December and D-270 MCP tension fixtures partly checked (FIX-109 opened); N2c (D-270 MCP fixtures, reported Bo, CONVEX defaults, mesh sensitivity; -O0 elliptic-tube hash is last-ulp round-off, golden kept) done 16 December, GUI-path variant run recorded as a gap; N2d FIX-049 (centroid advisory dropped) and FIX-052 (route read constraint numbers by name, constraint-surfaces 55/55) done 16 December. R0 (FIX-096 runner and stage ownership; FIX-093 package self-test exclusive paths, installed run pending for the user) done 16 December, see [R0 checks](validation/architecture-r0/checks.txt); S5 (FIX-094, source isolated by D-275, five routes pass) done 16 December, see [S5 checks](validation/architecture-s5/checks.txt); T4 (FIX-091 stale-picture picks refused, both views labelled historical, context menu bound to its target) done 16 December, see [T4 checks](validation/architecture-t4/checks.txt); R2 FIX-072 channel-authoring fixed 16 December (130/130) and R1 slice 1 (run manifest, attempt records, child-resolved tools, receipt join, qa-pairwise and agent-attach coverage checks) see [R1 checks](validation/architecture-r1/checks.txt); R1 exit routes (shell, workflow, startup-failure, worker-crash, agent-attach 81/81, cad-import 88/88; MIXED run refused by the receipt) done 16 December; R1 step 4 qa-pairwise all four scale partitions run 16 December (603 cases once each; 1: 261/262, 1.25: 123/124, 1.5: 108/109, 2: 106/108; intermittent misses under FIX-015, PW-design-004 folded Browser at scale 2 FIX-112; see [R2 checks](validation/architecture-r2/checks.txt)); T1 step 1 (FIX-084 Inspector read settled only by its own reply, generation or deadline) done 16 December, see [T1 checks](validation/architecture-t1/checks.txt), step 2 (one read slot per connection, coalesced Inspector queue) done 16 December, step 3 open; FIX-111 model route fixed (route read hidden saved-state rows, 102/102). R2 remainder 16 December: session, startup, console, files (FIX-071), critical-fill (FIX-051 not reproduced) pass; cad-convert FIX-069 stale route view fixed (51/51); visual-styles 383/388 after toolbar centring; motion and design-layout unchanged from base (see R2 checks). Session 22: motion 47/47 and design-layout 170/170 (route expectations: rail hidden by default, -Minimized run, D-259 fold order, QA-009 card, folded tree); FIX-039 fixed (tutorial 61/61); FIX-013 fixed (generic sketch constraint action removed). Session 23: FIX-014 fixed (Editor ribbon Symbol and Element enabled, Hints removed); FIX-016 fixed (toolbar and mirrored help entries carry commands, HUD menu buttons named); FIX-068 open (Fluid setup, Results, save review uncatalogued). Session 24: FIX-068 partly fixed (86 static Fluid setup, Mesh, Study, acceleration, Fill tank dialog, Results and save review controls catalogued; per-pair contact angle and interface tension fields resolve through a helpObject property; Evolve chrome open). Session 25: R2 focus items settled (FIX-003 selection counted a hidden saved-state row, fixed; FIX-024 tutorial-coach null-focus key press, fixed; FIX-029 agent-overlay mouse hook, fixed; FIX-007 not reproduced in nine runs); visual-styles ribbon reference predates D-259 and waits for user approval of a new capture; T1 step 3 (FIX-084 settle-once: abandoned agent reads free the read slot, timeouts name the read) done, T1 complete. Session 26: T2 done (10 s geometry transaction clock on receive and tick, EOF inside a transaction, Editor preview live label, 2 s write-progress deadline; FIX-113 one-time 180-195 ms deferred Editor build work, open for T3), see [T2 checks](validation/architecture-t2/checks.txt). Session 27: T3 done for its measured slices (FIX-113 partly fixed: manual index built one file per turn, live gap with the Editor built 181-195 to 106-138 ms, first repaint after the build 86-109 ms still open; History reachability in one forward pass; decode already shared by both views, so step 3 not warranted by measurement), see [T3 checks](validation/architecture-t3/checks.txt). Session 28: T5 done (budget enumeration counted in one place, CSV and sidecar written as one write group with one scan, results_get 4 to 3 scans, 2,500-file penalty 225/201 to 177/144 ms; job budget tick 0.24 ms at 10,000 jobs, not changed; FIX-114 research-ui Reject intermittent), see [T5 checks](validation/architecture-t5/checks.txt). U1 done 16 December (no rebuild accepts a draft; a draft is kept only over the same accepted value and document; non-edit rebuilds keep drafts through refreshDesignPanels with a draft log; persistent Study form not warranted; FIX-115 design-interaction 118/120 pre-existing), see [U1 checks](validation/architecture-u1/checks.txt). U2 slice 1 (FIX-116 agent dismiss no longer stops the plan as the user's Esc; early reply clears the Settings actor; nested waits mapped) and U2 step 3 table test (oracle_solve readOnly hint vs Engine effect fixed) see [U2 checks](validation/architecture-u2/checks.txt). Session 30: U2 done (step 3 remainder traced; step 4 FIX-117 test-mode validation and sweep engines now sandboxed, FIX-118 validation runs the datafile read section, open; step 2 queued continuations not warranted, no failure reproduced). U3 done 16 December (FIX-119 second CAD import no GUI-thread wait; FIX-120 one end state for a stopped MCP sweep; FIX-122 CAD re-import review bound to its document and design; sweep cache audit, no change; FIX-121 open), see [U3 checks](validation/architecture-u3/checks.txt). S1 slice 1 (console card head and end marked by the dispatch echo and command_finished of one journal group; printed marker-like text no longer opens or closes cards; Run summary bound by group; FIX-123 visual-overhaul cancelled-energy check open, pre-existing) done 16 December, see [S1 checks](validation/architecture-s1/checks.txt); cards carry no rerun or Stop, so step 2 reduces to retention. S1 done 16 December (FIX-124 echo hidden under an unfinished folded card and lines left hidden after their head was trimmed, fixed; step 1 no further event kinds warranted; step 3 coordination recorded; FIX-125 evolve-history intermittent under parallel load, open).
  R1 and R2 (D-273) finished earlier, see
  [R checks](validation/architecture-r/checks.txt).
- **Release follow-up** — After R0 and S5 isolation, run the 175-route matrix on the R candidate, then FIX-070
  (qa-pairwise restart and timeout) and FIX-072 (channel-authoring). Review
  [open issues](fix-ledger.md) and [G checks](validation/architecture-g/checks.txt).
- **Blockers** — The existing per-user installation blocks installer lifecycle
  checks here. The unoptimized unit run differs on the elliptic-tube hash by last-ulp round-off (N2c; Release hash golden).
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
