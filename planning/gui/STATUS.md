# Integrated GUI implementation status

Windows Beta 2.0 (2027-01-01, D-317). The desktop has its own version number,
2.0, and its engine stays 2.70a. The tag is `v2.0-beta.1`. Beta 1.5 and earlier
need the installer once. Later versions update themselves.
[Checks](validation/beta-2.0/checks.txt).

Page changes (2027-01-01, D-316). Evolve, Design and Editor turn like a page,
and nothing snaps once a page has arrived. A Design document draws in wires
first, its panels move as pictures, and a file opened in Editor unrolls below
its tab. [Checks](validation/page-motion/checks.txt).

In-place updates (2027-01-01, D-314). The desktop downloads a new version in
the background and updates its own installation in a small window, without the
setup program. It can wait for the next close, undo an interrupted update and
restore the previous version. The next release must carry the `.evup` package.
[Checks](validation/in-place-updates/checks.txt).

Model entrance (2027-01-01, D-313). A model opened in Evolve arrives in order:
the start screen clears, the panels glide in, the outline rises and the surface
follows it, then the view cube assembles. Changing models crossfades, and
closing or opening a panel or the drawer moves one picture.
[Checks](validation/model-entrance/checks.txt).

Editor preview and math view (2027-01-01, D-312). The Model preview shows the
un-evolved model of the text, apart from the Evolve session. Declarations
highlight their elements and can be picked from the preview. The math view
covers every field. [Checks](validation/editor-text-preview/checks.txt).

Offline manual library (2027-01-01, D-311). Help > Manual library and
contextual manual buttons open the native reader. The field guide links to
three worked examples on descent, boundary geometry and Newton steps.
[Original checks](validation/manual-library/checks.txt).

Model construction (2027-01-01, D-311). The [construction lessons](../../doc/construction.htm)
cover a complete tetrahedron, orientation, a sliding base, ring refinement
and a named area measurement. The reader previews search results and lists
linked headings. Learn screenshots and lesson names connect the manual to
interactive practice. [Checks](validation/manual-construction/checks.txt).

Energy and stability (2027-01-01, D-311). [Physics lessons](../../doc/physics.htm)
compare reporting and energy on identical meshes, illustrate five mound.fe
trials and check curvature, triangle quality and pressure on two cube meshes.
Learn links to the examples from the quantities and Hessian tutorials.
The reader remembers twelve topics per window and selects formatted examples
for copying. [Checks](validation/manual-energy/checks.txt).

[Gravity and missing walls](../../doc/flux.htm) (2027-01-01, D-311) compares
Learn's custom method with built-in gravity before and after relaxation.
Raised, inclined and curved floors include a reversed-edge diagnostic.
[CLI and staging checks](validation/manual-flux/checks.txt).

[Negative modes](../../doc/modes.htm) and [bending](../../doc/bending.htm)
(2027-01-01, D-311). Learn links the perturbation step to measured neck
profiles. The reader covers recovery, mesh convergence, two active bending
methods, preferred curvature and solver diagnostics. The reference uses the
volume gradient consistently in the projected energy formula.
[Checks](validation/manual-modes/checks.txt).

[Volume and pressure](../../doc/onset.htm) (2027-01-01, D-311). On the
same catbody.fe mesh, releasing volume at zero pressure admits a negative
mode. An illustrated sweep brackets the fixed-pressure sign change between
volumes 1.72 and 1.73. Learn links Count again and A little more load to
these experiments. The Hessian tutorial replaces a sequence that gave
projection warnings. [Checks](validation/manual-onset/checks.txt).
The [mesh comparison](../../doc/onset.htm#mesh-shift) shows why the bracket
depends on resolution. Next, illustrate the hanging drop with measured
loads, shape profiles and a failed solve followed by recovery. Modernize
the eigenvalue accuracy examples against current CLI results.
Keep examples inert and check both native and packaged readers.

Evolve start screen and run controls (2027-01-01, D-310). Controls, readouts
and panels that need a model wait for one. Open a model leads, with Getting
Started second and three example models. Run controls form one group, and Stop
shows only during a run. The legend sits at the top left and the energy plot
has labelled axes. [Checks](validation/evolve-start-screen/checks.txt).

Loading screen and Evolve as the first page (2027-01-01, D-309). A person's
start shows the mockup's hourglass while the window, Design, the Editor and the
engine get ready, then droplets open onto Evolve. Routes skip it.
[Checks](validation/boot-screen/checks.txt).

Acceleration field switch and gradient editing (2027-01-01, D-308). The
Evolve toolbar and viewport control bar turn the field on and off. An icon
on the field opens and hides the inspector, which now edits the gradient in
Design and Evolve. [Checks](validation/field-inspector/checks.txt).

Quick access wheel (2027-01-01, D-307). Right click in Evolve and Design opens
eight shortcuts for the current panel, element, tab or sketch, with the full
menu in the centre. [Checks](validation/quick-wheel/checks.txt).

Ledger integration (2027-01-01, D-306). Place fluid can start a Drop, Blob
or Bridge on a sharp corner. The model editor preserves function attributes.
Named gravity respects explicit density, including zero, and uniform knot
energy requires whole curves. See [integration checks](validation/open-issues/integration/checks.txt)
for the merged fixes and changes to existing results.

Fast autosaves (2026-12-31, D-302). A dump of 1,310,724 facets takes about
0.5 s instead of 91 s. Checkpoints have no size limit, their hash leaves the
window free, and slow or failed autosaves are spaced further apart. FIX-643 and
FIX-644 fixed. [Checks](validation/autosave-speed/checks.txt).

Design Apply and field edits (2026-12-31). The last focused form edit
is committed before the snapshot. The V25 hand vane tank now applies
uniform and orbital fields with SI or dimensionless units. Evolve has
a shared toolbar and menu action. [Checks](validation/field-handoff/checks.txt).

Save before closing (2026-12-31). Editor, Design, tutorial drafts and the
live Evolve surface offer Save, Discard and Cancel on exit. Closing an edited
tab or replacing a design or live model checks the affected item. Evolve
uses the command journal and waits for the requested dump to complete.
Workspace switches leave work open. See the session and design-workspace
[checks](validation/save-before-close/checks.txt) (D-303).

Acceleration inspection (2026-12-30). View > Acceleration field opens
the same section map, 3D vectors and probe comparison in Design and
Evolve. Evolve reads the published parameters or optional built-in gravity
fields. The inspector submitted no loads until D-308. The acceleration-ui route now
checks both workspaces and the approved sphere.
[Checks](validation/acceleration-field/checks.txt).

Desktop updates (2026-12-30, D-298). Every interactive launch checks GitHub
after five seconds when automatic updates are on. The daily interval applies
only while open. [Checks](validation/update-startup/checks.txt).

Constraint surfaces (2026-12-30, D-299). Models show their constraints when they
load, constraints with one surface are drawn once and the clip has an automatic
choice. FIX-641 fixed. [Checks](validation/constraint-default/checks.txt).

Dense meshes (2026-12-30, D-300). The viewport takes snapshots of up to 128 MiB
(about 559,000 facets) and Studio fades edges closer than a few pixels. FIX-642
fixed. Larger meshes (D-301) show a simplified whole surface, and the real facets
where the user zooms in. [Checks](validation/dense-mesh/checks.txt).

Ground grid (2026-12-30). Grid spacing now appears only in the Display panel.

Button blink on short runs (2026-12-30, D-252). Controls still lock at once,
but keep their look for 300 ms and then fade, so short commands no longer
make them blink. [Checks](validation/button-hold/checks.txt).

Workspace transitions (2026-12-30, D-252). In Full motion the workspace
highlight follows the painted page frames in all six directions.
[Checks and package hashes](validation/workspace-motion/checks.txt).

Report fields (2026-12-30, D-298). **Pick from window** uses the existing
control picker to add multiple catalog entries to one draft. Picks exclude
input values. [Checks and package hashes](validation/report-fields/checks.txt).

GitHub desktop integration (2026-12-30, D-298). Beta 3 at d3d69de7 adds automatic
installer downloads, feature and field selection, editable diagnostics and a
10-step first-run lesson. [Checks and package hashes](validation/github/checks.txt).
Clean-machine installation remains open.

Learn (2026-12-30, D-297). Merged to `main` in 3badb752 and published as prerelease v2.70a-beta.2. All 70 tasks of the [plan](archive/2026-12-27-learn-plan.md) are done: one window for 67 tutorials, quick guides and the manual, the tutorial maker, and Learn tools for agents. The user approved the window screenshots on 2026-12-30. [Final checks](validation/learn/final.txt): all unit suites pass; six routes fail as they did before Learn (FIX-475, FIX-489, FIX-629, FIX-630); of channel-physics 29 of 37 groups pass, one fails as before Learn (FIX-631) and seven were cut off at 60 min; package hashes and the open ledger entries are listed there. Still open: `selftest.ps1` on the package, on a PC without Surface Evolver installed. Next: the [open issues relay](../development/2026-12-30-open-issues-prompts.md). Earlier entries: [task by task](archive/STATUS-learn-2026-12.md).

SE-FIT lesson (2026-12-25; replaced by eight tutorials in D-297). Help > Tutorials > Try the SE-FIT features, route tutorial-se-fit; FIX-346 to FIX-348 fixed, D-284 ([checks](validation/se-fit-tutorial/checks.txt)). Committed in 5b3251ef.

SE-FIT review (2026-12-24). Branch reviewed for the merge to main; FIX-336 to FIX-345 fixed ([checks](validation/se-fit-review/checks.txt)).

SE-FIT session 179 (2026-12-22). Study and export merged at `bcb405a5`.
[Shared priorities](SE-FIT-HANDOFF.md) start with the unattended gate; B3, B4, B5, C1 to C5, D1 to D5 and E4 (no-project check) are delivered (D3 solving waits for scientific review).
[Integration validation](validation/se-fit-integration/checks.txt) includes
FIX-190, a stale footer owner on repeated Apply. Results passed 220/220.

SE-FIT session 178 (2026-12-22). [Cross-branch review](se-fit-loop/PROGRESS-178.md). Screen 06 unresolved log verification passed, limit-search 1146/1146. Visual review pending.

SE-FIT session 177 (2026-12-22). Screen 06 partial. Study verifies recalled failed attempt logs. limit-search retry 1145/1145.

SE-FIT session 176 (2026-12-22). Screen 06 partial. Family history checks clear endpoint logs on failure. Links to both failed attempts remain unverified.

SE-FIT session 175 (2026-12-22). Screen 05 partial. Opposite status and selected gap or bounds visible in 12/12 saved clients.

SE-FIT session 174 (2026-12-22). Screen 05 partial. Study identifies the opposite row at gaps. Setup passed 1117/1117. Saved-client review pending.

SE-FIT session 173 (2026-12-22). Screen 05 partial. Paired status and both logs visible in 12/12 saved clients. Table layout awaits review.

SE-FIT session 172 (2026-12-22). Screen 05 partial. Study shows opposite row status. Setup passed 1087/1087. Full-client review pending.

SE-FIT session 171 (2026-12-22). Screen 05 partial. Opposite status still requires navigation. See se-fit-2/screens.md.

SE-FIT session 170 (2026-12-22). Screen 05 partial. CSV metadata matched all 36 history visits. Setup passed 1087/1087.

Earlier SE-FIT entries, including 1a, are in the [status archive](archive/STATUS-se-fit-2026-12.md).

Implementation handoff from 2026-12-12. Architecture review added 2026-12-13.
Settings overhaul merged 2026-12-14.

Independent stabilization on 2026-12-15 verified S01 consent and S02 checkpoint
ownership on main. S03 through S05 verified MCP capture and restart messaging,
thin fillet recognition and Evolution receipts. CAD viewport picking still
fails under FIX-069 (R2). See the [campaign record](../development/archive/STABILIZATION-STATUS.md).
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

[S13 integrated validation](validation/stabilization-s13/checks.txt) exercised 49/49 planned routes with 47 passes. R2 retains CAD conversion (FIX-069), Design layout (FIX-140) and intermittent Apply focus (FIX-106). The [follow-up merge](validation/stabilization-finish/checks.txt) at 2a81d194 verified same-name reattachment, six Settings windows and request-specific History checks. Reopen FIX-101 or FIX-107 on recurrence. [R3 handoff and follow-up](../development/archive/NEXT-SESSION.md).

SE-FIT 1a remains open on `claude/admiring-dirac-vdqef6`. The Windows Study and Results controls use the shared signed-Bond job. The native G-2 run reproduced Bo [0.375, 0.4375] at z = 0.413 L0 with an unchanged 0.001 L0 event tolerance. Both linked CLI energies matched exactly. The mesh sensitivity check preserves the bracket through 26,112 facets. Mesh resolution, Hessian stability and the physical interpretation of the combined acceleration field remain open. See the [handoff](archive/SE-FIT-1A-IMPLEMENTATION.md) and [Windows evidence and remaining gates](validation/se-fit-1a/checks.txt).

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
  [I2 checks](validation/architecture-i2/checks.txt). H1-I2 checkpointed as 5c2e40e9.
  On branch architecture-review (worktree evolver-arch, merged into main 2026-12-18; its ledger entries FIX-103..139 became FIX-141..177): FIX-102 committed
  a78bd330; I3 (FIX-079) fixed 15 December, see
  [I3 checks](validation/architecture-i3/checks.txt); I4 (FIX-080) fixed 15 December, see
  [I4 checks](validation/architecture-i4/checks.txt); I5 (FIX-092) fixed 15 December, see
  [I5 checks](validation/architecture-i5/checks.txt); F3 (FIX-085) fixed 15 December, see
  [F3 checks](validation/architecture-f3/checks.txt); F1 slices 1-2 (FIX-081 Editor Save, Design Save and Design
  Apply preconditions; FIX-071 logging) see [F1 checks](validation/architecture-f1/checks.txt). F1 remainder (compare/reload choices, handoff, windows) recorded there; F2 (FIX-082, FIX-095) fixed 15 December, see [F2 checks](validation/architecture-f2/checks.txt); F4 slice 1 (FIX-086 Save As cache resolution and safe copy) see [F4 checks](validation/architecture-f4/checks.txt), slice 2 (import hash bound to the bytes read) , slice 3 (one cache resolver for desktop and MCP) and slice 4 (helper path hash) 16 December, rest open; N1 slice 1 (FIX-083 compatible transitions, per-operation availability) see [N1 checks](validation/architecture-n1/checks.txt), step 3 slice (named reasons in toPhysical) and shared field reading with MCP (D-278, Fluid::stateFields) 16 December, step 1 (immutable report request, FIX-083 fixed) 16 December; N4 (FIX-088 rounding bound, body ID set) see [N4 checks](validation/architecture-n4/checks.txt), probe-3 rerun through MCP and agent-attach 81/81 done 16 December, FIX-088 fixed; N5 (FIX-090 cache hit replay evidence, FIX-142 replay watch) see [N5 checks](validation/architecture-n5/checks.txt); N3 (FIX-087 pair tension at the study reference, FIX-089 explicit Bond fields, step 3 shared base Bond and gap scalar) done 16 December, see [N3 checks](validation/architecture-n3/checks.txt); N2a (FIX-048 fixed-curve wetted area, analytic disk/annulus/dry-floor/shared-corner controls in both orientations; fluid-walls 38/39 pre-existing FIX-146) and N2b (FIX-059 absolute neutral threshold named, near-zero cluster qualified) done 16 December, see [N2 checks](validation/architecture-n2/checks.txt); next N2c slice 1 (FIX-008 exact quarter-turn rotations, hashes 02/05/09/12 updated after CLI comparison) done 16 December and D-270 MCP tension fixtures partly checked (FIX-147 opened); N2c (D-270 MCP fixtures, reported Bo, CONVEX defaults, mesh sensitivity; -O0 elliptic-tube hash is last-ulp round-off, golden kept) done 16 December, GUI-path variant run recorded as a gap; N2d FIX-049 (centroid advisory dropped) and FIX-052 (route read constraint numbers by name, constraint-surfaces 55/55) done 16 December. R0 (FIX-096 runner and stage ownership; FIX-093 package self-test exclusive paths, installed run pending for the user) done 16 December, see [R0 checks](validation/architecture-r0/checks.txt); S5 (FIX-094, source isolated by D-275, five routes pass) done 16 December, see [S5 checks](validation/architecture-s5/checks.txt); T4 (FIX-091 stale-picture picks refused, both views labelled historical, context menu bound to its target) done 16 December, see [T4 checks](validation/architecture-t4/checks.txt); R2 FIX-072 channel-authoring fixed 16 December (130/130) and R1 slice 1 (run manifest, attempt records, child-resolved tools, receipt join, qa-pairwise and agent-attach coverage checks) see [R1 checks](validation/architecture-r1/checks.txt); R1 exit routes (shell, workflow, startup-failure, worker-crash, agent-attach 81/81, cad-import 88/88; MIXED run refused by the receipt) done 16 December; R1 step 4 qa-pairwise all four scale partitions run 16 December (603 cases once each; 1: 261/262, 1.25: 123/124, 1.5: 108/109, 2: 106/108; intermittent misses under FIX-015, PW-design-004 folded Browser at scale 2 FIX-150; see [R2 checks](validation/architecture-r2/checks.txt)); T1 step 1 (FIX-084 Inspector read settled only by its own reply, generation or deadline) done 16 December, see [T1 checks](validation/architecture-t1/checks.txt), step 2 (one read slot per connection, coalesced Inspector queue) done 16 December, step 3 open; FIX-149 model route fixed (route read hidden saved-state rows, 102/102). R2 remainder 16 December: session, startup, console, files (FIX-071), critical-fill (FIX-051 not reproduced) pass; cad-convert FIX-069 stale route view fixed (51/51); visual-styles 383/388 after toolbar centring; motion and design-layout unchanged from base (see R2 checks). Session 22: motion 47/47 and design-layout 170/170 (route expectations: rail hidden by default, -Minimized run, D-259 fold order, QA-009 card, folded tree); FIX-039 fixed (tutorial 61/61); FIX-013 fixed (generic sketch constraint action removed). Session 23: FIX-014 fixed (Editor ribbon Symbol and Element enabled, Hints removed); FIX-016 fixed (toolbar and mirrored help entries carry commands, HUD menu buttons named); FIX-068 open (Fluid setup, Results, save review uncatalogued). Session 24: FIX-068 partly fixed (86 static Fluid setup, Mesh, Study, acceleration, Fill tank dialog, Results and save review controls catalogued; per-pair contact angle and interface tension fields resolve through a helpObject property; Evolve chrome open). Session 25: R2 focus items settled (FIX-003 selection counted a hidden saved-state row, fixed; FIX-024 tutorial-coach null-focus key press, fixed; FIX-029 agent-overlay mouse hook, fixed; FIX-007 not reproduced in nine runs); visual-styles ribbon reference predates D-259 and waits for user approval of a new capture; T1 step 3 (FIX-084 settle-once: abandoned agent reads free the read slot, timeouts name the read) done, T1 complete. Session 26: T2 done (10 s geometry transaction clock on receive and tick, EOF inside a transaction, Editor preview live label, 2 s write-progress deadline; FIX-151 one-time 180-195 ms deferred Editor build work, open for T3), see [T2 checks](validation/architecture-t2/checks.txt). Session 27: T3 done for its measured slices (FIX-151 partly fixed: manual index built one file per turn, live gap with the Editor built 181-195 to 106-138 ms, first repaint after the build 86-109 ms still open; History reachability in one forward pass; decode already shared by both views, so step 3 not warranted by measurement), see [T3 checks](validation/architecture-t3/checks.txt). Session 28: T5 done (budget enumeration counted in one place, CSV and sidecar written as one write group with one scan, results_get 4 to 3 scans, 2,500-file penalty 225/201 to 177/144 ms; job budget tick 0.24 ms at 10,000 jobs, not changed; FIX-152 research-ui Reject intermittent), see [T5 checks](validation/architecture-t5/checks.txt). U1 done 16 December (no rebuild accepts a draft; a draft is kept only over the same accepted value and document; non-edit rebuilds keep drafts through refreshDesignPanels with a draft log; persistent Study form not warranted; FIX-153 design-interaction 118/120 pre-existing), see [U1 checks](validation/architecture-u1/checks.txt). U2 slice 1 (FIX-154 agent dismiss no longer stops the plan as the user's Esc; early reply clears the Settings actor; nested waits mapped) and U2 step 3 table test (oracle_solve readOnly hint vs Engine effect fixed) see [U2 checks](validation/architecture-u2/checks.txt). Session 30: U2 done (step 3 remainder traced; step 4 FIX-155 test-mode validation and sweep engines now sandboxed, FIX-156 validation runs the datafile read section, open; step 2 queued continuations not warranted, no failure reproduced). U3 done 16 December (FIX-157 second CAD import no GUI-thread wait; FIX-158 one end state for a stopped MCP sweep; FIX-160 CAD re-import review bound to its document and design; sweep cache audit, no change; FIX-159 open), see [U3 checks](validation/architecture-u3/checks.txt). S1 slice 1 (console card head and end marked by the dispatch echo and command_finished of one journal group; printed marker-like text no longer opens or closes cards; Run summary bound by group; FIX-161 visual-overhaul cancelled-energy check open, pre-existing) done 16 December, see [S1 checks](validation/architecture-s1/checks.txt); cards carry no rerun or Stop, so step 2 reduces to retention. S1 done 16 December (FIX-162 echo hidden under an unfinished folded card and lines left hidden after their head was trimmed, fixed; step 1 no further event kinds warranted; step 3 coordination recorded; FIX-163 evolve-history intermittent under parallel load, open). S2 done 16 December (three operations inventoried, preparation already shared in Actions::prepare/preview; FIX-164 MCP action_run number text matches the form; operationJoins unit for ids, coverage rows and help commands; FIX-165 qa-forms display.constraints opens no dialog, pre-existing, open), see [S2 checks](validation/architecture-s2/checks.txt). S3 done 16 December (settings scopes, profiles and per-key reset already covered by D-275; FIX-166 evolution and model-tree routes read History bookkeeping rows and the pre-T4 menu reason, fixed in the routes), see [S3 checks](validation/architecture-s3/checks.txt). S4 done 16 December (Mcp::StudyHost shared host setup and shutdown; typed first answers RegimeStart and CriticalFillStart, the critical-fill one an owned asynchronous continuation; probe rows record parent run, job and no cache use, and the panel selects by parent job; GUI-vs-MCP numerical comparator recorded as a gap; FIX-167 critical-fill 35/42 environment-dependent, open), see [S4 checks](validation/architecture-s4/checks.txt). B1 slice 1 (journal record header split from its enums, CommandHistory::Journal owns the records, historyRecords kept as a compatibility view; record-header dependents 236 to 71, rebuild 226 to 74 s) done 16 December; B1 step 2 (Journal owns ID and group assignment, settlement, group lookup and the drawer window, with a pure commandJournal unit; FIX-168 evolution route counted History undo-anchor rows, fixed) done 16 December, steps 3 and 4 paused with reasons, see [B1 checks](validation/architecture-b1/checks.txt). B2 slice 1 (seven routes moved to verificationroutes.inc, schedule resolves the current engine; FIX-169 model-history intermittent, FIX-170 section 52/63 pre-existing, open) see [B2 checks](validation/architecture-b2/checks.txt). B2 done 16 December (step 2 resolveRouteEngine guard with a routeEngine unit for replacement before the callback; mid-test re-read covered by model-history; one unmigrated special launch each for evolve-drop and startup-failure; step 3 shared source lists not warranted). B3 done 16 December (FIX-026, 027, 032-038 reconciled with c3464bdc and marked fixed; cards.csv measurement started; context map), see [B3 checks](validation/architecture-b3/checks.txt). R3 (release candidate) 17 December: clean builds, unit, protocol, numerical, MCP, coverage, staged package and the 176-route matrix recorded in the [release index](release-index.md); installer lifecycle waits for the user.
  R1 and R2 (D-273) finished earlier, see
  [R checks](validation/architecture-r/checks.txt).
- **Release candidate (R3)** — The final candidate (source `275caa14`), its
  176-route matrix (2026-12-17/18: 144 PASS, 32 FAIL), serial reruns,
  classified failures and exceptions are in the
  [release index](release-index.md) version 3; evidence in
  [R3 checks](validation/architecture-r3/checks.txt). R3 exit waits for the
  installer lifecycle on a clean Windows account and an idle-desktop rerun of
  the FIX-176 routes. The earlier 175-route count
  (D-273, 2026-12-12) is historical.
- **Blockers** — The existing per-user installation blocks installer lifecycle
  checks here. The unoptimized unit run differs on the elliptic-tube hash by last-ulp round-off (N2c; Release hash golden).
  Review outstanding route failures in the
  [archived handoff](archive/STATUS-2026-12-12.md) before declaring a release.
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

[Earlier milestones, checks and handoffs](archive/STATUS-2026-12-12.md) are
historical. Keep new history in the
owning validation folder. Update this pointer when ownership changes.
