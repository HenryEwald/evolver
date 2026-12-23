# Stabilization outside the December 13 architecture review

Intake on December 15, 2026 at 75933a6e plus the local FIX-102 change.
Use the [ledger](../gui/fix-ledger.md) for live states. This is the repair
sequence, with each issue assigned once in [ownership.json](../../tools/development/ownership.json).
Start each card with the matching pinned build and the original reproduction.
If a prior fix survives it, record the integration commit and fresh evidence
instead of implementing another fix. Stop a card at any overlapping architecture
boundary and hand the reproduction to its owner.

## December 23 static review

The [review index](../gui/validation/static-review/checks.txt) covers
FIX-197 through FIX-232, FIX-234 through FIX-283 and FIX-285 through FIX-328.
These are source findings awaiting reproduction. FIX-233 and FIX-284 came
from separate work. Use the [ledger](../gui/fix-ledger.md) for current
status, source locations, proposed cases and workarounds.

Start with potential loss of user files or model state, then check numerical
results against analytical examples before relying on convergence or
stability reports. Keep installer and regression evidence checks separate
from solver validation. The existing December 15 card sequence follows.

## Scope reconciliation

The 102 local entries include 39 marked fixed, seven implemented, two partial
and 54 open after restoring the missing FIX-096 status from 5c2e40e9. These
labels are claims of progress. Legacy entries can cover multiple symptoms.
The [active review](../gui/2026-12-13-architecture-review.md) owns FIX-073
through 096, including I1 and I2 despite stale open labels. It also covers
003, 007, 008, 013–016, 024, 028, 029, 036, 039, 048, 049, 051, 052, 059,
068–072, 097 and 100, wholly or for the recorded overlapping symptom.
Keep those in that review. Recheck FIX-036 against H4 before treating it as
an independent defect. Do not count a route shared by two plans twice.

## In order

| Card | Work and initial evidence | Reproduction and exit |
|---|---|---|
| S01 | FIX-026/027, consent enforcement. [B evidence](../gui/validation/architecture-b/checks.txt) reports earlier implementation. | Replay a partial approved step with a different value, then repeat an already consumed approval. Check each edit and command at the restricted level and with exact consent. Require zero dispatch on refusal and one dispatch on acceptance. Run consentGate, mcpInteraction, agent-drive, automation, agent-attach. U2 owns nested waits. |
| S02 | FIX-032–034, checkpoint cleanup, autosave and recovery. [A evidence](../gui/validation/architecture-a/checks.txt) includes 148 passing checkpoint checks. | Use disposable stores with two sessions and a foreign sentinel. Verify cleanup preserves the foreign dump, a new model and restart each autosave after an edit, and recovery only offers its own matching pair. Run checkpoints, session, worker-crash. I4 owns checkpoint publication. |
| S03 | FIX-037 and partial FIX-061. Start with [C evidence](../gui/validation/architecture-c/checks.txt) and the relay's disconnect message. | Exceed the retention cap, issue a command with a distinctive diagnostic, then restart the engine during attachment. Require bounded output with a late diagnostic or explicit truncation and a clear disconnect, followed by successful fresh attachment. Test commandCapture, mcpCoreTools, agent-attach and mcp-capture. Keep automatic reconnection as a separate design decision. |
| S04 | Partial FIX-009, thin extrusions. | Run Cad::recognise on bracket-binary.stl. Compare the two wall radii 30 and 14 mm and axial direction, tangent boundaries and existing vessel control. Preserve tolerances and check a real sphere. Run CAD recognition units, cad-import and cad-convert with OCCT. R2 owns viewport picking. |
| S05 | FIX-099, five evolution assertions. | Trace optimize off/1, ribiere off, the command outcome and Stop from the actual controls to the engine and History. Require one correct effect and receipt per action. Run evolution and evolve-history. Refer dispatcher or receipt changes to I/S owners. |
| S06 | FIX-098, Editor ribbon folding. | At 1600 and narrow width check presence, reachability and invocation of folded controls. Compare ide-editor at both widths. Exclude FIX-039 status bar expectations already owned by R2. |
| S07 | FIX-101, Settings popover timing. | Record focus, popup visibility and requested page in three fresh normal off-desktop runs and three minimized diagnostics. Keep usability in normal mode. Require all popovers to reach the right page on first attempts. Investigate focus and readiness before changing waits. |
| S08 | FIX-050, viewport notice contrast. | Reproduce on light and dark backgrounds at two scales. Capture actual text, backing and geometry. Confirm legibility without obscuring picks. Run viewport and workspace-visual. Route rail expectations to R2. |
| S09 | FIX-102, local Undo correction. | Review the existing change before integration. Preserve a permanent truncated-metadata case and a negative control with genuinely incomplete body or parameter detail. Require the first to undo and the second to refuse safely. Run model-history on both models and evolve-history, then confirm the integrated SHA. |
| S10 | FIX-108, [UI sweep](../gui/validation/ui-sweep/bugs.md) row 14. | Verified locally with element-creation and the four creation actions in all sweep states. Rows 23 and 31 belong to R2. |

## Historical failures to reconcile after the narrow cards

1. **S11 Engine parity.** [QA-010–015](../gui-qa/LEDGER.md) and UI sweep row
   34 are historical groups. The remaining QA rows record prior corrections.
   [First four routes](../gui/validation/stabilization-s10-s11/checks.txt) isolated FIX-109 through FIX-112.
   [Four passing routes](../gui/validation/stabilization-s11/checks.txt) verify FIX-109 through FIX-112 locally.
   [Eight routes on the isolated pair](../gui/validation/stabilization-s11/checks.txt)
   verify FIX-113 through FIX-120 locally. Preserve the original controls.
   The other eight [Settings final](../gui/validation/settings-final.md)
   families repeated 12 failures on two builds. FIX-122, FIX-121 and FIX-132/133 now pass
   [six local routes](../gui/validation/stabilization-s11/checks.txt).
   FIX-123 through FIX-127 passed [ten local routes](../gui/validation/stabilization-s11/checks.txt).
   FIX-128/129 (integrands), FIX-130 (physical settings) and FIX-131 (quantity
   methods) passed [five routes](../gui/validation/stabilization-s11/checks.txt).
   All 25 S11 issues are verified locally. See the [ledger](../gui/fix-ledger.md).
   For the S13 integrated rerun, preserve the separate conversion and value
   results for the three quadratic knot normalizers.
   Run each affected ide-port family with identical models and commands in CLI and GUI.
   Separate internal History output from visible behavior. Resolve each
   distinct live mismatch under a ledger ID. Route numerical, selection,
   visual and long-running job overlaps to N2, T4, R2 or U3.
2. **S12 Residual integration cases.** [FIX-103 and FIX-134 through FIX-139 verified locally](../gui/validation/stabilization-s12/checks.txt).
   FIX-105 verified locally. Carry intermittent FIX-107 into S13 with request tracing. Architecture R2 retains FIX-140.
   Preserve the original FIX-103 controls for the integrated rerun.
   The edge visibility round trip passed, but the command assertion failed.
   Capture the dispatch sequence between toggling edges and reading
   `lastDispatched`. Check the selected action and its exact engine command,
   including a control with a later unrelated command. Preserve the requirement
   that the renderer follow the engine. Reproduce display, display-entry, model,
   section, sketch, design-interaction, evolve-start and evolve-drop from the
   same report. Compare the exact first failed assertion on matched builds.
   Check actual user behavior before changing fixtures. Retest prior
   load-only failures both alone and in their original group. Route each
   remaining failure, including a timeout or skipped dependency, to an
   existing card or create a new scoped issue with an owner. Check older
   implemented entries touched by each group against their original probes.
3. **S13 Handoff.** [Completed on the local build](../gui/validation/stabilization-s13/checks.txt) with 47/49 passes. R2 retains FIX-069 and FIX-140. Repeat these steps on changed inputs. Run the affected groups again from one integrated build.
   Attach the first and final results, coverage changes, unresolved IDs and
   blockers to the handoff. Reopen recurrences. Provide the run IDs to the
   architecture R3 owner for fresh certification. A selected pass cannot
   close unrelated findings or certify a release.
