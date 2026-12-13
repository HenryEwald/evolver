# Surface Evolver desktop architecture review and implementation plan

11 December 2026 · Windows Qt GUI, engine client, embedded and stdio MCP, verification and packaging

**Recommendation — hold production sign-off.** Start with P0. A long session can lose its engine to diagnostic accounting, recovery can select another session's dump, and the agent's effective permission can differ from what the user chose. These are reachable code paths with concrete consequences. Fix them in place before moving classes. No feature retirement, toolkit change, new dependency or engine rewrite is proposed.

This is a source and history review at `4425d6eb` with local edits present, including D-264 and an untracked control sweep. The review did not build or run the product. Observations below describe source behavior or cite prior evidence. Race scenarios and stress tests are work to run. Prior successes belong to their original binaries. The cards propose changes, they do not amend [accepted decisions](DECISIONS.md). Recheck current HEAD, dirty files and [the ledger](fix-ledger.md) before starting. Never overwrite concurrent edits.

## How to take the next session

1. Start at **A1** unless another session owns checkpoints. Independent starting points are B1, C1, D1 and R1. A1–A4 share code and should run in order. Keep one writer per shared file, especially shell.h, main.cpp, CMakeLists.txt, STATUS and DECISIONS.
2. Read root and [GUI instructions](../../gui/AGENTS.md), the relevant directory instructions, [status](STATUS.md), [architecture](../../gui/ARCHITECTURE.md), [protocol](protocol.md), [validation](validation.md) and the decisions named on the card. Source paths below are relative to `gui/` unless explicitly rooted. Search the symbol first. Line numbers identify this review's snapshot.
3. Take one numbered slice at a time. Capture a failing case first, fix only that behavior, verify the affected routes, then extract a seam if needed in a separate change. Split a large card at the numbered steps. Follow MR-16 for agent work. Preserve a buildable tree at each handoff.
4. Use the runbook below. Record baseline, commit, changed binaries and hashes, exact commands, first failures, final evidence, remaining risks and next card. Update ledger status only with a fix commit and evidence. Mark a card complete only when its exit tests pass. A changed contract needs a decision with the concrete incompatibility first.

| Order | Deliverable | Depends on | Exit |
|---|---|---|---|
| P0 A1–A4 | Safe checkpoint ownership, autosave, recovery and file commits | A1 first | No unrelated deletion, lost previous save or cross-session recovery |
| P0 B0–B2 | Test isolation, attached consent and revocation | Check concurrent work first, B1 before B2 | Test writes stay isolated and each change matches the user's approval |
| P0 C1–C2 | Reliable long sessions and command evidence | Start independently | Bounded memory, no diagnostic-induced exit, honest output |
| P0 D1–D2 | Replay integrity and command accounting | D1 before D2 | Private and failed work cannot become applied commands |
| P0 R1–R2 | Trustworthy candidate and crash triage | Start now, repeat last | Complete first-run evidence, crashes resolved |
| P1 E1–E4 | Engine lifetime, reads, rendering, long-running tasks | Characterize during P0, extract after C and D | Late work cannot update the wrong owner |
| P1 F1–F4 | Editor, Design, operations and UI state | F1 can start independently | Stale results rejected, one implementation per operation |
| P2 G1–G3 | Build, verification and session cost | R1 inventory first | New features need fewer synchronized edits |

P0 is a proposed release gate. P1 correctness tests should also run before sign-off. Escalate a reproduced wrong-model edit, crash or silent data loss immediately. Broad P1/P2 reorganizations can ship incrementally. Avoid holding a safety fix for a refactor.

## What the system already gets right

- The isolated engine owns numerical truth (D-003). Keep one process per live or disposable owner, v1 framing, optional capabilities, exact decimal strings and the existing graphgen transformation boundary. Camera preview is local until committed. Editing requires an oriented packed identity at the correct model generation and revision.
- Keep D-031's single applied command route, D-032's distinct startup prompt and loaded-model Open, D-060's measured checkpoint fidelity, D-208's private sweeps and D-244's explicit workspace handoff. Document undo, preview, Apply and runtime recovery have different meanings.
- Preserve the D-260 split between immediate transitions and keyed presentation, and D-261's two-stage Editor delivery. Extend those patterns where measurements justify it. Keep QScintilla, Qt Widgets, existing layouts, all command spellings, scripts, profile modes, file readers and verification flags.

### Evidence of change cost

A read-only inventory of tracked working-tree C/C++ files under `gui/` excluded `third_party/`. The 168 verify source/header files total about 62k lines and 212 files under tests about 32k. The shell header is about 1,070 lines with its main private section at 950. **63** non-test, non-verify .cpp files include shell.h directly. Across those production sources and other implementation files, a lexical scan found 266 findChild/findChildren calls in 55 files, and 362 setProperty calls in 64. These counts include legitimate lookups, styling and test hooks. They identify where changes spread, without proving individual defects.

The last 150 non-merge commits through `4425d6eb` (oldest sampled `53a5b9dd`) touched gui/CMakeLists.txt 64 times, main.cpp 28, shell.cpp 24, fluid/designpanel.cpp 23, shell.h 20, actions.cpp 14 and workflow.cpp 13. Reproduce with `git log 4425d6eb -150 --no-merges --name-only --pretty=format:` and count exact paths. File sizes alone would misdirect work toward stable authoring code. Start where multiple features compete for ownership.

### Current flow and intended boundaries

| Today | Incremental destination | Invariant to test |
|---|---|---|
| Widgets, console, tutorial, Editor and attached ShellWorkspace converge on Shell | Keep Shell as Qt composition root and dispatch facade. Delegate accepted command tracking to a session-owned journal | Exactly one submit, outcome and visible audit policy per execution |
| Engine parses frames, keeps evidence, assembles snapshots and manages the child | Keep public Engine methods. Isolate diagnostic storage, query correlation and geometry assembly behind them | Evidence eviction cannot alter engine state or protocol validation |
| Shell callbacks update many panels and advance pending work | Explicit session lifetime, ordered transitions and small immutable presentation inputs | Same boundary delivered twice produces no duplicate operation |
| Design, Editor, private sweeps and MCP each own asynchronous work | Owner-specific jobs sharing identity, cancellation and result checks | Close, replacement or late completion cannot publish into another document |
| Tools, actions, tutorials and controls describe overlapping operations | Reuse ActionSpec, stable control IDs and tool schemas with explicit mappings | Every entry point agrees on prerequisites, target and effect |
| Verification options, launch modes and build files repeat metadata | One explicit route inventory feeding checked adapters | Every supported route is run, aliased or explicitly classified |

## P0 · Protect saved work

### A1 · Establish checkpoint ownership before cleanup — FIX-032

**Evidence.** `checkpoints.cpp:198–277,318–325,489–498`. Creation uses paired basenames. Reading populates automatic and dumpPath before validation finishes. Delete uses the recorded path even on a failed read. Rotation selects by automatic alone and ignores deletion errors. A damaged record can cause cleanup to remove data whose ownership was never established. The existing damaged-copy fixture in `verify_checkpoints.cpp` removes its files directly.

1. Add a pure classification of owned pair, invalid manifest and uncertain ownership. Validate the store, pairing, physical file identity and unique ownership, including aliases and duplicate references. Revalidate at removal. Preserve reading and explicit restore of valid older checkpoints.
2. Have manual deletion and rotation share this check. Permit deliberate removal of an invalid manifest alone. Preserve uncertain data, report partial failure and refresh the list once after a batch. Keep manual and other live owners' entries out of automatic rotation.

**Exit.** Use only a disposable store with sentinel files. Valid pairs rotate, labelled checkpoints survive, invalid/shared pairs leave unrelated bytes unchanged, and failed deletion produces an actionable message. Run `checkpoints`. Do not test cleanup against a user's store.

### A2 · Scope autosave to the published model — FIX-033

**Evidence.** `src/bridge.c:2507` resets revision as generation advances. `engine.cpp:355–365` follows it. `checkpoints.cpp:480–481,651–670` and `workflow.cpp:1327–1330` compare a scalar saved revision across generations. No production reset was found in attachEngine. The current gate explicitly zeros the mark before exercising one model.

1. Add a test that saves at a high revision in A, loads B, advances B below A's mark and waits the configured interval. Repeat with a replacement engine reusing generation numbers.
2. Use one autosave state object keyed by engine session and generation. Share eligibility and next deadline between the pump and wake timer. Establish the initial mark on the first eligible boundary, including revision zero. Only advance a successful save mark for its originating identity. Bound retry frequency after disk failure.

**Exit.** B saves on schedule, idle and disabled sessions write nothing, no save during a prompt/restore, no autosave feedback loop. Exercise `checkpoints,workflow,session,files`.

### A3 · Recover the right session — FIX-034

**Evidence.** `checkpoints.cpp:124–131,400–414,679–728`, `workflow.cpp:1123–1146`, `shell.cpp:1546`. One default recovery.json serves all windows. Both crash handling and record writing pick the last valid item in the whole sorted store. A clean close in another window can replace the marker. Even sequential sessions can inherit an unrelated newest dump.

1. First filter candidates against the originating session, model lineage and generation available in manifests. Display the originating path, label and time. If identity is ambiguous, present manual choices with no suggested unrelated dump.
2. Introduce per-owner atomic recovery records and live-owner detection. Preserve unresolved crash evidence across a second crash. Read legacy records conservatively. Keep all recovery user initiated. Coordinate retention across owners with A1 so abandoned sessions cannot grow storage indefinitely.
3. Test two real windows sharing a scratch store, one clean close and one forced interruption, reload within one process, multiple interrupted sessions, legacy record, stale owner, missing dump and dismissed recovery. Verify no duplicate prompt for a live owner. Run `checkpoints,session,workspace-navigation`. Keep MCP research recovery under D-228 separate.

### A4 · Make replacement writes failure-safe

**Evidence.** `files.cpp:405–438,561–568` truncates existing scripts and workspaces before success. `checkpoints.cpp:694–698` ignores the recovery write count. Compare QSaveFile in `files.cpp:375`, `ide/editorworkspace.cpp:775` and `fluid/designpanel.cpp:936`.

1. Introduce a small checked byte-write helper using QSaveFile with atomic replacement required. Keep classification, overwrite approval, encoding and line endings in callers. Check open, full write and commit. Publish success, clean flags and last paths only after commit.
2. Apply to recovery and manifest publication, retaining dump-first validation and readback. Preserve the engine's own dump semantics. Check script/workspace bytes against current Windows fixtures.

**Exit.** Simulate a short write and a failed replacement. Old bytes survive and success is never shown. Verify Unicode, existing wrong-kind overwrite refusals, readback, interrupted save and plain CLI replay in `files,checkpoints,design-save-follow,ide-editor`.

## P0 · Make attached control match the user's choice

### B0 · Verify test isolation before running another broad sweep

The local handoff at `planning/agent/2026-12-11-control-sweep-handoff.md` reports a run rewriting fe/cube.fe and a subsequent restoration. The handoff marks findings unconfirmed. During this review concurrent edits introduced `testwritepolicy.h`, write checks in several callers, and special handling of History and state reads with a dialog open. These changes are outside the reviewed commit. Recheck their final diff and evidence first. Source line numbers elsewhere refer to the initial inventory.

1. Keep copied fixtures. Use two disposable directories and hash all inputs before and after. Verify writes inside the allowed test location and visible refusals elsewhere. Cover Save, Save As, Save All, Format then Save, bulk file edits, Design, generated datafiles, snapshots, exports, research artifacts, checkpoints and cleanup. Include existing and new files. Review all final writers, including the separate QSaveFile commits near ide/editorworkspace.cpp:1965 and 2058. Reuse the policy at the write boundary. Keep ordinary desktop behavior unchanged.
2. Exercise state_get, history_get, Stop and cancel during a Design command dialog. Require a prompt snapshot or a named busy response without advancing the engine. Preserve modal input restrictions. Verify the same read after closing the dialog. Keep production and test profiles distinct.

**Exit.** Run `test-mode,ui-real-input,agent-attach,ide-writing,files,checkpoints` with scratch data. Record before/after hashes, profile identity and response times. Resolve any reproducible external write before unattended sweeps resume.

### B1 · Bind approval to the actual change — FIX-026 and FIX-027

**Evidence.** `assist/consentgate.cpp:12–38` compares only supplied step keys and never consumes a match. `assist/planbook.cpp` stores human text separately from arguments. `mcp/tools_assist.cpp:596` checks ui_act. In `automation.cpp:164–205,269` the check for design_edit, action_run and engine_command is inside the test-profile branch, where test mode allows calls. Normal solve, overwrite and attachment checks serve different purposes. D-258 promises Explain, Ask and Edit. A passing D-263 input test cannot prove production consent.

1. Write a table test for normal attached, isolated test and standalone hosts. Map effect types explicitly from registered operations. Separate navigation, inspection, proposals requiring local Accept, document changes, engine commands, file writes and cancel/revoke. Review every currently registered writer, including model loads, Apply and saved views. Do not blindly deny everything with readOnly=false, which includes mixed read/export tools.
2. Create a single normalized representation of an approved change from the validated schema, effective defaults, resolved target, session, action and value. Render the card from that representation. Bind to attachment lifetime and applicable document/model identity. Preserve exact command text and numeric strings. Include optional plan_id in all applicable schemas, guides and catalog tests. Exclude only non-effect metadata from comparison.
3. Reserve a matching step once before invocation. Distinguish two intentionally identical steps. Reject partial, changed, spent, expired or foreign approvals. Clear outstanding reservations on disconnect, revoke, replacement and policy changes. Record the result even if execution fails. Preserve the user's editor Accept and Design undo grouping.

**Exit.** At Explain, protected operations produce zero submissions, writes and undo entries. Ask accepts only the displayed change once, including concurrent calls. Edit still obeys ordinary root, overwrite, budget and solve rules. Test the normal host outside test mode in a disposable project. Run `agent-chat,agent-drive,agent-attach,automation,editor-assist,test-mode` plus MCP drift and consent units.

### B2 · Recheck authorization after waits and retries

**Evidence.** `mcp/mcpserver.cpp:83,140–167` unwraps tool_run correctly, but a confirmed overwrite calls the handler directly. `automation.cpp:135–205` composes pause, availability, approval tickets and cancellation across callbacks. `assist/agentdrive.cpp:394–404,735,759` and `assist/assisthostimpl.cpp` pump nested events. Delayed changes need fresh identity and policy checks. This is a lifecycle risk to exercise, separate from the confirmed B1 gap.

1. Carry one call identity through validation, admission, waiting, user decision, execution and completion. Re-enter the same final authorization check on retries with updated arguments. Bind a confirmation to the original operation and explicit overwrite decision without spending a second unrelated plan step. Keep logging and completion exactly once.
2. Replace one nested wait at a time with queued continuations scoped to live Qt objects. Recheck target, modal state, cancellation and user level at execution. Keep Stop and Revoke available while paused. Preserve D-264's launch-only opt-in and normal foreground behavior.

**Exit.** Exercise pause/resume, cancel before start, changed target, editor closed, refused overwrite, disconnect during a dialog and reattach. No delayed mutation, stranded callback or duplicate tool reply. Run B1 routes plus `ui-real-input,agent-overlay,ui-capture`. Document any policy expansion first.

## P0 · Keep long sessions alive and evidence trustworthy

### C1 · Separate diagnostic retention from protocol health — FIX-035

**Evidence.** `engine.cpp:266–276,323–346` terminates the owned process after 10,000 retained records or above 4 MiB. Ordinary valid traffic accumulates. Only headless query paths call releaseEventRecords. D-216 documents a real 770-vertex export interruption. D-234 and Editor binding exempt selected reads. Neither prevents ordinary desktop growth. The similarly sized protocol writer queue is a separate resource. `verify_bridge.cpp:62–98` uses vector size and last record as event evidence.

1. Inventory every reader of Engine::records, including tests using offsets. Add monotonic event numbers and a bounded diagnostic buffer with byte/count accounting, explicit evictions and a high-water mark. Retain the newest evidence, separate from active request bookkeeping. Migrate consumers needing full traces to a bounded test sink with explicit incomplete status. No silent wrap of test offsets.
2. Replace only the evidence-overflow failure. Keep sequence errors, framing bounds, chunk and queue limits, failed handshake and disconnect handling intact. Preserve D-216's release semantics for headless reads. Emit a rate-limited diagnostic on eviction. Record the desktop change to D-216.
3. With small injected limits test multiple wraps and malformed traffic. With the real engine cross both old thresholds independently using ordinary reads and longer command runs. Include attached and headless sessions. Confirm same child, responsive Stop, final exact state, valid geometry, subsequent command and bounded retained bytes. Measure total process memory separately.

**Exit.** Run `bridge,state,geometry,live-geometry,ide-binding-latency,agent-attach,fluid-sweep`. Compare energy and revisions with the same command sequence. A rising cap alone fails this card.

### C2 · Separate command output from session transcripts — FIX-037

**Evidence.** `engine.cpp:279–304` drains 16 KiB per turn and keeps the first 2 MiB per stream. `shellworkspace.cpp:22–27,159–178` and `mcp/headlessworkspace.cpp:10–20,57–70` slice stderr from that prefix and keep a 65,536-character stdout tail. Both wait 100 ms after command completion. Once stderr fills the prefix, every later slice is empty. A timer cannot prove cross-pipe ordering. `mcp/tools_core.cpp` uses stderr to explain failures.

1. Give both adapters one bounded capture component fed by the per-stream decoders. Track bytes, truncation, active execution and completion independently of raw retention. Preserve transcript files, UI scrollback and decoder order. Test a late short diagnostic after the raw cap and UTF-8 split across reads.
2. Separate authoritative command outcome/state from best-effort text. Use published diagnostics keyed to the execution where available. Do not promise exact stdout boundaries from a quiet interval. Report incomplete attribution explicitly, especially after cancellation and exit. If exact ordering is required for a consumer, propose an optional negotiated protocol addition with old-engine fallback first.
3. Test back-to-back identical outcomes, delayed reads, stderr saturation, a prompt, cancellation, detach and exit while draining. Confirm one result per caller, no stale success or attribution of another command's error. Check attached vs headless structured outputs and retained files.

**Exit.** `bridge,console,agent-attach,agent-drive,fluid-results,critical-fill`. For public MCP changes update version, schemas, tools.csv as applicable, guides and conformance. Never derive energy or selection from a transcript.

## P0 · Restore command provenance

### D1 · Make script eligibility explicit — FIX-036

**Evidence.** `fluid/seedsweeprunner.cpp:166–168` logs private commands before private submission. `fluid/sweeppanel.cpp:259–267` marks them disposable. `shellworkspace.cpp:134–137` filters them from attached History. `files.cpp:422–437` exports every nonempty command except errors as executable text. A hidden camera row and a private run have opposite replay requirements. Error comments prefix only the first line. Cancelled, interrupted and pending rows also need a deliberate rule. D-208 separates private runs from the applied model.

1. Add a pure row-to-export policy and tests. Immediately exclude disposable rows from executable output. Comment every physical line of excluded text, accounting for CR/LF. Keep hidden applied camera commits. Keep full audit evidence and the existing script marker.
2. Classify executed commands, prompt answers, startup paths, model transitions and process restarts as groups. Preserve valid sequences. Explicitly explain partial mutations after errors or cancellation, which v1 does not roll back. Require a known starting model for a reproducible segment. Keep full history available even when a faithful automatic replay cannot be guaranteed.
3. Run a private sweep between applied operations, export and replay with a fresh plain CLI. Compare applied command order, energy, counts and residuals, and inspect comments for multiline failed commands. Test workspace serialization and user History separately.

**Exit.** `files,fluid-sweep,evolve-history,camera-commands,session-files,agent-attach`. Include the current `verify_files.cpp:391` test, which checks a successful script but does not establish private-run isolation.

### D2 · Track accepted work independently of drawer widgets

**Evidence.** `workflow.cpp:494–526,1346–1394` records after submit and resolves pending rows through QListWidgetItem data. `shell.cpp:874–882` submits autodisplay directly with only a transcript echo. It is a display bootstrap exception to inventory, not evidence of a second solver. `ide/programrunner.cpp:130,213`, `workspaces.cpp` and `shellworkspace.cpp:224` use list positions. `fluid/sweeppanel.cpp:289` searches by origin suffix. `shell.cpp:1100–1115` fans completion out to multiple consumers.

1. Introduce stable local execution and row IDs, origin kind, owner, session, generation, command/prompt relationship, display and replay policies. Correlate with engine request/execution IDs as published. Keep D-031's immediate refusal semantics and existing bool facade. No hidden queue. Characterize synchronous status callbacks during submit before moving record creation.
2. Replace one reader at a time. First let the drawer render records, then migrate model-load tracking, Editor runs, agent History and private provenance. Resolve a prompt chain together. Test a clear/rebuild of the drawer during a run. Never use translated labels for identity.
3. Route autodisplay through the same accounting with an explicit system origin. Preserve once-per-load behavior, no user Run result, no recursive redispatch or unintended script change. Decide and document system-row visibility. Keep private engines under their own dispatchers. Bound the widget working set while preserving exportable lifetime history.

**Exit.** Compare ordered command bytes, origins, boundary and outcome for console, menu, form, camera, Editor, agent, startup, prompt, Stop, private sweep and restart. Run D1 routes plus `actions,workflow,console,ide-session,ide-port-runtime-commands`. No duplicate user commands or idle traffic.

## P0 · Establish what a release run proves

### R1 · Reconcile the route inventory and preserve first attempts

**Evidence.** [Default routes](validation/regression-routes.txt) has **165 unique entries** at review. A literal flag scan of main.cpp found 176 distinct quoted `--verify-*` names. The runner maps shell to plain `--verify`. The following reconcile the 12 names outside the list.

| Names | Evidence and next action |
|---|---|
| layout, design-booleans, cad-body, design-modify, cad-reimport, channel-authoring | Distinct handlers in main.cpp around 801–810, 939 and 1154. Run individually with their required fixtures and CAD configuration. Add each to the matrix or document its separate mandatory gate and reason. Check which scenarios already run inside other routes. |
| mcp-attach, mcp-equivalence | main.cpp:635,987 shares verifyAgentAttach with agent-attach and mcp-capture. Confirm assertion coverage and keep documented invocations. Never count aliases as independent implementations. |
| package, qa-explore, worker-crash, startup-failure | Inspect special arguments, expected failures and owning harness before classifying. Exercise in the correct package, exploration or failure harness. |

1. Add a read-only inventory check across declarations, parsed options, actual callbacks, explicit CMake sources, runner arguments, serial constraints and matrix. Reject missing handlers, duplicate canonical names and unknown requested routes. Record exceptions by name. Include alias semantics and child checks.
2. [regressions.ps1](validation/regressions.ps1) defaults Retry to 1 and replaces the status with the latest attempt. A nonempty file with no PASS/FAIL and exit zero also satisfies its present status logic. Use `-Retry 0` for candidate truth now. Add runner fixtures for missing, empty, non-check-only, partial, failed, timed-out, crashed-after-last-PASS and retried output. Require positive check count and an explicit terminal result for each route, with exceptions for deliberate failure harnesses. Preserve all attempts. Distinguish flaky from passed.
3. Inventory settings before Shell construction. main.cpp:324 uses an explicit subset for private settings, while checkpoint routing at 366–377 is broader. Isolate preferences, standard paths, discovery, ledgers and checkpoint stores per verification run. Seed persistent-layout cases explicitly. Confirm real production consent remains enabled in ordinary verification. Compare user settings before and after two concurrent routes.

**Exit.** Every option accounted for, one canonical total generated, zero changes to real user data and no disappearing failures. Run representative launch shapes `shell,workflow,layout,files,test-mode,crash-capture` and the six distinct routes above. Use actual kit prerequisites and serial placement.

### R2 · Resolve crashes and candidate drift

Prior [visual-overhaul evidence](validation/visual-overhaul/checks.txt) records a fixed Inspector child lifetime fault, a separate navigation fast-fail on baseline and candidate, and outstanding baseline comparisons. FIX-024 records exit 0xC0000602 after 43 checks and a green rerun. The source does not establish a shared cause. The [release checklist](release-checklist.md) still identifies pending R7 approval, STATUS refers to 114 routes in its older Next section, and the architecture summary mentions 94. None establishes acceptance of this tree.

1. Reproduce workspace-navigation in isolation and following design-workspace. Preserve the first failing binary, symbols, exception stack, route step, queued callbacks, active modal, DPI, workspace and dock ownership. Repeat rapid workspace changes, close during transitions, and engine restart. Inspect destruction ordering at Shell destructor/closeEvent, deferred widget cleanup, motion and tutorial targets. Add a deterministic lifetime regression at the actual failing owner. Do not substitute sleeps or assume the cause is the Inspector fix.
2. Re-run historical red routes against one exact candidate and base. Include `motion,visual-fixes,visual-styles,workspace-visual,design-layout,ide-session,ide-binding-latency,qa-pairwise,selection,agent-overlay,agent-drive`. Separate missing DPR references, focus contention, timing budgets, version mismatches and application defects. FIX-003/007/015/024/029 and [sweep rows 14 and 23](validation/ui-sweep/bugs.md) need current dispositions. For FIX-029 keep the no-OS-input invariant and isolate unrelated desktop movement. Do not remove checks to obtain green results.
3. Freeze a release receipt per candidate with commit and local diff identity, executable and helper hashes, build paths, kits, native GPU/driver, DPI, settings seed, fixtures, CAD mode, effective flags, matrix version, first results, retries and named outstanding exceptions. Reconcile D-140's historical scope with the present installer lifecycle requirements. Keep scratch deployment distinct from independently verified install/upgrade/uninstall.

**Exit.** No unresolved process crash, wrong result or unexplained omission. Proposed stress target after the root fix is 20 consecutive fresh navigation runs and 10 mixed-order runs without retry, plus deterministic regression. Record remaining limitations honestly. Approval and publishing remain separate user decisions.

## P1 · Reduce coupling along ownership boundaries

### E1 · Make engine replacement one operation

`main.cpp:722–751` constructs replacements twice. `shell.cpp:512–531,915–965,1065–1175` resets automation, detaches a growing list of callbacks, invalidates state and rewires listeners. ShellWorkspace also installs and clears callbacks. These are currently coordinated by convention.

- First record an event trace for launch, startup prompt, normal run, nested input, Stop, failed command, shutdown and restart. Preserve order between state publication, command completion, History and the ready transition. Check D-023 and D-032.
- Introduce a scoped connection owner for one live engine. Centralize detachment and invalidation. Use a monotonic local session identity on deferred results and check it before applying. Keep explicit restart vs workspace launch options, selected model and test sandbox. Separate process ownership from panel presentation. Keep numerical state as the engine's published object.
- Verify replacement during queued display, query, handoff, validation and agent revoke with identical numeric generation/revision in both processes. Old callbacks settle once or become inert. Run `startup,session,workflow,ide-session,agent-attach,checkpoints`.

### E2 · Correlate queries and isolate geometry transactions

`engine.cpp:186–228,323–440` already tracks private binding and numerical replies with request IDs. Normal page consumers use flags and the latest published page in `inspector.cpp` and `shellworkspace.cpp:29–34,184–210`. A late reply after timeout is a risk when the next request targets a different element at the same revision.

1. Carry request ID, consumer, session, generation, revision and query kind through each read. Preserve the existing single-flight rules. Retire expired IDs before publishing callbacks. Use one helper for the common identity checks in actionshell.cpp and mesh.cpp, preserving each operation's orientation and type rules. Test late A after B, stale same-ID captures, model replacement, wrong type and no selection. No fallback to whole-model operations.
2. In `engine.cpp:500–581`, stale begin increments a counter and returns without pending state. Following chunks require pending state. End checks pending metadata but does not explicitly compare the latest state again. Clarify intended stale-transaction behavior under [v1](protocol.md) before changing it. Test interleaved diagnostics, a newer state between chunks, invalidation, duplicate sequence, truncated transfers, provisional progress and unsupported encodings. Keep malformed traffic terminal where required. Publish only coherent complete frames.
3. Check both the main and Editor views on rejection and generation changes. `shell.cpp:847–868` clears the main viewport on decode error while valid publication updates both. Give both views an explicit consistent invalidation policy. Do not derive editable coordinates from display data.

**Exit.** `selection,actions,mesh,state,geometry,live-geometry,viewport,constraint-surfaces,ide-binding-latency,agent-attach`. Preserve v1/v2/v3 behavior where supported. Exercise real graphgen, transformed picks and Legacy pixel checks.

### E3 · Budget the GUI thread by measured work

Use the existing [latency audit](gui-latency-audit.md) sections 4–6 and [D-260](validation/latency-section2/checks.txt) and [D-261](validation/latency-section3/checks.txt) baselines. Do not repeat the completed Editor and workflow work.

- Profile event-loop delay, bytes received, snapshot decode, viewport upload/paint/pick, Desktop/Editor refreshes, hash time, sweep row work and private-child startup separately. Use the same datafiles, DPI and release flags over five comparable runs. Report median, p95, worst delay and peak memory, plus Stop-to-observed and Stop-to-completed separately.
- The checkpoint store lists and hashes every pair in listCheckpoints. Rotation, recovery writes, crash handling and visible refresh can repeat this work. After A1–A3, batch scans and cache presentation metadata, revalidate before destructive actions and restore. Avoid synchronous repeated whole-store reads on state callbacks.
- `fluid/sweeppanel.cpp:247–298` checks document equality on a 20 ms timer and on undo changes, then matches records by nested scans. Profile before replacing repeated work with a document generation and direct row IDs. Keep existing private sweep isolation. Coalesce repaint only. Never skip execution outcomes or user Stop. Move pure computation off-thread only after measurement. Leave GL work on its owning context and keep viewportCentre stable.

**Exit.** Run `usability,navigation,live-geometry,fluid-sweep,checkpoints,ide-binding-latency`. Compare like-for-like traces against recorded budgets. Idle windows must not dispatch commands. Retain exact results.

### E4 · Give jobs explicit completion and cancellation rules

Trace `fluid/seedsweeprunner.cpp`, `cad/importjob.cpp`, `criticalpanel.cpp`, `mcp/tools_study.cpp`, `mcp/tools_sweep.cpp` and `mcp/runstore.cpp`. Contrast owned child lifetime, thread completion, cancellation, artifact writes, timeouts and progress. Reuse the seed runner's token checks and D-228's durable ownership principles where applicable.

- Start with a small shared result identity and terminal-state helper in two similar runners. Each caller retains its solver schedule, physics, policy and artifact format. Define who owns cleanup after close, engine error, cancellation, out-of-space and late output. Release pooled engines only after reset is verified. Never label partial or cancelled results complete.
- Exercise close at each phase, stale completion after a new run, private child failure, helper missing, cancellation before start and resume after interruption. Compare CAD-on and CAD-off availability. Test cache hit vs fresh result with changed schedule, design and build identity. Preserve provenance, ledger bytes and explicit recovery.
- Run `fluid-sweep,critical-fill,regime-map,cad-import,cad-convert,research-ui,agent-attach` selectively. No move of GUI controls into the headless process.

## P1 · Simplify feature development

### F1 · Version project indexing — FIX-038

`ide/editorworkspace.cpp:1019–1047` guards open-document delivery by revision. At 1716–1804 project scans enumerate up to 500 files, prune and launch workers. Completion inserts all results unconditionally. Project Go To consumes all non-open entries. A previous root or slower earlier scan can repopulate a stale symbol. The destructor waits for workers at 258–260.

1. Extract project indexing behind a value snapshot of root, scan generation, file membership and source stamp. Coalesce duplicate work, reject obsolete deliveries and check current membership before insertion. Keep open buffers authoritative. Make shutdown cancellation cooperative and keep receivers alive until delivery is safe.
2. Use controlled completion order in units. Switch A to B, finish A last, modify and delete files during a scan, close the document and exit while indexing. Exercise the file cap and retained D-261 views. No old symbols, duplicate work or unbounded shutdown wait. Run `ide-navigation,ide-writing,ide-diagnostics,ide-binding-latency`.

### F2 · Split document transactions from Design controls

`fluid/designpanel.cpp` combines property widgets, document changes, file saves, preview, generation, Apply and ghost geometry. The Apply callback already checks hash, path and source near line 1163. Preserve this strength. CAD, MCP and tutorial paths must meet the same transaction rules.

- Extract one property family at a time into a pure validated edit returning a changed FluidDesign or a refusal. Bind controls and applicable design_edit operations to it. Keep one applyDesignEdit call, one undo record, existing merge semantics and cancellation without a write. Preserve previewDesign for dialogs and D-256 startup Apply.
- Separate generated-study inputs/results from the panel. Use immutable document and options identity, preserve default omission and SHA-256. Reuse only proven-identical generation results. Verify changes during validation, Save As, undo/redo, reimport and stale results. Keep reference-only CAD data, editable features and generated solver geometry distinct.
- Before touching authoring internals, trace consumers of `authoring/programdocument.cpp`, `sourceimport.cpp`, `modeldocument.cpp` and `expression.cpp`. Freeze byte-level and semantic round trips for comments, unknown syntax, invalid source, encodings and program emission. Extract codecs only along tested boundaries. Retain D-061–063 and D-238 compatibility.
- Run `design-commands,design-datafile,design-save-follow,design-workspace,fluid-core,cad-import,ide-preview,ide-session` plus relevant units. For generator changes read [Collicott notes](../../reference/collicott-guide/README.md), reproduce FIX-008, use applicable known-solution gates and fresh CLI replay at 1e-12 relative energy. Do not change physics defaults or tolerances as cleanup.

### F3 · Keep one operation definition and several adapters

`actions.cpp` is about 3,760 lines. `actionshell.cpp` and `mcp/tools_actions.cpp:82–114` both prepare operations. The latter deliberately refuses interactive prompts and unconfirmed selections. FIX-013/014/016 and the [Run count and History session](validation/desktop-debugging/checks.txt) illustrate why existence in a catalog does not prove a working control.

1. Extract shared, side-effect-free preparation around Actions::preview and availability. Return exact command, required arguments, capability reason and required interaction. Keep host-specific policy, confirmation and prompt handling outside. Preserve unknown capability semantics, quoted letters, local actions and exact numeric strings.
2. Group ActionSpec construction by feature using explicit registration in stable order. Compare sorted ID inventory, menu order, defaults, anchors, coverage IDs, enabled states and command bytes before and after. Validate associations with help/controls.json, tutorial IDs and MCP tools.csv. Model one-to-many relationships explicitly. Avoid replacing these distinct catalogs with one giant generated schema.
3. For each changed control assert the actual widget resolves in its workspace, advertised interaction works, readback agrees and expected History/Undo effect occurs once. Check disabled reasons. Use `actions,qa-inventory,qa-forms,qa-pairwise,control-help,control-ledger,ui-sweep,agent-drive` and mcpDrift. Maintain coverage with V14-coverage.py where rows change.

### F4 · Reduce shared widget state without redesigning the window

Start with History after D2, then Files/Checkpoints, then Inspector. Keep Qt parent ownership. Give each panel a typed set of widget references, immutable presentation inputs and explicit callbacks. Replace repeated structural searches only for stable controls. Keep discoverable object names for automation, dynamic styling and tests. Use guarded references for rebuilt sections. Preserve layout keys, focus, keyboard shortcuts, local camera settings, motion preferences and panel lifetimes.

Move transition state out of public Shell fields only when callers have a replacement. Preserve the order in `workflow.cpp:1100–1149`. Compare recorded state traces before extraction. For tutorials and Assist share target resolution and placement, keep distinct presentation and consent. Address FIX-001/017/018/019/020/021 with focused evidence. Run `workflow,workspace-navigation,workspace-visual,evolve-history,model-tree,tutorial-coach,agent-overlay,agent-chat,editor-assist` as affected at native scale and DPR 1/1.5/2.

## P2 · Lower the cost of the next change

### G1 · Reduce build duplication

`gui/CMakeLists.txt` contains 382 target_sources calls and multiple overlapping source lists. First capture actual per-target sources, definitions, Qt dependencies, resources, link flags and compile times. Factor explicit lists by domain. Pilot a small pure module shared by GUI and units before introducing a library. Compare incremental builds after changing one .cpp and one common header. Reuse object code only where flags, AUTOMOC, resource initialization and CJSON_NESTING_LIMIT agree. Keep unit suite registration linked, optional CAD and MCP working, C bridge independent and the two MinGW kits separate. No globbing.

### G2 · Reduce route registration edits

After R1, pilot a small declarative table for one ordinary route, one serial route and one no-model route. Keep CMake source registration explicit. Generate or check CLI metadata and PowerShell inventory from the same identifiers. Move route dispatch out of main.cpp in batches while keeping the same binary and flags. Preserve setup that must happen before QApplication or Shell construction. Do not strip Qt Test or verification code from the delivered build without proving packaged selftest and real-window equivalence. Test a clean configure, incremental link, missing fixture, unsupported route and stage/selftest with and without CAD.

### G3 · Change the session handoff

- Keep STATUS as a short current pointer with active owner, next card, blockers and candidate receipt. Archive historical milestones without breaking links. Cite duplicate decisions by subject and date, especially D-259 CAD vs progress ring and D-262 Where am I vs visual overhaul. Allocate future IDs against the merged branch. Keep a separate proposed-change list.
- Treat the December control sweep in B0 as local work until merged. Its stub run visited 89 controls with 32 skipped and 38 flagged. Reproduce each candidate deterministically before counting a bug. Track visited, skipped, unsupported, reproduced and fixed separately. Keep raw captures outside git. Retain test/fix separation and no external model dependency for deterministic checks.
- Pair a local unit with the nearest real route. Add tests at the feature owner, avoiding another global test switch. Measure median changed registration files, edit-to-test time and first-attempt reliability across the next ten cards. Prefer fewer shared edits and shorter feedback with identical coverage.

## Implementation runbook

From repository root in PowerShell, select the actual configured pinned GUI cache and matching engine. Example for B1, after following [build instructions](../../gui/README.md). Use a new evidence directory each run.

```powershell
$build = 'build-cad'
$env:PATH = "C:\Qt\Tools\mingw1310_64\bin;C:\Qt\6.8.3\mingw_64\bin;$env:PATH"
$env:EVOLVERPATH = "$PWD\fe;$PWD\doc"
cmake --build $build --target evolver-gui evolver-gui-unit evolver-mcp --parallel 2
if ($LASTEXITCODE) { throw 'Build failed' }
& "$build/gui/bin/evolver-gui-unit.exe" mcpDrift
if ($LASTEXITCODE) { throw 'Catalog drift' }
$out = "$build/review-B1-$(Get-Date -Format yyyyMMdd-HHmmss)"
& ./planning/gui/validation/regressions.ps1 -Build $build -Engine bin/evolver-engine.exe -Out $out -Retry 0 -Routes agent-chat,agent-drive,agent-attach,automation,editor-assist,test-mode
if ($LASTEXITCODE) { throw 'Route failure' }
git diff --check
```

Use only affected targets and suites for each card. The unit executable accepts one exact suite name. Reserve `ctest --test-dir $build -R gui-unit --output-on-failure` and the full reconciled matrix for broad changes and release. Keep real windows off desktop, honor serial focus routes and use hardware OpenGL. For executable changes follow repository bin copy/compare and package rules. Record compact checks under `planning/gui/validation/<card>/checks.txt` with failed first attempts. Keep raw output in the build tree.

Before bridge edits read [C instructions](../../src/AGENTS.md). For protocol changes run protocol CTest and both protocol Python checks. For engine changes rebuild with the native kit, run CLI smoke and compare identical commands, energies, residuals and tolerances. For MCP changes follow [MCP instructions](../../gui/mcp/AGENTS.md), including Python conformance and explicit attachment/equivalence routes. Package from the tested binaries with [stage](../../packaging/windows/stage.ps1) and [selftest](../../packaging/windows/selftest.ps1). Compare all hashes before sign-off.

**Handoff template** — Card and commit · baseline and local edits · decision or invariant · first failing fixture · changed files and binaries · commands, versions, results and evidence link · remaining failure or uncertainty · next independent slice. A blocked check stays open.
