# Task 66 terminal-state detail diagnosis and proposed remedy

Prepared 2026-10-28 at BASE `9777181487d999b36350f2a512839d29e4c26380`.
Status: **NEEDS_CONTEXT; implementation not started**. The user approved the
separate investigation/fix proposal with "sure, continue". That proposal
explicitly requires stopping if a correction needs engine C, protocol or
generated-source changes. This investigation reached that boundary.

## Confirmed failure

The [bounded F1 attempt](../../research/veal-2026/reports/R3.1-fixed-scale-window-attempt-20261028.json)
preserves runs `20261028-081335-2` and `20261028-081335-3`. Each final
`results.json.engine_state` records:

| Detail | Engine count | Published count |
| --- | --- | --- |
| Bodies | 1 | 1 |
| Parameters | 34 | 34 |
| Quantities | 6 | 2 |
| Constraints | 1 | 0 |
| Boundaries | 0 | 0 |

Both states have `detail_truncated: true`. All eleven `fluid_window_e*`
parameters, the window count/span/step parameters and `fluid_relax_converged`
are present. The two quantities published are `gravity_Gas` and `ggrad_Gas`;
the moment quantities are absent. This is not a lost-certificate-parameter
problem. These observations are diagnostics from preserved failed runs,
not qualified numerical comparisons or retrospectively evaluated gates.

## Source trace

- [bridge_spend](../../src/bridge.c:176) marks the shared detail budget
  truncated when a whole entry cannot fit. The outer protocol remains bounded
  at 65,536 bytes and 2,048 JSON values plus keys.
- [bridge_snapshot_budget](../../src/bridge.c:199) reserves fixed snapshot
  overhead before allocating detail. Raising a list allowance would not
  remove the outer protocol limit and is not proposed.
- [snapshot_locked](../../src/bridge.c:1799) publishes bodies, parameters,
  symbols, quantities, constraints and boundaries in that order against one
  shared budget. Symbol metadata competes with later numerical details.
- [add_parameters](../../src/bridge.c:1214) spends 17 tokens per entry;
  [add_one_symbol](../../src/bridge.c:1246) spends at least 14 per symbol.
  Both recorded states contain symbol metadata for all 34 parameters plus
  two procedures, duplicating parameter names/types before quantities.
  These conservative entry charges differ from actual serialized token counts.
- [add_quantities](../../src/bridge.c:1412) stops at its first entry that
  cannot fit. Later constraints can also be omitted. The resulting global
  truncation marker is expected bridge behavior, not a transport error.
- [parse_element_query](../../src/bridge.c:2060) accepts an optional
  element-page request; it supplies no parameter, quantity or constraint
  metadata pagination or numerical-detail selection. An ordinary state query
  repeats the same allocation order. Element inspection is not a replacement
  for omitted quantity values or certificate parameters.
- [Engine::queryState](../../gui/engine.cpp:177) sends an empty payload;
  [HeadlessWorkspace::queryState](../../gui/mcp/headlessworkspace.cpp:68)
  forwards its result without repairing or filtering the state.
- [critical-fill execution](../../gui/mcp/tools_criticalfill.cpp:198)
  rejects `detail_truncated` before classification. The
  [F1 validator](../../gui/mcp/tools_criticalfill.cpp:283) independently
  rejects truncated history. [runInputs](../../gui/mcp/tools_study.cpp:62)
  also refuses truncated published parameter detail.

The incompatibility is between the complete-state consumer and the bridge's
bounded, unpaged publication of these generated models. The refusal protects
correctness. A Qt-only change that simply accepts the existing truncated
state would violate the approved investigation's requirements. Removing
generated certificate parameters or procedures would change protected source
bytes. No correction within the approved preservation boundary was found.

## Proposed separate implementation card (not authorized by this document)

Add an opt-in, read-only **numerical detail profile** to the existing
`query_state` / `state_snapshot` exchange. This requires a new accepted decision
and optional additive protocol-v1 fields; it does not change framing limits,
REAL serialization, engine physics, generated datafiles or existing empty-query
behavior. Proposed wire names below are a concrete design for review.

1. Advertise `capabilities.state_numerical_details` only in supporting engines.
   Accept optional `query_state.payload.detail_profile: "numerical"` and echo
   `values.detail_profile: "numerical"` only for the matching explicit query.
   Ordinary boundary snapshots and queries without that field retain their
   existing behavior. Reject unknown profiles recoverably. Do not combine the
   new profile with `elements`; use the existing element query separately.
2. A numerical-profile response retains authoritative fixed state/solver
   fields and publishes bodies, parameters, quantities, constraints and
   boundaries against the existing frame budget. Exclude source-assistance
   symbols and optional display-detail lists by definition of this profile;
   document their intentional absence. Keep existing count/listed fields and
   declare any budget omission with `detail_truncated: true`. An oversized
   numerical response still fails; this is not an unlimited-state mechanism.
3. Query through Engine and Workspace, preserving the existing owner-boundary,
   request-ID, generation and revision checks, cancellation and close handling.
   Explicitly recognize the echoed profile only in the corresponding reply;
   never clear a global truncation flag, relabel an old snapshot, or combine
   states from different revisions. Older engines without the capability keep
   their current query path and conservative refusal.
4. Use that profile for scientific study/critical-fill input and result reads
   that require complete numerical state. Retain the complete-state refusal:
   reject a truncated numerical response, missing or contradictory required
   values, a missing profile echo or changed source identity. The F1 criterion
   and all numerical tolerances stay exactly as recorded. Update affected
   callers and shared Workspace test doubles together; do not special-case a
   research project, run ID or feature name.

The F1 profile's actual fit and the precise affected study callers must be
verified during implementation. This design is not a claim that every design
fits, that these failed runs can be repaired, or that any new probe converges.
If the profile still cannot fit this fixture, stop with the diagnostic rather
than raising a limit or dropping numerical details. General detail pagination
would be a separate design.

Proposed allowed file groups: `src/bridge.c`; existing Engine/Workspace and
headless/attached adapters; `gui/mcp/tools_criticalfill.cpp` and affected
`tools_study.cpp` callers; existing protocol/unit/SDK/native verification files;
protocol schema/documentation, a new DECISIONS entry, MCP upkeep and compact
validation evidence. Locate exact symbols and name the concrete files in a
fresh bounded implementation brief before editing. Split the bridge/profile
and client adoption into separate cards if the Tier C size limit requires it.
No generator or scientific record belongs to either implementation card.

Required behavioral checks:

- Real-engine load/query fixtures with enough parameters and symbols to cause
  default truncation, including a disposable copy of the exact generated F1
  source with no solve. Verify unchanged default publication, complete selected
  numerical lists, exact parameter strings, reply identity, and read-only state
  invariance. Test a numerical profile too large to fit, malformed/unknown
  profiles, stale IDs and old-engine fallback. Do not execute a research solve.
- Unit/SDK checks for complete response acceptance, partial/missing profile
  rejection, missing quantities/certificate parameters, fixed F1 guard failures
  and closed/stale workers. Keep existing truncated-state refusal assertions.
- Both pinned builds, focused/all units, protocol CTest plus both harnesses,
  SDK, affected native critical-fill/attach routes, CLI smoke and unchanged
  default generation checks. Use disposable product fixtures only; no scientific
  qualification or research replay. Fix test tolerances before a fixture's first
  run and never widen them.
- A full ordered Task 83 release refresh follows the final executable change
  as a separate card. No visible UI change is proposed.

## Preserved scientific stop

The recorded F1 spans are `5.3947791123221123e-08` and
`5.3882375894431789e-08`, above the unchanged `1e-10` gate at the `10000`
step cap. A state-publication fix cannot qualify them. Do not rewrite their
convergence, volume, topology or reference-energy outcomes; those gates were
not evaluated after the original backend refusal. No replay or scientific retry
is part of the proposed product card. A later science packet needs its own
approval. Recorded usage remains `17677.3059521 / 43200` engine-seconds.

## Validation and review

This card performs source inspection and preservation checks only. The raw
evidence and six recorded workflow hashes were rechecked; all 40 match.
Compact checks are in
[task66-state-diagnosis/checks.txt](validation/task66-state-diagnosis/checks.txt).
Local baseline, audit script, authorization record and report live under
`.sdd/mcp-research/task66-state-diagnosis/`.

Builds, executable suites, live engine queries, scientific jobs and replays:
**NOT RUN**. No executable or generated source changed. SELF-REVIEW: spec PASS
for investigation and required stop; quality APPROVED for this diagnosis and
proposal only. Independent review pending. Product implementation and scientific
qualification remain open.
