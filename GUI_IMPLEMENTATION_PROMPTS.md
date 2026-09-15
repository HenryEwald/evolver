# Surface Evolver GUI implementation prompts

Use these prompts with the same repository open in each new Codex Sol session.
Copy the entire `text` block for one phase; no shared preamble or placeholder
replacement is required. Each block includes its own scope, checks and handoff.

The design source is [GUI_PLAN.md](GUI_PLAN.md). These prompts implement that
plan; they do not replace its contracts or later recorded user decisions. The
native Windows, Qt/process separation, visual model builder and structured
visual programming choices are accepted. Dockable layout is the working
assumption pending a different recorded user preference.

Execution order: **01–20, V01–V14, 21–24**. Complete required continuation/repair
cards before dependent work. Phase V08 may require several family sessions;
phase 21 repeats in bounded batches until both coverage inventories close.
Use the resume prompt at the end when a previous session leaves work unfinished.
A missing tool or unrun acceptance check keeps the affected gate open.

Select phase 01 first. It creates the tracking files used by later sessions;
their absence before that session is expected. Do not paste the entire document
into one session. Session numbers below express order; phase IDs match the plan.

## Prompt index

| Session | Phase | Task |
| --- | --- | --- |
| 1 | [01](#phase-01) | Scope, inventory, baseline |
| 2 | [02](#phase-02) | Native engine feasibility |
| 3 | [03](#phase-03) | Desktop feasibility and layout |
| 4 | [04](#phase-04) | Protocol contract and harness |
| 5 | [05](#phase-05) | Real command bridge |
| 6 | [06](#phase-06) | Input modes, errors, and Stop |
| 7 | [07](#phase-07) | Authoritative state |
| 8 | [08](#phase-08) | Geometry capture |
| 9 | [09](#phase-09) | Integrated viewport |
| 10 | [10](#phase-10) | First complete workflow |
| 11 | [11](#phase-11) | Action registry and guided forms |
| 12 | [12](#phase-12) | Selection and inspector |
| 13 | [13](#phase-13) | Evolution controls |
| 14 | [14](#phase-14) | Mesh operations |
| 15 | [15](#phase-15) | Parameters, bodies and constraints |
| 16 | [16](#phase-16) | Quantities and advanced analysis |
| 17 | [17](#phase-17) | Advanced display fidelity |
| 18 | [18](#phase-18) | Source editor and procedures |
| 19 | [19](#phase-19) | Files, exports and reproducibility |
| 20 | [20](#phase-20) | Checkpoints and recovery |
| 21 | [V01](#phase-v01) | Authoring contracts |
| 22 | [V02](#phase-v02) | Model document and serialization |
| 23 | [V03](#phase-v03) | Source import foundation |
| 24 | [V04](#phase-v04) | Vertex and edge tools |
| 25 | [V05](#phase-v05) | Facet and body tools |
| 26 | [V06](#phase-v06) | Visual expressions |
| 27 | [V07](#phase-v07) | Constraints and boundaries authoring |
| 28 | [V08](#phase-v08) | Quantities and advanced models |
| 29 | [V09](#phase-v09) | Program IR and emitter |
| 30 | [V10](#phase-v10) | Control flow and selectors |
| 31 | [V11](#phase-v11) | Procedures, functions and data |
| 32 | [V12](#phase-v12) | Program text round trip |
| 33 | [V13](#phase-v13) | Author/run integration |
| 34 | [V14](#phase-v14) | Authoring acceptance and gaps |
| 35 | [21](#phase-21) | Coverage closure batches |
| 36 | [22](#phase-22) | Usability and performance |
| 37 | [23](#phase-23) | Packaging and clean-machine install |
| 38 | [24](#phase-24) | Release audit and user guide |

Additional prompts: [resume unfinished work](#resume-unfinished-work) and
[run the next coverage batch](#next-coverage-batch).

<a id="phase-01"></a>

## Phase 01: Scope, inventory, baseline

```text
Implement phase 01 (Scope, inventory, baseline) of GUI_PLAN.md in this repository. Carry out
the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

This is the bootstrap phase. Missing planning/gui/ and coverage files are expected: create
them as part of this task. Record accepted decisions and distinguish the layout assumption
from approval.

Deliverable:
Record user decisions; inventory operations and classify coverage; create architecture
decisions, state-machine draft, representative fixtures, and before-change numerical
transcripts. Capture toolchain/hardware and current build result.

Starting points:
Start with the language tables, command/graphics manual, startup/build files, and
scripts/smoke.cmake. Read the relevant CLAUDE.md architecture sections before preparing
fixtures.

Implementation requirements:
Bootstrap planning/gui/DECISIONS.md, STATUS.md, protocol.md (explicitly draft),
validation.md, and one card per phase under planning/gui/sessions/ for all 38 phases.
Create gui/commands/coverage.csv and
gui/authoring/coverage.csv with traceable source/manual references, statuses, exclusions and
acceptance evidence. Make baseline captures reproducible; never fill missing observations
with estimates. Preserve before-change binaries outside the fixed bin/evolver output
location. Record toolchain failures and the next actionable repair. This phase establishes
the baseline and task cards; it does not build the GUI.

Acceptance gate:
Every capability family has an inventory owner/category; the existing build/smoke result and
baseline energies/residuals are recorded; known toolchain failures are explicit.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/01.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 02 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-02"></a>

## Phase 02: Native engine feasibility

```text
Implement phase 02 (Native engine feasibility) of GUI_PLAN.md in this repository. Carry out
the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 01 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Attempt a minimal native Windows engine build, audit platform macros, threading and GLUT
coupling, and isolate required portability fixes. Preserve the Unix CLI build. Select a
working native C toolchain from evidence; Qt and the separate engine need not share an ABI.

Starting points:
Start with CMakeLists.txt, src/CMakeLists.txt, src/include.h, src/tmain.c, src/machine.c and
the graphics/threading boundary.

Implementation requirements:
Capture actual compiler/linker diagnostics before changes. Audit symbols supplied by
glutgraph.c before replacing its screen backend. Preserve REAL, element ID widths, numerical
behavior and C recovery semantics. Use separate native and Linux caches/output locations.
Record exact native commands and required dependencies. A WSL-only executable cannot satisfy
the native Windows gate.

Acceptance gate:
Native engine starts, loads `cube.fe`, evolves/refines, dumps/reloads, and exits without
requiring a graphics window. Compare to the baseline with stated tolerances. If feasibility
fails, document actual diagnostics and create bounded porting continuation cards; changing
the accepted native Windows requirement needs a user decision.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/02.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 03 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-03"></a>

## Phase 03: Desktop feasibility and layout

```text
Implement phase 03 (Desktop feasibility and layout) of GUI_PLAN.md in this repository. Carry
out the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 02 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Add optional Qt GUI build and a disposable/provisional shell with real docking, console
input, inspector, and a simple OpenGL scene. Pin Qt/compiler and document build steps.

Starting points:
Start with the build decisions and GUI requirements in GUI_PLAN.md sections 3 and 4; use
gui/ for new Qt C++ code.

Implementation requirements:
Use the proposed dockable layout unless a newer user preference is recorded. Deliver real
docking, keyboard focus and an OpenGL context, not just a static mockup. Label provisional
fixture content truthfully. Capture a screenshot or, if visual capture is unavailable,
describe the unverified visual checks. Record native build/run commands; keep the normal CLI
configuration independent of Qt.

Acceptance gate:
Shell builds and opens on the selected platform; docking, focus, DPI, and a real GPU context
work. CLI configuration still works without Qt. Capture a layout screenshot for review.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/03.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 04 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-04"></a>

## Phase 04: Protocol contract and harness

```text
Implement phase 04 (Protocol contract and harness) of GUI_PLAN.md in this repository. Carry
out the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 03 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Finalize envelope/schema, message limits, versions, state transitions, cancellation route,
and C encoding dependency. Add mock engine/client fixtures and malformed/truncated-message
tests.

Starting points:
Start with planning/gui/protocol.md, src/userio.c, src/tmain.c, the native adapter and GUI
process lifecycle.

Implementation requirements:
Specify framing/limits, encoding, chunking, model generations, request/prompt IDs, state
transitions and compatibility. Keep transcript streams separate from control messages.
Define single-owner execution, cancellation outside the command queue, bounded queues and
disconnect recovery. Make the harness verify adversarial transport behavior before freezing
v1; do not write an independent interpreter.

Acceptance gate:
Fragmentation, Unicode, oversized messages, mismatch, disconnect, and interleaved output do
not corrupt framing or hang the harness. Freeze protocol v1 before panel work.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/04.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 05 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-05"></a>

## Phase 05: Real command bridge

```text
Implement phase 05 (Real command bridge) of GUI_PLAN.md in this repository. Carry out the
work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 04 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Connect engine input/output and the dispatcher for startup, load, ordinary commands, and
explicit completion. Add the headless display adapter and lifecycle wiring as needed.

Starting points:
Start with src/tmain.c, src/userio.c, src/command.c, the headless adapter, protocol
implementation and GUI dispatcher.

Implementation requirements:
Connect real commands through the existing interpreter. Preserve script input and output
redirection. Completion must come from a verified interpreter boundary, not prompt-text
matching. Keep every parser/model call on its owner thread and every C recovery boundary
inside C. Use real engine output and values in the integration demonstration.

Acceptance gate:
Real GUI console runs `g 10`, `r`, `g 10`, reports correct completion and results, and shuts
down cleanly. CLI semantics and smoke still pass.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/05.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 06 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-06"></a>

## Phase 06: Input modes, errors, and Stop

```text
Implement phase 06 (Input modes, errors, and Stop) of GUI_PLAN.md in this repository. Carry
out the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 05 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Complete multiline and nested prompt handling, graphics prompt, subshell/file input, error
recovery, cancellation, EOF and crash states. Keep recovery cleanup entirely within C.

Starting points:
Start with prompt(), exec_commands(), kb_error(), graphics/subshell loops, cancellation
checks and IPC receiver scheduling.

Implementation requirements:
Cover more-input prompts, nested read files, graphics input, datafile selection, recoverable
errors, long commands and the context-dependent q behavior. Clear invalid prompt replies and
restore bridge bookkeeping after recovery. Stop must reach a busy engine and acknowledge a
safe stop separately from force termination. Test recovery by running a valid command
afterward.

Acceptance gate:
Valid command works after syntax/recoverable error; prompt-looking output does not fool
state; a long run can stop at a safe point; startup failure and worker crash leave a usable
GUI.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/06.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 07 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-07"></a>

## Phase 07: Authoritative state

```text
Implement phase 07 (Authoritative state) of GUI_PLAN.md in this repository. Carry out the
work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 06 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Add capability queries, model generations/revisions, summary values, parameter/quantity
metadata and invalidation. Query state at safe boundaries without changing numerical
behavior.

Starting points:
Start with the bridge state schema, src/command.c, src/variable.c, src/quantity.c and
relevant metadata accessors.

Implementation requirements:
Expose capabilities, summary values and on-demand metadata with session/model/revision tags.
Preserve REAL precision through round-trippable values and explicit non-finite handling.
Distinguish pending UI edits from applied engine values. Publish at coherent safe
boundaries; state inspection must not call recalc or otherwise change solver behavior.

Acceptance gate:
Typed commands and errors update counts, values, and capability enablement accurately; stale
replies are ignored; no-op numeric editing preserves precision.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/07.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 08 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-08"></a>

## Phase 08: Geometry capture

```text
Implement phase 08 (Geometry capture) of GUI_PLAN.md in this repository. Carry out the work,
not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 07 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Implement the `graphgen` snapshot backend and source-ID/transform mapping, without GUI
interaction features. Add snapshot fixtures and cleanup tests.

Starting points:
Start with src/graphgen.c, struct graphdata and callback declarations in src/extern.h,
src/glutgraph.c and src/display.c.

Implementation requirements:
Define coordinate spaces, applied transforms and source identity mapping explicitly. Capture
immutable complete snapshots, including orientation/colors and transformed copies. Never
retain command-lifetime pointers. Restore callbacks and clean partial snapshots on
recoverable errors, including exporter interactions. Separate rendering approximation from
authoritative numerical geometry.

Acceptance gate:
Cube/string/periodic/curved samples produce finite, correctly mapped primitives. Export
callbacks and state recover after an induced capture failure; incomplete snapshots are never
published.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/08.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 09 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-09"></a>

## Phase 09: Integrated viewport

```text
Implement phase 09 (Integrated viewport) of GUI_PLAN.md in this repository. Carry out the
work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 08 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Consume complete snapshots in QOpenGLWidget; implement basic faces/edges, camera controls,
fit, and redraw. Establish camera synchronization.

Starting points:
Start with the snapshot consumer, GUI viewport, graphics-mode adapter and the documented
camera/coordinate contract.

Implementation requirements:
Implement real rendering from complete engine snapshots and camera synchronization. Keep
dragging responsive with local previews; commit views through a valid engine boundary.
Handle missing/failed contexts visibly. Test typed s/graphics commands, q semantics and
viewport controls in one application window without opening GLUT.

Acceptance gate:
The cube evolves in the same window as its console; typed graphics/view commands agree with
pointer navigation; no GLUT window opens in bridge mode.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/09.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 10 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-10"></a>

## Phase 10: First complete workflow

```text
Implement phase 10 (First complete workflow) of GUI_PLAN.md in this repository. Carry out
the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 09 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Add Open, Save Snapshot, Step, run count, Stop, Refine, energy/residual status, basic
history, busy/input-needed states and recent files.

Starting points:
Start with the dispatcher, authoritative state, embedded viewport and console; use
fe/cube.fe as the main journey.

Implementation requirements:
Deliver Open, Save Snapshot, Step, run count, Stop, Refine, summary/residual status, history
and busy/input-needed states. Demonstrate open -> button evolution -> typed refinement ->
body inspection/edit using available controls -> evolve -> save -> CLI reload. Fill only the
minimal missing controls needed for this journey; full inspector and registry expansion have
later phases.

Acceptance gate:
Complete the example journey in section 3 and reload the saved surface in CLI. This is the
first usable milestone, not the full GUI release.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/10.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 11 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-11"></a>

## Phase 11: Action registry and guided forms

```text
Implement phase 11 (Action registry and guided forms) of GUI_PLAN.md in this repository.
Carry out the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 10 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Build shared action metadata, action search, form generation, parameter validation, command
preview, manual links, and capability filtering. Convert the first workflow controls to this
shared path.

Starting points:
Start with gui/commands/coverage.csv and the working controls from phase 10; inspect local
manual syntax for each migrated action.

Implementation requirements:
Make controls and action search share parameter schemas, capability rules and command
dispatch. Provide numeric/expression, enum, file, selection and count fields with help and
command previews. Prefer explicit commands; handle user-redefined letters truthfully. A raw
command pasted into the console does not count as a guided form.

Acceptance gate:
Test numeric/expression, enum, file, element-selector and repeat-count forms. An
unknown/disabled capability is explained; redefinable letters are handled truthfully.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/11.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 12 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-12"></a>

## Phase 12: Selection and inspector

```text
Implement phase 12 (Selection and inspector) of GUI_PLAN.md in this repository. Carry out
the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 11 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Implement picking, source-element resolution, orientation display, paged element browsing,
property queries, and supported attribute edits.

Starting points:
Start with snapshot source mappings, packed/oriented IDs in src/storage.h and
src/skeleton.h, and on-demand engine property queries.

Implementation requirements:
Treat model generation plus typed/oriented element identity as the selection key. Map
periodic copies to their sources and flag synthetic display points as non-editable. Page
large collections; revalidate selection after topology changes and reload. Apply edits
through the common engine path, never by writing rendering buffers.

Acceptance gate:
Pick/edit fixtures with overlapping periodic copies and curved surfaces; deleted/recycled
IDs cannot affect the wrong element; UI and typed edits reconcile.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/12.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 13 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-13"></a>

## Phase 13: Evolution controls

```text
Implement phase 13 (Evolution controls) of GUI_PLAN.md in this repository. Carry out the
work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 12 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Add verified first-order solver/scale settings, conjugate-gradient controls, convergence
stopping and history plots. Limit scope to first-order evolution.

Starting points:
Start with src/iterate.c, src/command.c, documented optimization controls and registry
metadata.

Implementation requirements:
Keep scope to first-order evolution, scale/conjugate-gradient controls, convergence criteria
and history plots. Match button and console command sequences on cube and mound, recording
energy/residual tolerances. Plotting, status reads and convergence scheduling must not
silently change solver settings or execution semantics. Keep Hessian workflows for phase 16.

Acceptance gate:
GUI actions and equivalent typed commands produce matching energies and constraint residuals
on cube and mound; thresholds, Stop, and plotting do not alter solver execution.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/13.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 14 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-14"></a>

## Phase 14: Mesh operations

```text
Implement phase 14 (Mesh operations) of GUI_PLAN.md in this repository. Carry out the work,
not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 13 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Add refinement/equiangulation/averaging and supported deletion/pop operations with
whole-model/selection scope. Split off a continuation if an operation family needs engine
changes.

Starting points:
Start with src/trirevis.c, src/modify.c, src/veravg.c, relevant pop routines, command
definitions and selection dispatch.

Implementation requirements:
Expose explicit whole-model versus selected scope. Preserve topology/orientation, fixed
attributes and supported representation/model-order behavior. Verify with appropriate
consistency checks and CLI-equivalent sequences. If a complex operation family exceeds this
bounded task, create a concrete continuation card and finish its required gate before
dependent use.

Acceptance gate:
Representative selected/whole-model operations preserve documented topology/orientation
invariants; checks run; selection refreshes after topology changes.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/14.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 15 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-15"></a>

## Phase 15: Parameters, bodies and constraints

```text
Implement phase 15 (Parameters, bodies and constraints) of GUI_PLAN.md in this repository.
Carry out the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 14 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Add structured parameter/body editors, volume/pressure controls, constraint and boundary
inspection/assignment, with representation-specific availability.

Starting points:
Start with body/parameter accessors, src/cnstrnt.c, src/boundary.c, src/fixvol.c and
relevant local manual pages.

Implementation requirements:
Provide runtime inspection and supported edits with clear pending/applied values, capability
enablement and source-declaration distinctions. Validate fixed vertices, boundary
membership, pressures/target volumes and residuals. Reuse expression-capable forms without
rounding authoritative values during no-op edits.

Acceptance gate:
Changes match typed operations; fixed vertices, parameterized boundaries and volume
constraints behave correctly. Clearly separate runtime edits from source declarations.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/15.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 16 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-16"></a>

## Phase 16: Quantities and advanced analysis

```text
Implement phase 16 (Quantities and advanced analysis) of GUI_PLAN.md in this repository.
Carry out the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 15 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Add quantity/method-instance inspection and supported settings, Hessian/second-order
operation forms, and consistency/diagnostic workflows. Use the registry; do not implement
new numerical methods.

Starting points:
Start with src/quantity.c, quantity metadata, src/hessian.c and related implemented
commands; inspect optional METIS capability reporting.

Implementation requirements:
Expose existing quantity/method-instance settings, Hessian/second-order forms and diagnostic
workflows. Reuse the registry and engine execution; implement no new numerical methods. Test
named quantities and second-order commands against CLI results and record accurate disabled
states for unavailable build capabilities.

Acceptance gate:
A named-quantity case and a Hessian workflow match CLI results; missing METIS/other optional
capabilities are represented accurately.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/16.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 17 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-17"></a>

## Phase 17: Advanced display fidelity

```text
Implement phase 17 (Advanced display fidelity) of GUI_PLAN.md in this repository. Carry out
the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 16 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Complete clipping/slicing, periodic modes, front/back colors, labels, projections,
higher-order display and remaining supported graphics controls.

Starting points:
Start with src/graphgen.c, src/grapher.c, src/glutgraph.c, exporter behavior and
doc/graphics.htm.

Implementation requirements:
Close display families for clipping/slicing, periodic modes, front/back colors, labels,
projections and supported higher-order/simplex views. Ensure transformations happen exactly
once and camera settings agree with exports. Use representative legacy visual/export
fixtures and retain source selection identity after tessellation/clipping.

Acceptance gate:
Compare against legacy display/export fixtures; clipping and wrapping occur once; oriented
colors and source selection are correct. Record any unsupported graphics capability
explicitly.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/17.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 18 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-18"></a>

## Phase 18: Source editor and procedures

```text
Implement phase 18 (Source editor and procedures) of GUI_PLAN.md in this repository. Carry
out the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 17 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Add `.fe`/`.cmd` tabs, syntax support, local help, symbol/function assistance, run
selection/file, procedure forms, and diagnostics. Avoid writing a second Evolver parser.

Starting points:
Start with the shared dispatcher, source diagnostics, procedure metadata and the local
language/manual files.

Implementation requirements:
Implement .fe/.cmd editing, run selection/file, completion/help and procedure forms using
the existing engine. Resolve includes and paths with the correct working directory. Preserve
unsaved editor text separately from engine state. This source editor is required, but does
not substitute for the later visual builder/programmer.

Acceptance gate:
Existing sample scripts run unchanged; includes and working directories resolve correctly;
source errors navigate to the correct file/line; unsaved editor text is distinguished from
engine state.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/18.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 19 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-19"></a>

## Phase 19: Files, exports and reproducibility

```text
Implement phase 19 (Files, exports and reproducibility) of GUI_PLAN.md in this repository.
Carry out the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 18 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Add all supported export forms, history-to-script export and workspace persistence. Audit
what dump/reload actually preserves; document checkpoint scope.

Starting points:
Start with src/dump.c, src/display.c, existing export commands, history records and
workspace state.

Implementation requirements:
Distinguish source Save, runtime Save Snapshot, workspace Save and screenshot/export
actions. Verify actual formats rather than file existence alone. Export runnable history
scripts and record dependency/build settings. Audit dump/reload fidelity before writing the
checkpoint contract for phase 20.

Acceptance gate:
A saved script executes in CLI; exported fixtures open/validate; source, snapshot and
workspace saves cannot be confused; camera/export state agrees.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/19.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 20 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-20"></a>

## Phase 20: Checkpoints and recovery

```text
Implement phase 20 (Checkpoints and recovery) of GUI_PLAN.md in this repository. Carry out
the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 19 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Implement validated checkpoint creation/restore, crash restart, recovery choices and bounded
autosave policy. Do not implement generic inverse-command Undo.

Starting points:
Start with the phase 19 fidelity audit, dump/reload behavior, process restart and workspace
persistence.

Implementation requirements:
Implement labeled checkpoints only for validated state, bounded autosave, explicit restore
and crash recovery. Preserve dependencies and distinguish authored documents from live
simulation. Do not promise universal numerical Undo, reconstruction of optimizer/random
state not actually saved, or reversal of external file/shell effects.

Acceptance gate:
Restore an evolved/refined fixture within documented fidelity; corrupt/incomplete
checkpoints are rejected; external side effects are never claimed to be reversed.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/20.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase V01 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-v01"></a>

## Phase V01: Authoring contracts

```text
Implement phase V01 (Authoring contracts) of GUI_PLAN.md in this repository. Carry out the
work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 20 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Specify model/program IR, stable authoring IDs, source maps, lossless-source strategy, undo
boundaries, complete construct inventory and text/visual transitions. Reuse accepted
protocol and action registry.

Starting points:
Start with GUI_PLAN.md section 10, both coverage inventories, accepted action/protocol
contracts, src/datafile.lex and src/command.yac.

Implementation requirements:
Specify model and program intermediate representations, stable authoring IDs, source maps,
comment/format preservation, text/visual synchronization and author-document undo. Inventory
all declaration/expression/control-flow families and create bounded continuation cards for
large families. Keep the accepted structured-block style and the engine as execution
authority.

Acceptance gate:
Map each datafile/language family to a visual representation and test fixture. No silent
restriction to only cubes or fixed macros. Publish required continuation cards for unusually
large grammar families.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/V01.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase V02 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-v02"></a>

## Phase V02: Model document and serialization

```text
Implement phase V02 (Model document and serialization) of GUI_PLAN.md in this repository.
Carry out the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase V01 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Implement structured vertices, edges, oriented facets, bodies and basic declarations,
deterministic `.fe` emission and engine validation. Begin with linear soap films.

Starting points:
Start with V01's model/source contract, datafile manual, src/lexinit.c, src/dump.c and
fe/cube.fe.

Implementation requirements:
Implement a minimal structured linear-soap-film document with deterministic readable .fe
emission and disposable-engine validation. Preserve oriented references and stable authoring
IDs distinct from runtime IDs. Cover duplicate/missing references and invalid incidence.
Avoid mutating the active simulation to validate a candidate document.

Acceptance gate:
Emit/load the same cube geometry and constraints as a hand-authored fixture; invalid
references/orientation produce actionable diagnostics.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/V02.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase V03 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-v03"></a>

## Phase V03: Source import foundation

```text
Implement phase V03 (Source import foundation) of GUI_PLAN.md in this repository. Carry out
the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase V02 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Implement lossless document/source association, include references, parser/import adapters
and diagnostic mapping for the initial model subset. Keep this code outside the numerical
engine.

Starting points:
Start with the lossless-source contract and V02 document; inspect datafile grammar and
existing include/source-location behavior.

Implementation requirements:
Import the initial model subset into structured data with source spans, preserved
comments/untouched regions and explicit include references. Keep invalid source intact and
retain the last valid document. Preserve currently unsupported syntax as labeled opaque
regions, add coverage gaps, and do not claim those regions are visually editable.

Acceptance gate:
Import/edit/save the fixture with preserved comments and untouched regions; invalid source
is retained; no partial import overwrites a valid document.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/V03.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase V04 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-v04"></a>

## Phase V04: Vertex and edge tools

```text
Implement phase V04 (Vertex and edge tools) of GUI_PLAN.md in this repository. Carry out the
work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase V03 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Add empty model/template start, placement/snapping, coordinate tables, edge construction,
selection and author-document undo/redo.

Starting points:
Start with Author workspace integration, V02/V03 document APIs, existing viewport selection
and command history separation.

Implementation requirements:
Add empty/template start, vertex placement, snapping, exact coordinate tables, edge
connection and author-document undo/redo. Include a numerical editing path suitable for
coordinates that cannot be placed with a 3D mouse. Build a string and cube wireframe
visually without requiring source syntax.

Acceptance gate:
Construct and edit a string and a cube's wireframe without source syntax; document undo is
exact and never misrepresented as simulation Undo.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/V04.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase V05 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-v05"></a>

## Phase V05: Facet and body tools

```text
Implement phase V05 (Facet and body tools) of GUI_PLAN.md in this repository. Carry out the
work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase V04 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Add oriented loop construction, facet reversal, body assembly, normals, validity overlays
and explicit preview/apply.

Starting points:
Start with the oriented model document, construction tools and disposable-engine validation.

Implementation requirements:
Add oriented facet-loop construction/reversal, body assembly, normal/validity overlays and
basic body volume assignment. Reuse available scalar fields; the general visual-expression
builder follows in V06. Build a closed cube, detect broken/reversed incidence, explicitly
apply it to simulation and evolve it. Preserve authoring history separately from engine
topology changes.

Acceptance gate:
Build a closed cube, assign volume and evolve it; detect a deliberately broken loop and
reversed incidence before simulation.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/V05.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase V06 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-v06"></a>

## Phase V06: Visual expressions

```text
Implement phase V06 (Visual expressions) of GUI_PLAN.md in this repository. Carry out the
work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase V05 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Add expression tree/model, formula display, symbol/function picker, type/arity validation,
numerical literal precision and text-expression import.

Starting points:
Start with the expression IR contract, local expression grammar/functions and shared
parameter schemas.

Implementation requirements:
Implement a visual expression tree and formula display with literals, symbols, attributes,
math functions, comparisons/boolean operations and aggregates. Validate arity/types without
creating a second numerical evaluator. Support text-expression import and REAL-preserving
literals. Record and split remaining grammar families into concrete continuation cards.

Acceptance gate:
Build parameterized arithmetic, attribute, boolean and aggregate expressions visually;
generated expressions evaluate identically in Evolver. Expand missing grammar families
through continuation cards.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/V06.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase V07 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-v07"></a>

## Phase V07: Constraints and boundaries authoring

```text
Implement phase V07 (Constraints and boundaries authoring) of GUI_PLAN.md in this
repository. Carry out the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase V06 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Add parameter, level-set constraint and parametric boundary declarations and assignments
using V06; maintain source and IR mappings.

Starting points:
Start with V06 expressions, the model declarations document, doc/constrnt.htm,
boundary/datafile documentation and implemented engine syntax.

Implementation requirements:
Add visual parameter, level-set constraint and parametric boundary declarations, formulas
and assignments. Maintain source mappings and clear dimensional/domain information. Create a
constrained parameterized fixture visually and compare generated-source behavior/residuals
with an equivalent handwritten model.

Acceptance gate:
Create a constrained parameterized model from an empty/template document, validate it and
compare constraint residuals to handwritten source.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/V07.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase V08 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-v08"></a>

## Phase V08: Quantities and advanced models

```text
Implement phase V08 (Quantities and advanced models) of GUI_PLAN.md in this repository.
Carry out the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase V07 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Add quantity/method-instance declarations and integrands, representation/order,
periodic/symmetry settings and higher-dimensional coordinate/incidence editing. Split into
numbered family continuation cards where needed.

Starting points:
Start with the authoring inventory and document schema, quantities/method instances,
periodic/symmetry declarations and model representation/order settings.

Implementation requirements:
This phase has multiple families: if not already split, create concrete V08-01, V08-02, etc.
cards and select one coherent family for this session. Complete that family's declarations,
visual forms, source round trip and representative fixture. Record the exact next V08 card.
Keep V08 incomplete until quantities, periodic/symmetry, model order and
higher-dimensional/incidence families meet its gate; do not replace them with raw source
fields.

Acceptance gate:
Author/load representative named-quantity, periodic and higher-order/simplex cases. All
remaining declaration families have explicit cards and remain outstanding until completed.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/V08.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. Record the next V08 family until
its whole gate passes; only then name V09. Stop after this phase or selected bounded
continuation; do not start the next phase in this session.
```

<a id="phase-v09"></a>

## Phase V09: Program IR and emitter

```text
Implement phase V09 (Program IR and emitter) of GUI_PLAN.md in this repository. Carry out
the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase V08 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Implement program document, ordered command blocks, variables/assignment, source mapping and
deterministic `.cmd`/read-section emission.

Starting points:
Start with the program IR/source-map contract, action registry and visual expression
builder.

Implementation requirements:
Implement ordered operation and assignment blocks with variables, program document
persistence and deterministic .cmd/read-section generation. Reuse action forms inside
blocks. Execute the emitted program through Evolver as a whole; do not implement a GUI-side
evaluator. Compare evolve/refine/report output and effects with a handwritten sequence.

Acceptance gate:
A visually authored evolve/refine/report sequence executes in the original CLI with the same
results and output ordering.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/V09.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase V10 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-v10"></a>

## Phase V10: Control flow and selectors

```text
Implement phase V10 (Control flow and selectors) of GUI_PLAN.md in this repository. Carry
out the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase V09 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Add sequence/repetition, conditionals, loop bodies, element generators/selectors and
flow-control blocks based on the existing grammar.

Starting points:
Start with program IR, expression builder and the actual command grammar's
scope/control-flow rules.

Implementation requirements:
Implement sequence/repetition, conditionals, loops, element generators/selectors and
supported flow-control blocks. Preserve order, scope and side effects. Explain invalid
nesting/bindings and test nested control flow plus element-scoped edits against the original
engine. Create bounded continuation cards for missing required constructs.

Acceptance gate:
Nested branches/loops and element-scoped edits preserve order, scope and effects compared
with handwritten scripts; invalid connections/nesting are explained.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/V10.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase V11 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-v11"></a>

## Phase V11: Procedures, functions and data

```text
Implement phase V11 (Procedures, functions and data) of GUI_PLAN.md in this repository.
Carry out the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase V10 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Add custom procedures/functions, arguments/returns, local variables, arrays/indexing,
callable browser and expression bindings.

Starting points:
Start with procedure/function grammar, symbol metadata, program IR and expression bindings.

Implementation requirements:
Implement custom procedures/functions, arguments/returns, local variables, arrays/indexing
and callable discovery. Make bindings explicit and preserve scope and side-effect order.
Visually create and execute a parameterized procedure and function using local data/arrays;
compare outputs with handwritten source.

Acceptance gate:
Create and call a user-defined parameterized procedure and function entirely visually;
scoping, arrays and return values match the engine.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/V11.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase V12 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-v12"></a>

## Phase V12: Program text round trip

```text
Implement phase V12 (Program text round trip) of GUI_PLAN.md in this repository. Carry out
the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase V11 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Extend import and lossless source support to programs, redefinitions and remaining supported
constructs; synchronize edits and preserve source maps.

Starting points:
Start with V03 lossless-source infrastructure, V09-V11 program constructs, grammar inventory
and source maps.

Implementation requirements:
Import supported programs and redefinitions, synchronize valid text/visual edits and
preserve comments/source spans where possible. Invalid text remains intact with the last
valid visual state available. Verify semantic round trips; every opaque current built-in
construct still needing a visual editor/import path must remain a tracked gap with a
continuation card.

Acceptance gate:
Text-to-visual-to-text preserves tested semantics; invalid edits never destroy source or
last-valid visual state. Opaque built-in constructs create outstanding coverage cards.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/V12.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase V13 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-v13"></a>

## Phase V13: Author/run integration

```text
Implement phase V13 (Author/run integration) of GUI_PLAN.md in this repository. Carry out
the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase V12 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Connect author documents, procedures, console history-to-program import, Run/Stop, source
diagnostics and checkpoint workflows. Prefer whole-program execution to per-block dispatch
that would alter scope.

Starting points:
Start with model/program authoring, dispatcher, console history, diagnostics and checkpoint
workflows.

Implementation requirements:
Connect explicit author/apply/run transitions, whole-program Run/Stop, history-to-program
import and block/source error navigation. Do not overwrite unsaved documents or silently
reconstruct generator history from an evolved snapshot. Demonstrate building a model,
writing a custom visual program, mixing typed commands and reproducing saved .fe/.cmd in
CLI.

Acceptance gate:
Create a model visually, author a custom evolution program, run it, mix in typed commands,
save both `.fe`/`.cmd`, and reproduce in CLI. Error navigation selects the correct block.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/V13.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase V14 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-v14"></a>

## Phase V14: Authoring acceptance and gaps

```text
Implement phase V14 (Authoring acceptance and gaps) of GUI_PLAN.md in this repository. Carry
out the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase V13 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Run blank-document user journeys, import/edit/reload cases, full
expression/control-flow/declaration coverage review and authoring performance checks.

Starting points:
Start with the entire Author workspace, source round-trip fixtures and
gui/authoring/coverage.csv.

Implementation requirements:
Run blank-document construction/programming journeys and review every declaration,
expression and control-flow family. Publish authoring coverage separately from operational
controls. Create explicit continuation cards for unmet agreed capabilities; record that full
release remains incomplete. A source-only or opaque-code workflow cannot count as full
visual support.

Acceptance gate:
Publish visual-authoring coverage separately from operational UI coverage. Create numbered
continuation cards for every unmet agreed capability; phase 21 must close them before full
release.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/V14.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 21 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-21"></a>

## Phase 21: Coverage closure batches

```text
Implement phase 21 (Coverage closure batches) of GUI_PLAN.md in this repository. Carry out
the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase V14 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
After V01–V14, generate numbered cards `21a`, `21b`, etc. from unfinished operation and
authoring inventory rows; each new session handles one family and at most 8–12 comparable
operations, fewer for complex forms. Include startup controls, declarations, selectors and
uncommon command/language families.

Starting points:
Start with gui/commands/coverage.csv, gui/authoring/coverage.csv, all outstanding session
cards and GUI_PLAN.md section 5.

Implementation requirements:
Implement one bounded coverage batch this session. Prefer an existing next card; otherwise
create/select 21a, 21b, etc. for one family and at most 8-12 comparable operations, fewer
for complex authoring. Supply real guided/visual behavior and engine-equivalence evidence.
Finish the current batch and record the next exact batch. Keep phase 21 incomplete while
required gaps or unapproved scope exclusions remain; only a complete coverage audit unlocks
phase 22.

Acceptance gate:
For this session, pass the selected batch card's gate. For completion of phase 21 as a
whole: Each card supplies visual behavior, engine equivalence evidence, help links and
updated coverage. Continue new sessions until the full-release gate in section 5 is met for
both operation and visual-authoring coverage. A generic raw-command or raw-code box does not
close a row.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/21.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. Record the next coverage batch
until all required coverage passes; only then name phase 22. Stop after this phase or
selected bounded continuation; do not start the next phase in this session.
```

<a id="phase-22"></a>

## Phase 22: Usability and performance

```text
Implement phase 22 (Usability and performance) of GUI_PLAN.md in this repository. Carry out
the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 21 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Run keyboard-only and expert/novice journeys, DPI/layout checks, output stress, large-mesh
profiling and queue/memory checks; optimize measured issues.

Starting points:
Start with recorded hardware/fixtures, performance targets, both completed coverage audits
and automated/manual GUI journeys.

Implementation requirements:
Measure keyboard/DPI/accessibility, large geometry, transcript flooding, long solves, Stop
latency and memory/queue bounds. Separate GUI acknowledgment from engine cancellation
latency. Profile serialization, transfer, upload and rendering before optimizing. Preserve
numerical behavior and publish actual measurements, not target values as results.

Acceptance gate:
Record observed times and memory against section 6 targets. All core workflows work without
mouse-only access; heavy output and long solves leave controls responsive.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/22.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 23 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-23"></a>

## Phase 23: Packaging and clean-machine install

```text
Implement phase 23 (Packaging and clean-machine install) of GUI_PLAN.md in this repository.
Carry out the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 22 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Package GUI, engine, sample models and offline help for native Windows. Resolve assets
without relying on a developer shell's EVOLVERPATH; include dependency/license notices.

Starting points:
Start with recorded native toolchains, dependency versions, asset discovery and
workspace/file handling.

Implementation requirements:
Produce a native Windows distribution containing the GUI, engine, offline manual, samples
and appropriate notices. Test outside developer PATH/EVOLVERPATH and without WSL. Exercise
spaces/non-ASCII paths, saves/reloads, install/uninstall and graphics startup. If a clean
machine or signing credentials are unavailable, identify exactly which validation or signing
step remains; do not claim a clean-machine pass.

Acceptance gate:
Install/run on a clean Windows machine without development tools or WSL; paths with
spaces/non-ASCII characters, launch, save/reload and uninstall behave correctly.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/23.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. After successful completion, name
phase 24 as next. Stop after this phase or selected bounded continuation; do not start the
next phase in this session.
```

<a id="phase-24"></a>

## Phase 24: Release audit and user guide

```text
Implement phase 24 (Release audit and user guide) of GUI_PLAN.md in this repository. Carry
out the work, not just a proposed plan.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Prerequisite: phase 23 and any required prerequisite continuations must have evidence of
passing. If evidence is missing, check it; if required work is unfinished, diagnose and
finish the smallest necessary repair or write its concrete continuation card before
attempting dependent features. Do not silently skip a gate.

Deliverable:
Run the full acceptance matrix, publish coverage/exclusions, produce GUI tutorials for
common tasks and a terminal-to-GUI reference, and finalize the release checklist.

Starting points:
Start with all phase/continuation evidence, coverage inventories, validation matrix and the
packaged Windows application.

Implementation requirements:
Run release-level numerical, CLI, GUI, recovery, authoring and install checks. Write
tutorials and terminal-to-GUI guidance including a from-scratch model and custom visual
program. Publish a local coverage/limitations report and release checklist. Full completion
requires both operational and authoring coverage and actual gate evidence; keep
failed/unavailable checks open and seek a focused decision for any proposed scope reduction.

Acceptance gate:
Numerical comparison, CLI smoke, GUI journeys, recovery, coverage and install gates pass on
the selected matrix. Report remaining limitations and secure approval for any scope
reduction before calling the GUI complete.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update planning/gui/STATUS.md and planning/gui/sessions/24.md (plus the selected
continuation card, if any), relevant decisions/contracts and coverage evidence. Record
changed files, checks/results, failures, and the exact next task. Mark complete only when
this phase's gate passes. If work remains, leave it incomplete and write a bounded
continuation with its own gate and next copy/paste prompt. Report full release completion
only when all required gates and continuation cards are satisfied. Stop after this phase or
selected bounded continuation; do not start the next phase in this session.
```

<a id="resume-unfinished-work"></a>

## Resume unfinished work

Paste this unchanged when a phase was interrupted, needs another session, or you
want the recorded handoff to choose the next task.

```text
Resume the first unfinished required GUI implementation task in this repository. Use
GUI_PLAN.md and recorded repository state; do not assume access to earlier chat.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Read STATUS.md's exact next task and its session/continuation card. Check actual code and
acceptance evidence. Prefer its unfinished prerequisite repair or continuation over a later
feature phase. If STATUS.md is absent, inspect existing work and reconstruct a minimal
evidence-based handoff; if implementation has not started, execute phase 01 using
GUI_IMPLEMENTATION_PROMPTS.md.

Implement one bounded recorded task to its gate. Phase order is 01-20, V01-V14, 21-24. Reuse
the selected phase's full prompt in GUI_IMPLEMENTATION_PROMPTS.md and its plan requirements.
Do not repeat completed work merely because this session is new. A failed/unrun prerequisite
cannot be inferred to have passed.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update STATUS.md, the selected session/continuation card, relevant contracts and coverage
evidence. State what passed, what remains and the exact next task. If more work is required,
write its bounded continuation card and a ready-to-paste prompt. Mark the parent phase
complete only after its entire acceptance gate passes. Stop after the selected task.
```

<a id="next-coverage-batch"></a>

## Next coverage batch

Repeat this unchanged in fresh sessions after visual authoring is complete until
phase 21's full coverage gate passes. Use the resume prompt for V08 family work.

```text
Implement the next single phase-21 coverage batch for the Surface Evolver GUI. This is a
bounded implementation session, not permission to complete every remaining family at once.

Read AGENTS.md, the relevant directory AGENTS.md files and CLAUDE.md sections, and
GUI_PLAN.md. Inspect git status and preserve unrelated work and Claude configuration. Read
planning/gui/DECISIONS.md, planning/gui/STATUS.md, planning/gui/protocol.md,
planning/gui/validation.md and this phase's card when present; inspect actual implementation
before editing. Resolve routine implementation details yourself. Ask a focused question
when a new choice materially changes behavior, scope or an accepted contract; continue
independent work while awaiting an answer.

Keep the accepted design: native Windows, Qt 6 Widgets/C++ GUI, isolated C engine,
integrated console/viewport, visual model builder, and structured program blocks/visual
expressions synchronized with source. Use recorded user decisions; do not ask to approve
them again. The dockable layout remains the working assumption unless updated.

Verify phases 01-20 and V01-V14 and their prerequisite continuations have passed. If not,
use the resume workflow in GUI_IMPLEMENTATION_PROMPTS.md to address the first required
unfinished task; do not skip ahead.

Read gui/commands/coverage.csv and gui/authoring/coverage.csv. Select STATUS.md's next
batch; otherwise choose the next unmet family and create the next unused 21a/21b/etc.
session card. Specify exact coverage row IDs and no more than 8-12 comparable operations,
fewer for complex expressions, declarations or program constructs. Implement that batch
only.

For every selected capability, provide a discoverable control/guided form or required visual
editor, its actual engine mapping, local help, valid/invalid cases and representative
engine-equivalence evidence. Reuse the established action registry, program/model
representations and protocol. Raw command/source boxes or opaque blocks do not close visual
coverage. Handle unavailable capabilities accurately; do not invent exclusions to increase
the percentage.

Run this phase's acceptance gate and applicable AGENTS.md checks, including the legacy
build/smoke and relevant sample for executable changes, native GUI/engine checks where
applicable, and git diff --check. Documentation-only changes need path/link and whitespace
checks. Record actual commands, results, numerical tolerances and unavailable checks; never
substitute a mock or headless pass for required real-engine/graphics validation.

Update both affected coverage records, the selected batch card and STATUS.md with actual
evidence and the exact next batch. Audit totals, aliases, capability restrictions,
source-only cases and exclusions separately. Keep phase 21 incomplete until every required
gap is closed or a scope change is explicitly accepted. If all coverage gates pass, record
phase 22 as next. Stop after this batch; do not start phase 22 now.
```
