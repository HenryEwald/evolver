# MCP research finalization: review and fix plan

Prepared 2026-10-24 on branch `mcp-research` at `68bc56bc`, after the
[blocker handoff](2026-10-24-mcp-research-blocker-handoff.md). This file
reviews the two Task 47 blockers and the rest of the implementation of
[the plan](2026-10-20-mcp-research-plan.md), then gives task cards (Tasks
55-84) to finish the work. Its order of work replaces the handoff's "Fix
order". The rest of the handoff stays valid evidence.

The cards are written for a small-context implementer (GPT-6.1 Sol at medium
effort) and follow [the execution prompts](mcp-research-prompts.md). This plan
gives no code. Each card gives the interfaces, rules, anchors, tests and
checks, and the implementer writes the code.

## How to run this plan

- Extract a brief:
  `scripts/sdd/task-brief.ps1 -Task N -Plan planning/agent/2026-10-24-mcp-research-finalization-plan.md -Workspace .sdd/mcp-research`.
  The cards start at 55 so that briefs do not overwrite the existing
  `task-47-brief.md` and similar files.
- Product cards (marked **Product**) use the implementer prompt. Campaign
  cards (marked **Campaign**) use the campaign agent prompt. Task 84 uses the
  reviewer prompt. The execution contract in `mcp-research-prompts.md` still
  applies: one card per session, no subagents, a SELF-REVIEW label when the
  same session reviews, and at most five fix rounds.
- A card that needs a user decision (section 2, U1-U8) stops with
  NEEDS_CONTEXT until the user answers in chat. Never infer approval.
- Controller reading: this file's sections 1-4 and the current card. Do not
  read the original plan beyond sections 0, 3 and 10.
- Original cards map to these cards. Task 47 is complete when Tasks 61-74 are
  complete. Task 48 needs 75-78, Task 49 needs 79-80, Task 50 needs 81-82 and
  Task 53 needs 83.

Controller prompt (paste into a fresh session):

```text
Continue the MCP research finalization using
planning/agent/2026-10-24-mcp-research-finalization-plan.md (sections 1-4 and
the current card) and planning/agent/mcp-research-prompts.md (execution
contract, implementer, campaign and reviewer prompts). No subagents.
Setup: git status; read .sdd/mcp-research/progress.md tail (last 30 lines).
If the tree has user changes, ask the user. Record BASE and the card start in
progress.md. Run the first open card in numeric order whose dependencies and
user gates are satisfied. Stop at every user gate and at every failed
required gate. Never widen a tolerance, never raise a budget yourself and
never edit .mcp.json or client MCP configuration.
```

## 1. Review findings

Severity: Critical, Important or Minor. What I checked: I read the code at
the cited lines, the run folder and status of `20261024-195911-1`, file
modification times, every recorded run status (summed below) and the live
process list (2026-10-24T20:19Z). I ran no build, test or solve.

### 1.1 Task 47 problem 1: `session_open` drops user text (Important, confirmed)

- Root cause as stated in the handoff. `gui/mcp/sessions.cpp:45` keeps
  `parsed.design` and discards `parsed.userText`.
  `gui/mcp/tools_design.cpp:76-78` copies both. `FluidDesign::userText` is
  not part of `toJson()` (`gui/fluid/fluiddesign.h:79`).
- Second divergence, not in the handoff. `session_open` ignores
  `parsed.problems` once a design block parsed, but `design_open` refuses any
  problem. One file can therefore open by one route and be refused by the
  other. Task 55 gives both routes one shared reader.
- Related observation. `Fluid::loadTemplate` (`gui/fluid/templates.cpp:41`)
  also discards user text. This is lossless only while the 15 templates carry
  no user text. Task 55 adds a test that fails if a template ever has user text.
- Impact on evidence. The certified R3.1 probes ran through
  `critical_fill_find`, which takes design JSON, so user text is not part of
  that route by contract. Only the conjugate-gradient diagnostic run
  `20261024-195911-1` is invalid. Task 55 confirms that the seven research
  designs open identically through both routes.
- Why this escaped: no unit test covers `session_open`. Only the SDK harness
  calls it (`gui/mcp/python/test_mcp.py:129`).

### 1.2 Task 47 problem 2: one interrupted run blocks the project (Important, confirmed)

The handoff identifies the refusal. The causes are wider:

1. **No terminal record when a host exits.** When stdin closes, the server
   quits the application (`gui/mcp/stdiotransport.cpp:25` and `:66`). Every
   completion callback in `design_solve`, critical fill, sweeps and replay
   returns early when the `JobManager` or `SessionManager` is gone (pattern at
   `gui/mcp/tools_study.cpp:236-247`). A clean exit and a hard kill both leave
   `queued` or `running` on disk.
2. **No way out.** `RunStore::recordedSeconds` (`gui/mcp/runstore.cpp:187`)
   returns infinity for such a run. `design_solve` (`tools_study.cpp:206`) and
   `critical_fill_find` (`tools_criticalfill.cpp:297`) then refuse. Approving
   the `over_budget` confirmation only records the approval: the server
   retries only for `overwrite` (`gui/mcp/mcpserver.cpp:94-103`). A headless
   client without form elicitation also has no channel to answer fallback
   questions, because only the GUI host calls `answerQuestion`
   (`gui/automation.cpp:177`). The conservative safeguard becomes a permanent
   lock.
3. **The total is read only once.** `jobs.previousSeconds` is set once, when
   the tools are registered (`tools_study.cpp:171`). Any host started after
   the interruption stays blocked until it restarts, even after the record is
   repaired. The Evolver MCP host of the current Claude Code session
   (PID 27912, started 2026-10-24T20:14:37Z) is already in this state.
4. **Child processes end with their host by design.** Each engine runs in a
   Windows Job Object with `JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`
   (`gui/engine.cpp:85-88`), so engines die with their host. At 20:19Z no
   `evolver-engine.exe` was running. One question remains open: which process
   ended the host, and how. The likely path is that the agent harness tore
   down the foreground Python driver, which spawned `evolver-mcp` over stdio,
   when the tool call was interrupted. This is not proven. Task 56 includes a
   controlled reproduction.
5. **Timing evidence for this run.** The status time is 19:59:11.332Z. The
   worker transcript
   (`runs/mcp-eacc6e49cd984a6cb4eae408176497df/transcript.txt`) was last
   written at 20:03:33.579Z. The absence of owned processes was recorded at
   20:06:52.297Z (`reports/R3.1-cg-interruption.json`). If the user accepts
   that observation as the end of the run, the upper bound is 460.966 s.
   Otherwise the end is the recovery time.
6. **Replays have the same failure mode.** An interrupted `replay_cli`
   leaves the source run at `replay: running` (`gui/mcp/tools_replay.cpp:59`)
   and its work run at `queued`. Either one blocks the project.

### 1.3 Budget findings (new)

- **F-B1 Important.** The headless host has no user-owned setting for job
  hours, disk or sweep points. `gui/mcp/app/main.cpp:55` sets only
  `--engines`, and the defaults are 6 h, 2 GB and 200 points
  (`gui/mcp/policy.h:5`). `research.json` `budget` is written by
  `project_create` and is never enforced, which is correct because agents can
  write that file. The guides say only the user can authorize an increase,
  but headless offers no way to do it. The attached GUI uses
  Preferences › Automation.
- **F-B2 Important.** `engine_command`, `action_run` and the explicit report
  inside `results_get` compute in a session without charging job hours. They
  check only the timeout (`gui/mcp/tools_core.cpp:19-25`). An agent can run
  solves through `engine_command` and bypass the budget.
- **F-B3 Important.** "Job hours" has two meanings. In memory,
  `JobManager::runtimeSeconds` (`gui/mcp/jobs.cpp:68`) adds job wall times.
  On disk, `recordedSeconds` adds each run's own elapsed time, and critical
  fill records each probe separately (`tools_criticalfill.cpp:205`), which is
  engine time. With parallel probes, the in-memory count is up to `per_round`
  times smaller, and the total jumps after a restart. For example, the
  30000-cap pair ran for about 1348 s of wall time but recorded 2691 s.
- **F-B4 Minor.** Two hosts on one project (Claude Code's server and a Python
  driver's server) each enforce only their own in-memory time on top of their
  own startup total. Rule: run one campaign host per project.
- **F-B5 (state, needs a user decision).** Recorded usage is 13,788 s
  (3.83 engine-hours) of the 6 h default, over 32 runs: 24 critical-fill
  records and 8 replays. About 1.3 h of that went to failed attempts. About
  2.17 h remain before the interrupted run is charged. Section 3 estimates the
  remaining Chapter 3 work at about 10² engine-hours. The campaign cannot
  finish inside 6 h. This is a scope and budget decision (U2, U5), not a
  defect.

### 1.4 The scientific blocker

- The handoff's caution is right. The 30000 cap did not help: probe -1 got
  worse (absolute energy change 5.3e-4, volume 1.6e-7) while probe -2 reached
  1.3e-6 and 3.0e-14. The two endpoints of one pair behave differently.
- **New, Important: conjugate gradients have a recorded failure on tanks.**
  D-165 (`planning/gui/DECISIONS.md:3282`) records that turning conjugate
  gradients on before a generated tank solve gave 31.8 % energy error,
  32.4 % pressure error and 6.4 % contact-height error, while the volume
  stayed exactly on target. The generator therefore forces `conj_grad off`
  for cylinder and box tank contacts (`gui/fluid/generator.cpp:889-893`,
  `:1129-1132`). DomedTank is not covered by that guard. `doc/iterate.htm`
  also warns that conjugate gradients can stall. A stalled run also shows tiny
  energy changes, so a conjugate-gradient run that passes the
  |ΔE| ≤ 1e-10 gate is necessary evidence but not proof of an equilibrium.
  Any conjugate-gradient product schedule must certify with plain gradient
  descent in its final convergence loop, and it must reproduce an already
  certified case (Tasks 64-66).
- **Hypothesis to test (not established).** With the A-01 values,
  Bo_gg = 3ρω²R³/(4σ) is about 7.9 at R = 4.5 m, and the published
  coefficient doubles the gradient energy. The thesis shows a gas disk that
  reaches the wall. The wall is a one-sided constraint, and `doc/constrnt.htm`
  says each `g` step checks whether a vertex wants to leave a one-sided
  constraint it has hit. Gas vertices pressed against the wall may therefore
  leave and re-hit the constraint in alternate iterations. That would make
  optimizing-scale descent alternate between long and short steps, which fits
  the retained tail; the invalid diagnostic transcript also shows scale
  swinging between 0.0025 and 0.138. Task 63 tests this by counting
  `hit_constraint` changes of gas vertices.
- **New: a cheap exact check and a scoping option.** In the dimensionless
  model, with uniform gravity off, gas density 0 and a fixed contact angle,
  ρ, σ, ω and the coefficient should enter only through k·B_gg (MR-9:
  B_gg = Δρω²L0³/σ0). Then the published coefficient at ρ would equal the
  hydrostatic coefficient at 2ρ, and the D-04 sensitivity cases
  (ρ ± 10 %, σ ± 20 %) would map to Bo_eff factors 0.9, 1.1, 1/1.2 and 1/0.8.
  Task 67 checks this on generated datafiles before anyone relies on it.

### 1.5 Carrying a solver setting into critical fill

I agree with handoff section 4. If the diagnostic passes, add a narrow,
default-off study option, carried through the shared design and generator
(Tasks 64-65). Do not inject commands into user text or command strings.

### 1.6 The conjugate-gradient diagnostic driver (`.sdd/mcp-research/task47-cg-diagnostic.py`)

- It correctly uses the validated `session_open({})` + `design_open` route
  and checks the generated text, the target and `print conj_grad` in the
  parent session before dispatch.
- Gap: the solve runs in an owned worker loaded from the frozen
  `runs/<id>/model.fe`, and every check is made on the parent session. Add
  checks that the frozen `model.fe` contains each initialization line exactly
  once and that the final `engine_state` reports target volume
  `1.0999999999999999`.
- Gap: it ran in a foreground tool call that an interruption can kill. Run it
  detached with a log (Global Constraints).
- Gap: the meaning of each outcome must be fixed before the run (Task 62).

### 1.7 The rest of the plan implementation

| Phase | Cards | State | Open |
| --- | --- | --- | --- |
| P0-P7 | 1-45 | DONE, committed evidence; checkpoints A, B, C approved | Every card is SELF-REVIEW; independent review pending (Task 84) |
| P8 | 46 | DONE | none |
| P8 | 47 | PARTIAL | Tasks 61-74 |
| P8 | 48-50 | Not started | MATLAB MCP Core Server not connected (U3); thesis PDF now present |
| P9 | 51, 52 | DONE | Rerun the same-output route after generator changes (Task 65, Task 83) |
| P9 | 53 | Implementation committed; gates incomplete and stale | Later product commits (`fbf65e55`, `dc81868e`, `3597ce75`, `8208021c`, `9de9f406`, `8a60b4ed` and this plan's cards) invalidate its package hashes and its route batch; critical-fill was never run in that batch (Task 83) |
| P9 | 54 | Optional, NOT RUN | Its condition is not met; nothing to do |

Gaps against the plan (Minor):

- **G-1.** The four prompts in plan section 5 (`replicate-target`,
  `critical-fill-study`, `gg-tank-setup`, `matlab-handoff`) do not exist.
  `PromptRegistry` exists (`gui/mcp/toolregistry.cpp:63`), but nothing calls
  `add`, and no card asked for them.
- **G-2.** The resources `evolver://manual/{page}` and
  `evolver://run/{id}/{file}` are not registered. `evolver://guide/matlab-contract`
  is an inline plain-text string (`gui/mcp/hosttools.cpp:47`), not
  `doc/agent/matlab-contract.md`. Results link files with `file://` URIs,
  which works for local clients.
- **G-3.** No unit test covers `session_open` (finding 1.1).

What held up well: no failed run was replayed or reported as a result, every
tolerance stayed fixed, raw evidence was preserved, and the stale-status
safeguard stopped the solve as designed.

## 2. User decisions

| ID | Decision | Needed by | Recommendation |
| --- | --- | --- | --- |
| U1 | Charge for run `20261024-195911-1`: (a) end at the recorded absence observation 2026-10-24T20:06:52.298Z, 460.966 s, with that report as evidence; or (b) end at the time of recovery | Task 61 | (a). It is an upper bound backed by a committed observation, and the transcript's last write (20:03:33.579Z) is earlier |
| U2a | Job-hour budget for the diagnostic phase (Tasks 62-66), set by you through the new `--job-hours` option in `.mcp.json` or in the driver's command line | Task 61 | 12 h in total (about 8 h usable) |
| U2b | Job-hour budget for the campaign (Tasks 68-74) | Task 67 | Decide from Task 67's measured estimate |
| U3 | Authorize downloading the MathWorks MATLAB MCP Core Server release binary (an installation), or install it yourself and give the path | Task 75 | Use the official release from github.com/matlab/matlab-mcp-core-server |
| U4 | Consent to attach to the GUI for the front and isometric captures (Preferences › Automation, then the consent dialog) | Task 73 | |
| U5 | Campaign scope: refinement levels for each target; replay every reported probe or only the cited ones; D-04 sensitivity as explicit searches or as a critical fill versus Bo_eff curve (only if Task 67's check passes) | Task 67 | The lean rules in section 3 |
| U6 | Independent review: `/code-review ultra` (you launch it; it is billed) or the reviewer prompt in fresh sessions, ideally on another model | Task 84 | Both, with ultra first on the product commits |
| U7 | Gaps G-1 and G-2: implement them (Task 60) or record a reviewed exclusion | Task 60 | Implement; they are small |
| U8 | Approvals only a person can give: trace overlays, `review` gates, checkpoint D, and how D-01 is told to the thesis author | Tasks 73, 77-82 | |

## 3. Compute estimate (planning aid, not a measurement)

Assumptions:

- Measured: R0.1 probes take 390 s at refinement 1 and 1,890 s at
  refinement 2.
- Assumed: a converged R4.5 or R9 probe at refinement 1 takes 1,500 s (the
  failed 30000-cap probes ran 1,345 s). Refinement 2 costs 5 times
  refinement 1 (the R0.1 ratio is 4.9). A capsule costs 1.5 times a sphere of
  the same radius.
- Every replayed probe costs its run time again, because `replay_cli` adds
  its time to the run.
- A full critical-fill search has 2 endpoints plus 3 rounds of 4 probes
  (14 probes). A lean search has a bracket at most 0.05 wide, centred on the
  published value: 2 endpoints plus 2 rounds (10 probes). A lean mesh check is
  2 probes at refinement 2, run at the final refinement-1 bracket; A-03 is
  satisfied when their events match.

| Work | Full scope (engine-h) | Lean scope (engine-h) |
| --- | --- | --- |
| R3.1 remaining 4 large cases, replayed | 20 | 12 (refinement 2 for the published coefficient only) |
| R3.2/R3.3, 9 m searches for both coefficients | 80 | 27 |
| R3.2 D-04 sensitivity | 53 | 13 (an endpoint check at each Bo_eff) |
| R3.5/R3.8 capsule and vane searches (about 7) | more than 300 | 52 (refinement 1, cited probes replayed) |
| Single solves R3.4, R3.6, R3.7, R3.9 | 15 | 15 |
| **Total** | **several hundred** | **about 120** (about 30 wall hours on 4 engines) |

The large-tank cost is unmeasured until convergence is solved, so treat
these numbers as uncertain by a factor of about 2-3. Task 67 recomputes the
table from measured times before asking U2b.

## 4. Order of work

```
F1 product:  55 ─ 56 ─ 57 ─ 58 ─ 59 ─ 60(U7)
                     │
F2 unblock:          └─ 61(U1,U2a) ─ 62 ─┬─ pass ─ 64 ─ 65 ─ 66
                                         └─ fail ─ 63 ──────── 66
F3 campaign: 67(U2b,U5) ─ 68 ─ 69 ─ 70 ─ 71 ─ 72 ─ 73(U4) ─ 74   (= Task 47)
F4 MATLAB:   75(U3) ─ 76 ─ 77(U8) ─ 78 ─ 79 ─ 80 ─ 81            (= Tasks 48-50)
F5 finish:   82 report + checkpoint D (needs 74, 81)
             83 release refresh (after the last product card; may run in parallel with F3/F4)
             84 independent review (U6; after 83)
```

Tasks 63 and 66 always run. Task 63 runs on either branch when the
diagnostic fails, and is optional after a pass. F4 can run in parallel with
F3 once U3 is answered, because the two phases share no files except
`research.json`. Run cards that write `research.json` one at a time.

## Global Constraints

**Scope and branch.**

- Work on branch `mcp-research`. One card per session. One commit per card,
  using the card's commit message. Never push, merge, publish, install or
  uninstall. The user installs software or authorizes it (U3).
- Do only what the card says. Do not refactor, reformat or rename outside it.
  If the card is wrong about an interface, stop and report NEEDS_CONTEXT
  with the path, symbol and diagnostic. Do not redesign an accepted decision
  (D-nnn or MR-n).
- Never edit `.mcp.json`, Codex or Claude client MCP configuration, or
  Automation preferences. Budgets and consent belong to the user.

**Reading limits.**

- Read only the card's listed files, in batches of at most 600 lines. Never
  read these files whole: `gui/actions.cpp`, `gui/shell.cpp`,
  `gui/fluid/generator.cpp`, `gui/fluid/designpanels.cpp`,
  `gui/fluid/designworkspace.cpp`, `gui/main.cpp`, `gui/CMakeLists.txt`,
  `src/*.c`. Find the place with `rg -n '<anchor>' <file>` and read about 80
  lines around it.
- Line numbers refer to `68bc56bc` and may have moved. Search for the quoted
  anchor text.
- Keep tool output small: send build logs to a file and show the errors and
  the last 40 lines. Keep exit codes before filtering.

**Repository rules.**

- The engine is the only numerical authority (D-003). Numbers come from the
  state route, element pages, run files or MATLAB result files, never from
  snapshot floats or hand typing.
- Model commands go through `Workspace::submit` (MCP) or `Shell::dispatch`
  (GUI). Design changes go through `Workspace::replaceDesign` or
  `Shell::applyDesignEdit`.
- Protocol v1 is frozen. Engine C sources are not touched by this plan.
- New `FluidDesign` JSON keys are written only when they differ from their
  default. Generated bytes for existing designs must not change: check the
  15 templates and the 7 research designs strictly, old against new.
- Physics: tolerances stay as recorded in `research.json` and in the
  amendments under `research/veal-2026/data/inputs/`. A campaign schedule
  change needs a new amendment file and an `assumption_add` entry before its
  first run. Failed runs are preserved, never replayed and never compared.
- MCP upkeep (`gui/mcp/AGENTS.md`): a new optional field or resource bumps
  the catalog minor version in `gui/mcp/version.cpp`. A new design field
  needs a `design_edit` operation and must appear in `design_get`'s outline.
- C++17 with Qt 6.8.3 APIs that also exist in Qt 6.4. Match the surrounding
  style (dense one-line style in `gui/mcp/`). Add tests to existing test
  files, so `gui/CMakeLists.txt` stays unchanged. A new `.cpp` must be
  listed by hand.
- Real-window routes run off the desktop (`-qwindowgeometry 1400x900+-4000+-4000`).
  Never use the offscreen or minimal Qt platform for a real-graphics check.
- Never commit the thesis PDF or cropped figures (MR-17).

**Campaign execution rules.**

- Run long drivers detached, so an interrupted agent cannot kill them. Use
  `Start-Process -FilePath build-mcp-gui/mcp-sdk-venv/Scripts/python.exe -ArgumentList <script> -RedirectStandardOutput <log> -RedirectStandardError <err> -WindowStyle Hidden -PassThru`,
  record the PID, and read the log. Never run a solve inside a foreground
  call that can be aborted.
- Run one Evolver MCP host per project while jobs run (F-B4). Before
  starting, list `evolver*` processes with
  `Get-CimInstance Win32_Process | Where-Object Name -match 'evolver' | Select ProcessId,ParentProcessId,Name,CreationDate,CommandLine`
  and save the list with the evidence.
- Do not compute through `engine_command` or `action_run` before Task 59
  lands, because that time is not charged (F-B2).
- On `needs_confirmation` (`over_budget`, `overwrite`, `attach`), stop and
  ask the user in chat. Pass `overwrite: true` only for the exact file the
  user approved.
- `runs/*/status.json` and run folders are ignored local evidence. Commit
  compact reports under `research/veal-2026/reports/` with SHA-256 values of
  the raw files.

**Chapter 3 campaign cards (Tasks 67-74).** Use the campaign agent prompt.
Each card:

- runs only after Task 66 has produced a convergent large-tank schedule (if
  none exists, the card stops with BLOCKED);
- stays inside the budget fixed in Task 67;
- replays every reported probe in a fresh CLI;
- writes or updates `data/results/<target>.result.json` with
  `producer.tool: "evolver"`, the run ids and both coefficient variants;
- ends with `target_evaluate` for all nine Chapter 3 targets.

Tolerances that are still null are fixed at their first qualified run, with
the reason recorded. Ask a person for any approval.

**MATLAB cards (Tasks 75-81).** These cards need the MATLAB MCP Core Server
tools `run_matlab_file` and `run_matlab_test_file`. Never substitute direct
batch MATLAB or a Python model. Follow `doc/agent/matlab-contract.md` and the
library in `research/lib/matlab/`. Every number comes from a result file
written by a script under `research/veal-2026/matlab/`.

**Builds (PowerShell, repository root).**

```powershell
cmake -S . -B build-native -G 'MinGW Makefiles' '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' '-DCMAKE_BUILD_TYPE=Release' '-DEVOLVER_HEADLESS=ON' '-DEVOLVER_BUILD_ENGINE=ON' '-DEVOLVER_BUILD_GUI=OFF'
cmake --build build-native --parallel 2 *> build-native/build.log; $LASTEXITCODE
$env:PATH = "C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH"
cmake -S . -B build-mcp-gui -G "MinGW Makefiles" "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" "-DEVOLVER_BUILD_CLI=OFF" "-DEVOLVER_BUILD_GUI=ON" "-DEVOLVER_BUILD_MCP=ON" "-DCMAKE_BUILD_TYPE=Release" "-DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/mingw_64" "-DCMAKE_C_COMPILER=C:/Qt/Tools/mingw1310_64/bin/gcc.exe" "-DCMAKE_CXX_COMPILER=C:/Qt/Tools/mingw1310_64/bin/g++.exe" "-DCMAKE_MAKE_PROGRAM=C:/Qt/Tools/mingw1310_64/bin/mingw32-make.exe"
cmake --build build-mcp-gui --parallel 4 *> build-mcp-gui/build.log; $LASTEXITCODE
```

If a running GUI or MCP host locks a binary, do not stop the user's process.
Ask the user, or wait for an owned process to finish.

**Checks (light by default).**

- While iterating, run one suite:
  `build-mcp-gui/gui/bin/evolver-gui-unit.exe <suite>`. Before the commit,
  run all suites: `ctest --test-dir build-mcp-gui -R gui-unit --output-on-failure`.
- When MCP behaviour changes, run the SDK harness:
  `build-mcp-gui/mcp-sdk-venv/Scripts/python.exe gui/mcp/python/test_mcp.py`.
  It uses the default server, engine and CLI paths.
- Run real-window routes only when the card names them. The full regression
  batch, numerics and packaging run once, in Task 83.
- A card that changes visible UI ends with full-window captures at actual
  DPR 1 and 2 and stops for the user's screenshot approval.

**Reporting.** Status words: DONE, DONE_WITH_CONCERNS, NEEDS_CONTEXT,
BLOCKED. Report path: `.sdd/mcp-research/task-N-report.md`. Label a check
that was not run NOT RUN, never PASS. Compact evidence goes under
`planning/agent/validation/finalize-N/checks.txt` for product cards, and
under `research/veal-2026/reports/` for campaign cards.

## Phase F1: product prerequisites

### Task 55: `session_open` keeps user text (one shared design reader)

**Product.** Tier A. Size: 3 files plus tests, about 80 lines. Depends: none.

Read: `gui/mcp/sessions.h` and `gui/mcp/sessions.cpp` (whole, 85 lines);
`gui/mcp/tools_design.cpp` around `name=="design_open"` (lines 70-80);
`gui/fluid/datafiledoc.h` (`struct DesignFile`, `readDesignFile`);
`gui/fluid/templates.cpp:34-50`; `gui/tests/test_mcpdesigntools.cpp:1-95`;
`gui/mcp/python/test_mcp.py:80-200` (the `call` helper and one group) and its
last 20 lines.

Do:

1. Declare in `sessions.h` and define in `sessions.cpp`:
   `std::optional<Fluid::FluidDesign> readDesignDocument(const QString &path,const QByteArray &bytes,QString *error);`
   - Path ends in `.fe` (case-insensitive): call `Fluid::readDesignFile`. If
     there is no design, or `problems` is not empty, set `*error` to
     `"Invalid embedded design: "+problems.join("; ")` and return nullopt.
     Otherwise return the design with `userText` set to the parsed
     `userText`.
   - Any other path: parse a JSON object and call `FluidDesign::fromJson`.
     `userText` stays empty. On failure, return nullopt with `fromJson`'s
     error, or `"Invalid design document"`.
2. `SessionManager::open` uses it. Keep the existing order: path policy, the
   16 MiB limit, then parse. A parse failure refuses before an engine is
   acquired, as today.
3. `design_open` uses it. Keep its `.fe`-only check, its messages
   (`"Cannot read design .fe file"`, `"Design file exceeds 16 MiB"`) and its
   behaviour.
4. Change nothing in `loadTemplate`.

Tests (suite `mcpDesignTools`):

- Bytes saved by the existing `design_save` fixture, which carry
  `"// preserved user text\n"`, return a design whose `userText` equals the
  saved one.
- A `.fe` file whose embedded block is corrupt returns nullopt and an error
  that starts with `Invalid embedded design`.
- A `.json` document returns a design with empty `userText`.
- For each `Fluid::templateLibrary()` resource,
  `readDesignFile(bytes).userText.trimmed()` is empty. If this fails, stop and
  report NEEDS_CONTEXT; do not change templates.
- The existing `design_open` checks still pass.

SDK harness, new group 11 (real engine, no solve):

- In the temporary project, `design_new` (template `01-sessile-drop`), then
  `design_save` to `u.fe`.
- Append `"\n// sdk-user-text-marker\n"` to the file bytes.
- Route A: `session_open({design: "u.fe"})`, then
  `design_generate({path: "a.fe"})`.
- Route B: `session_open({})`, then `design_open({path: "u.fe"})`, then
  `design_generate({path: "b.fe"})`.
- Require that both generated files contain the marker and are byte-equal
  (D-223 makes generated identities deterministic).
- Print `PASS 11 user text: session_open and design_open agree` and change
  the final line to `RESULT PASS (11 groups; official mcp SDK 1.27.1)`.

Research check (evidence only, not committed code): with the new build, for
each `research/veal-2026/designs/*.fe`, route A and route B give an equal
`design_get` outline and byte-equal `design_generate` output. Write the
paths and SHA-256 values to `planning/agent/validation/finalize-55/checks.txt`.

Checks: Qt build; `mcpDesignTools`; all suites; SDK harness 11/11.

Commit: `fix(mcp): keep user text when session_open reads a design`

### Task 56: Run owners, shutdown marking and decision D-228

**Product.** Tier B. Size: 3 files plus tests and a decision, about 150
lines. Depends: 55.

Read: `gui/mcp/runstore.h`; `gui/mcp/runstore.cpp` (whole, 202 lines);
`gui/mcp/tools_replay.cpp:30-90`; `gui/mcp/stdiotransport.cpp:15-70`;
`gui/engine.cpp:80-95`; `gui/tests/test_mcprunstore.cpp`;
`gui/tests/test_mcpreplay.cpp`; the last 40 lines of
`planning/gui/DECISIONS.md` (for the format).

Do:

1. In `RunStore::create`, add to the initial status
   `"owner": {"pid": QCoreApplication::applicationPid(), "host": QFileInfo(QCoreApplication::applicationFilePath()).fileName()}`.
   No other status key changes.
2. Add a process-wide live-run registry in `runstore.cpp` (anonymous
   namespace, guarded for single-thread use like the rest of the file). Each
   entry holds the absolute `status.json` path, a started `QElapsedTimer` and
   a kind (`run` or `replay`). `create()` registers `run`. Add a public method
   `void RunStore::markReplayLive(const QString &id)` that registers `replay`
   for the source run. Call it in `tools_replay.cpp` right after the existing
   `(*status)["replay"]="running";` write succeeds.
3. Add `static void RunStore::markLiveRunsInterrupted()`. For each entry,
   read its `status.json`, then:
   - For kind `run` with status `queued` or `running`: set status
     `interrupted`; set `elapsed_s` to the timer seconds (3 decimals), or to
     the larger value if a numeric `elapsed_s` already exists; add
     `"interruption": {"at": <UTC ISO ms>, "basis": "host_shutdown", "host_pid": <pid>}`.
   - For kind `replay` with `replay` equal to `running`: set `replay` to
     `interrupted`. Do not change `elapsed_s`; the work run carries that time.
   - Skip any entry already terminal. Write with `QSaveFile`. Clear the
     registry afterwards.
4. The first registration connects `QCoreApplication::aboutToQuit` (when an
   instance exists) to `markLiveRunsInterrupted`, once.
5. Do not change `recordedSeconds`. It already charges `interrupted` runs with
   a finite `elapsed_s`, and only `replay == "running"` blocks. Prove this in
   the tests.
6. Write D-228 (or the next free number) in `planning/gui/DECISIONS.md`:
   "Run ownership, shutdown marking and explicit interrupted-run recovery".
   - Runs record their owning host PID. A host marks its own unfinished runs
     `interrupted` at shutdown, with measured elapsed time.
   - A hard kill still leaves `running`, and the project stays blocked until
     the user runs the explicit recovery command (Task 57). Recovery keeps the
     original status bytes and charges an upper bound: the end of the run is
     the recovery time, or a user-attested end time no earlier than the last
     recorded activity.
   - Unknown time never becomes zero. Recovery never creates numerical
     results. Hosts must restart after recovery, because the total is read
     at startup.

Tests:

- Suite `mcpRunStore`: `create` writes `owner.pid` equal to
  `applicationPid`. A `running` run marked interrupted gets status
  `interrupted` and a finite `elapsed_s` of at least 0, and `recordedSeconds`
  becomes finite. A run already `ok` is unchanged byte for byte. A source run
  with `replay: running` registered by `markReplayLive` becomes
  `interrupted`, and its `elapsed_s` is unchanged.
- Suite `mcpReplay`: existing checks pass.

Lifecycle reproduction (evidence, temporary project only, never
`research/veal-2026`):

- With the SDK venv, open a session, `design_new` a template, set
  `convergence_iterations` high enough that `design_solve` runs at least
  30 s, then `design_apply` and `design_solve` with `wait_s: 0`.
- Case (a): exit the client context, which closes stdin. Expect the run
  status to become `interrupted` with `elapsed_s`, and no `evolver-engine.exe`
  left (process list before and after).
- Case (b): repeat, but `Stop-Process -Force` the `evolver-mcp.exe` PID.
  Expect the status to stay `running` and the engines to exit.
- Record PIDs, times and status JSON in
  `planning/agent/validation/finalize-56/checks.txt`. This establishes the
  mechanism for both kinds of termination. It does not prove what killed the
  2026-10-24 host.

Checks: Qt build; `mcpRunStore`; `mcpReplay`; all suites; SDK 11/11.

Commit: `feat(mcp): record run owners and mark runs interrupted at host exit`

### Task 57: Explicit interrupted-run recovery command

**Product.** Tier B. Size: 3 files plus tests and docs, about 200 lines.
Depends: 56.

Read: `gui/mcp/runstore.h` and `gui/mcp/runstore.cpp` (after Task 56);
`gui/mcp/app/main.cpp` (whole, 84 lines); `gui/mcp/policy.h`;
`doc/agent/research.md` (search `budget`); `gui/mcp/AGENTS.md`; D-228.

Interface (`runstore.h`):

```text
struct RunRecovery { QString reason; QDateTime now, endedBefore; QStringList activity, evidence; bool legacyOwnerExited=false; std::function<bool(qint64)> alive; };
std::optional<QJsonObject> RunStore::recoverInterrupted(const QString &id,const RunRecovery &,QString *error);
bool processAlive(qint64 pid);   // free function in runstore.cpp
```

`processAlive`: on Windows, `OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION)`.
A null handle with `ERROR_INVALID_PARAMETER` means not alive. With a handle,
`GetExitCodeProcess` equal to `STILL_ACTIVE` means alive. Any other failure,
such as access denied, counts as alive, because refusing is the safe side.
Elsewhere use `kill(pid,0)==0 || errno==EPERM`.

Rules for `recoverInterrupted`, in this order (`error` gets the quoted text):

1. `status.json` must have `kind` `evolver-mcp-run` and a matching `id`, and
   status `queued` or `running`, or `replay` `running`. Otherwise refuse:
   `"Run is not interrupted"`.
2. If `owner.pid` is present and `alive(pid)` is true, refuse:
   `"Owning host <pid> is still running"`. If `owner` is absent, require
   `legacyOwnerExited`, or refuse:
   `"Run has no recorded owner; verify that no host owns it and pass --legacy-owner-exited"`.
3. `start` is `status.time`, parsed with `Qt::ISODateWithMs` as UTC. `end` is
   `endedBefore` when valid, otherwise `now`. Refuse when `end < start` or
   `end > now + 1 s`.
4. Activity lower bound: the latest `lastModified()` over the files in
   `runs/<id>/` and the `activity` files. Activity files must resolve inside
   the project and exist. Refuse when `end` is before that time:
   `"ended-before precedes recorded activity <path> <time>"`.
5. Evidence files must resolve inside the project and exist. Record each path
   with its SHA-256.
6. Write the original status bytes unchanged to
   `runs/<id>/status.original.json` with `NewOnly`. Refuse if the file
   exists: `"Recovery already attempted for <id>"`.
7. The new status is the original object plus:
   - status `interrupted` when it was `queued` or `running`;
   - `replay` `interrupted` when it was `running`;
   - `elapsed_s` equal to `end-start` in seconds (3 decimals), for a status
     recovery only;
   - a `recovery` object: `recovered_at`, `reason`, `end_basis`
     (`ended_before` or `recovery_time`), `ended_before`, `charged_s`,
     `owner_check` (`recorded_owner_exited` or `legacy_owner_attested`),
     `activity` (path and modified time for each file), `evidence` (path and
     SHA-256), and `original_status_sha256`.

   Write it with `QSaveFile`. A replay-only recovery charges nothing, because
   the work run carries the time.
8. Append a ledger row through `RunStore::append`. Use the latest row for
   this id when one exists, otherwise the status fields: `id`, `time`,
   `target`, `kind` set to `run_kind`, `design_sha256`, `engine_build`,
   `schedule`, empty `params` and `energy`, `converged` false, status
   `interrupted`, and `replay` as in the new status.
9. Never touch `model.fe`, `run.cmd`, `transcript.txt` or `results.json`, and
   never write a numerical result.

Command-line mode (`main.cpp`):

- Options: `--recover-run <id>`, `--reason <text>` (required, at most 1000
  characters), `--ended-before <ISO UTC>`, `--activity <path>` (repeatable),
  `--evidence <path>` (repeatable) and `--legacy-owner-exited`. Paths resolve
  against `--project`.
- With `--recover-run`, handle recovery right after the project check and
  before resolving the engine. Do not start the server. Print the new status
  as compact JSON on stdout and exit 0. On refusal, print the error on stderr
  and exit 3.
- Use the real `processAlive` and `QDateTime::currentDateTimeUtc()`.

Docs:

- `doc/agent/research.md` (compiled into the `evolver://guide/research`
  resource): an "Interrupted runs" section. It explains the lock, says that
  recovery is a user action, gives the command and an example, and says to
  restart every MCP host for the project afterwards.
- `gui/mcp/AGENTS.md`: one rule line pointing to D-228.

Tests (suite `mcpRunStore`, with a fake `alive`):

- A live owner is refused. A dead owner recovers with `charged_s` equal to
  `end-start`.
- A legacy run without the flag is refused; with the flag it recovers.
- An `endedBefore` earlier than an activity file's mtime is refused (set the
  mtime with `QFile::setFileTime`).
- A future `endedBefore` is refused. A second recovery is refused.
- A replay-only recovery leaves `elapsed_s` unchanged.
- The ledger row has status `interrupted`.
- `recordedSeconds` after recovery equals the previous finite total plus
  `charged_s`.
- `status.original.json` equals the original bytes exactly.

Command check: run the built `evolver-mcp.exe` on a copied fixture project in
`%TEMP%`. Expect exit 0 for a valid recovery and exit 3 for a refusal.
Record this in `finalize-57/checks.txt`.

Checks: Qt build; `mcpRunStore`; all suites; SDK 11/11.

Commit: `feat(mcp): add explicit interrupted-run recovery`

### Task 58: User-owned headless budgets

**Product.** Tier A. Size: 2 files plus tests and docs, about 60 lines.
Depends: none (run after 57 to keep `main.cpp` edits in sequence).

Read: `gui/mcp/app/main.cpp`; `gui/mcp/policy.h`; `gui/mcp/policy.cpp`;
`gui/automationpreferences.cpp:1-30` (the existing bounds);
`gui/tests/test_mcppolicy.cpp`; `gui/README.md` (search `evolver-mcp`);
`doc/agent/research.md` (search `budget`).

Do:

1. In `policy.h`/`policy.cpp`, add
   `bool applyBudgetOption(Budget &,const QString &name,const QString &value,QString *error);`
   with these accepted values:
   - `engines`: integer 1..64;
   - `job-hours`: finite, greater than 0, at most 10000;
   - `disk-gb`: finite, greater than 0, at most 1000;
   - `sweep-points`: integer 1..100000.

   Anything else returns false with `"Invalid --<name>"`.
2. In `main.cpp`, add the options `--job-hours`, `--disk-gb` and
   `--sweep-points`, and route `--engines` through the helper as well. Set
   `jobs.hourBudget` after the options are applied, as today.
3. Docs:
   - `gui/README.md`: list the options.
   - `doc/agent/research.md`: the host configuration is the user's budget
     (for example, `.mcp.json` `args`). `research.json` `budget` is
     informational. Agents must never edit client configuration to raise a
     budget.

   Do not edit `.mcp.json`.

Tests (suite `mcpPolicy`): accept the boundary values; refuse 0, negative
values, NaN, values above each upper bound, non-integers for the integer
options, and an unknown name.

Manual check: start `evolver-mcp.exe --project <temp> --job-hours 12`. The
`session_open` result's `budget.job_hours` must be 12. Record this in
`finalize-58/checks.txt`.

Checks: Qt build; `mcpPolicy`; all suites.

Commit: `feat(mcp): let the user set headless budgets`

### Task 59: Charge interactive time and parallel engine time (decision D-229)

**Product.** Tier B. Size: about 7 files with small edits, about 150 lines.
Depends: 57.

Read: `gui/mcp/runstore.h` and `gui/mcp/runstore.cpp`; `gui/mcp/jobs.h` and
`gui/mcp/jobs.cpp`; `gui/mcp/sessions.h`; `gui/mcp/hosttools.cpp:20-34`;
`gui/mcp/tools_core.cpp:19-60` and `:110-125`;
`gui/mcp/tools_actions.cpp:100-120`; `gui/mcp/tools_study.cpp:295-310`;
`gui/mcp/tools_criticalfill.cpp:89-210` (two batches); tests
`test_mcprunstore.cpp`, `test_mcpjobs.cpp`, `test_mcpcoretools.cpp`.

Do:

1. **Durable interactive usage.**
   `bool RunStore::appendUsage(const QString &tool,const QString &session,double seconds,QString *error);`
   appends to `runs/usage.csv`, with header `time,tool,session,elapsed_s`.
   Use the same RFC 4180 quoting, `QLockFile` and disk-budget check as
   `append`. `recordedSeconds` adds every row. A missing file adds 0. A
   malformed file gives infinity with the diagnostic
   `"Invalid usage ledger"`, the same conservative rule as a bad status.
2. **Charge hook.** Add to `SessionManager`:
   `std::function<void(const QString &tool,const QString &session,double seconds)> charge;`.
   The handlers for `engine_command` (`tools_core.cpp:118`), `action_run`
   (`tools_actions.cpp:112`) and the report command of `results_get`
   (`tools_study.cpp:303`) time the call from dispatch to reply with
   `QElapsedTimer`, failures included, and call `charge` once.
   `registerHostTools` sets
   `charge = { jobs.previousSeconds += seconds; RunStore(sessions.project).appendUsage(...) }`.
   When the durable append fails, the in-memory charge stays, and the tool
   result gains `"usage_recorded": false`. Commands inside jobs (the other
   `runWorkspaceCommand` callers: `tools_criticalfill.cpp:182`,
   `tools_export.cpp:80`, `tools_study.cpp:274`, `tools_sweep.cpp:161`) must
   not call `charge`, because their job already carries that time.
3. **Engine-seconds in memory.** Add an optional
   `std::function<double()> engineSeconds;` to `JobHandle`.
   `JobManager::runtimeSeconds` uses it when set, and `elapsedSeconds()`
   otherwise. Critical fill sets it in `prepare`. It returns the preparation
   time (job elapsed while preparing), plus every saved probe's recorded
   charge (the value passed to `recordStudyRun`), plus
   `job.elapsedSeconds() - p->began` for each dispatched, unsaved probe. Keep
   the live probes in a container on `Execution`. After this change, the
   in-memory total equals what the run files will record.
4. Write D-229 (or the next free number): "Job hours are engine-hours". The
   budget counts each run's own elapsed time, parallel probes separately,
   plus interactive command time. It is durable in run status files and
   `runs/usage.csv`. Headless budgets are host options owned by the user
   (Task 58). Update the budget paragraph in `doc/agent/research.md` to say
   the same.

Tests:

- `mcpRunStore`: append and parse usage rows; malformed usage gives
  infinity; `recordedSeconds` includes the usage rows.
- `mcpJobs`: with `engineSeconds` set to a lambda that returns 100,
  `runtimeSeconds` includes 100 and not the wall time.
- `mcpCoreTools`: a fake-workspace `engine_command` calls the hook once, with
  seconds of at least 0.
- If the existing `mcpCriticalFill` fake fixture can finish two probes, check
  that `runtimeSeconds` is at least the sum of the recorded probe times.
  Otherwise write NOT RUN and leave the check to Task 83's critical-fill
  route.

Checks: Qt build; the four suites; all suites; SDK 11/11.

Commit: `fix(mcp): charge interactive and parallel engine time to the budget`

### Task 60: Research prompts and manual and run resources (U7)

**Product.** Tier A. Size: 3 files plus tests, about 120 lines. Depends: 59.
Run it only if the user chose "implement" for U7. Otherwise write the
reviewed exclusion as one paragraph in D-229's follow-up section and commit
it as `docs(mcp): record excluded prompts and resources`.

Read: `gui/mcp/toolregistry.h:43-68`; `gui/mcp/hosttools.cpp:34-60`;
`gui/mcp/tools_research.cpp:160-173` (resource template example);
`gui/mcp/mcpserver.cpp` (search `prompts/get`); `gui/mcp/app/main.cpp` and
`gui/automation.cpp:40-50` (where `PromptRegistry` lives);
`gui/tests/test_mcpserver.cpp`.

Do:

1. Add `void registerPrompts(PromptRegistry &)` in `hosttools.cpp`, and call
   it from `main.cpp` and `automation.cpp`.
2. Register four prompts. Each returns one user-role text message that names
   the guides and tools to use and contains no numbers:
   - `replicate-target` (argument `target`, required);
   - `critical-fill-study` (`design`, `gas`);
   - `gg-tank-setup` (`radius`, `body`);
   - `matlab-handoff` (`target`).
3. Register the resource template `evolver://manual/{page}`. `page` must
   match `^[A-Za-z0-9_-]+\.htm$`. It reads from the repository `doc/` root
   only through `Policy::canRead`, as `text/html`.
4. Register the resource template `evolver://run/{id}/{file}`. It goes
   through `RunStore::artifactPath` (whose name validation applies), reads
   at most 16 MiB, and sets the MIME type from the extension (`.json`,
   `.txt`, `.fe`, `.cmd`, `.csv`).
5. Bump the catalog minor version in `version.cpp`.

Tests (`mcpServer` or a new section in `mcpResearch`): `prompts/list` has 4
entries; `prompts/get` without a required argument is an error; a manual page
with `../`, a slash or a wrong extension is refused; a run file with an
unsafe name is refused.

Checks: Qt build; the suite; all suites; SDK 11/11 (its resource listing
check must still pass).

Commit: `feat(mcp): add research prompts and manual and run resources`

## Phase F2: unblock the Chapter 3 runs and diagnose the large tank

### Task 61: Recover run 20261024-195911-1 (U1, U2a)

**Campaign** (operations). Tier B. Depends: 56, 57, 58 (59 recommended).

1. Ask the user U1 (the charge basis) and U2a (job hours for Tasks 62-66).
   Record both answers in `.sdd/mcp-research/progress.md`.
2. Save the process list (Global Constraints) to
   `build-mcp-gui/task61/processes.txt`. If any `evolver-mcp.exe` or
   `evolver-gui.exe` created before 2026-10-24T19:59:11Z is alive, stop and
   ask the user. Otherwise no live host can own the run.
3. Run the recovery from the repository root (shown for U1 = a; for U1 = b
   omit `--ended-before`):

   ```text
   build-mcp-gui/gui/bin/evolver-mcp.exe --project research/veal-2026 --recover-run 20261024-195911-1
     --reason "Owned host and engines absent since 2026-10-24T20:06:52.297Z (reports/R3.1-cg-interruption.json); invalid diagnostic, no results"
     --ended-before 2026-10-24T20:06:52.298Z
     --activity runs/mcp-eacc6e49cd984a6cb4eae408176497df/transcript.txt
     --evidence reports/R3.1-cg-interruption.json --legacy-owner-exited
   ```

   Expected for U1 = a: exit 0, `charged_s` 460.966, `status` `interrupted`,
   and `status.original.json` SHA-256 equal to
   `456ae3575a4e5f10c668806b8c0aa21cef445f7d86f96b75dd15c9baa4eb0817`.
4. Ask the user to restart every Evolver MCP host for the project (for
   example `/mcp` reconnect in Claude Code), now with the U2a `--job-hours`
   value set by the user. Record the new host PIDs.
5. Recompute the durable total offline: a short script that applies the
   `recordedSeconds` rules to all status files and `usage.csv`. It must be
   finite and equal to 13,788.271 s plus `charged_s` (plus any usage rows).
6. Write `research/veal-2026/reports/R3.1-cg-interruption-recovery.json`
   with:
   - the command and exit code;
   - the hashes of the status before and after, and of `status.original.json`;
   - the summary process list;
   - the recomputed total;
   - the statement "no numerical result; the run remains an invalid
     diagnostic".

   Keep `R3.1-cg-interruption.json` unchanged. Run `target_evaluate` for
   R3.1-R3.9 and record that the results are unchanged.

Commit: `research(veal): recover interrupted diagnostic accounting`

### Task 62: The prespecified conjugate-gradient diagnostic

**Campaign.** Tier C. Depends: 55 (or the validated workaround), 61.
Budget: one job of at most 900 s, plus one replay of at most 900 s if the
gates pass.

1. Before any solve, record amendment A-21 through `assumption_add`
   (`overwrite: false`). Write
   `data/inputs/R3.1-cg-diagnostic-interpretation-20261024.json` with the
   decision table below and its reason: D-165, the stall warning in
   `doc/iterate.htm`, and that the earlier attempt was invalid because its
   settings were dropped. The physics, workload and gates stay those of
   `R3.1-cg-diagnostic-20261024.json`.
2. Copy `.sdd/mcp-research/task47-cg-diagnostic.py` to
   `task47-cg-diagnostic-v3.py`. Keep the `session_open({})` +
   `design_open` route and every existing pre-solve assertion. Add:
   - after the job finishes, `runs/<id>/model.fe` contains
     `conj_grad on;` and `body[1].target := 1.0999999999999999;` exactly
     once each;
   - the final `engine_state` body `target_volume` is `1.0999999999999999`,
     `solver.conjugate_gradient` is true, and `gg_k` is `1`.

   Run it detached (Global Constraints).
3. Gates (unchanged): |E − `gui_converge_previous`| ≤ 1e-10; relative volume
   ≤ 1e-8; steps ≤ 10000.
4. Decision table:

   | Outcome | Meaning | Next |
   | --- | --- | --- |
   | Energy or volume gate fails | Conjugate gradients do not resolve the large-tank failure | No replay; Task 63, then Task 66 on the schedule branch |
   | Both gates pass and fresh CLI replay passes at 1e-12 | Conjugate gradients reach the energy-change gate; equilibrium not established (D-165) | Tasks 64-66 (Task 63 optional) |
   | An assertion fails, or a job error or the 900 s bound | Invalid or incomplete diagnostic | Stop with NEEDS_CONTEXT and the call and its result |

5. Write `reports/R3.1-cg-diagnostic-result.json` with the full engine
   strings, the run id, the hashes and the outcome row. This is never a
   matrix probe. Run `target_evaluate` for all nine targets.

Commit: `research(veal): record the conjugate-gradient diagnostic`

### Task 63: Large-tank mesh and constraint diagnostic

**Campaign.** Tier C. Depends: 59 (interactive time must be charged), 61.
Budget: one replay of a failed probe (about 1,400 s) plus at most 120 s of
queries.

Purpose: establish, or rule out, wall-constraint chattering and poor element
quality at the failed state. Diagnostics are advisory. They are never results.

1. Read `doc/elements.htm` (search `hit_constraint`), `doc/constrnt.htm`
   lines 145-160, `reference/collicott-guide/ch08-09-grid-and-drawing.md`
   (face aspect ratio and edge checks) and
   `reference/collicott-guide/ch19-tanks-pmds.md` (search `hit_constraint`).
2. Open a session, then `design_open` `designs/sphere-R4.5.fe`, then Generate
   and Apply. Find the tank-wall constraint name or number in the generated
   datafile.
3. Reproduce the failed state with `engine_command`
   `read "<project>/runs/20261024-171138-1/run.cmd"`. Set `timeout_s` to
   about the original 1,343 s plus 20 %. The final energy must equal that
   run's recorded engine energy to 1e-12 relative. Otherwise stop and record
   the mismatch.
4. Query with short `engine_command` prints or `elements_query`, saving each
   output to a file:
   - the number of gas vertices with `hit_constraint <wall>`;
   - edge length minimum, median and maximum;
   - facet area minimum and maximum, and the worst aspect ratio from those
     areas and lengths;
   - then 20 single `g 1` steps, recording after each step the energy, the
     scale and the ids of gas vertices with `hit_constraint` set. Count the
     vertices whose state changes between consecutive steps.
5. Write `reports/R3.1-large-mesh-diagnostics.json`. Interpret it by the rule
   fixed here:
   - "chattering established" if at least 1 % of the wall-contact vertices
     change state in at least half of the 20 steps;
   - "quality poor" if the worst aspect ratio or the edge-length ratio exceeds
     the Collicott guidance cited in that file (quote the line);
   - otherwise "not established".
6. Propose at most two ranked corrective schedules, each citing the manual
   or the notes, with physics and tolerances unchanged. Candidates to
   evaluate: interspersing `g` with `hessian_seek` per `doc/constrnt.htm`;
   refinement 2 (already a matrix level); more equiangulation and averaging
   in warmup through `study.iterations`. Do not run them here. Task 66 runs
   one of them after the user sees the cost.

Commit: `research(veal): diagnose large-tank mesh and constraint behaviour`

### Task 64: Study conjugate-gradient option, document and generator (decision D-230)

**Product.** Tier B. Size: 3 source files plus 3 test files, about 120
lines. Depends: 62 with outcome "both gates pass". Otherwise skip Tasks 64
and 65 and record that in progress.md.

Read: `gui/fluid/fluiddesign.h:50-80`; `gui/fluid/fluiddesign.cpp:60-80` and
`:240-260` (the `convergence_iterations` pattern); `gui/fluid/generator.cpp`
around `"evolve.conjugate_gradient"` (lines 885-910 and 1125-1135);
`gui/fluid/filmgen.cpp:245-255` and `:480-496`;
`git show 8a60b4ed -- gui/tests/test_fluiddesign.cpp gui/tests/test_generator.cpp gui/tests/test_filmgen.cpp`
(the D-227 test pattern); D-165 and D-227 in `planning/gui/DECISIONS.md`.

Do:

1. Add `bool conjugateGradient=false;` to `StudySettings`. In JSON it is
   written as `study.conjugate_gradient: true` only when true. On read,
   accept only a JSON boolean; anything else fails with
   `"study conjugate_gradient must be a boolean"`.
2. In the single-body generator path (the function that holds the
   `fluid_solve` command around line 886), when the option is true:
   - first, if any contact is a `CylinderTank` or `BoxTank`, add the error
     `"conjugate_gradient is not available for cylinder or box tank contacts (D-165)"`
     and emit nothing;
   - otherwise prepend `action("evolve.conjugate_gradient",{{"state","on"}})`
     as the first statement of the command body;
   - insert `action("evolve.conjugate_gradient",{{"state","off"}})`
     immediately before the final `action("evolve.go",{{"count","40"}})`.

   The last 40 steps and the `evolve.converge` loop are then always plain
   gradient, and the existing convergence certification
   (`criticalFillConvergence`) is unchanged.
3. Multi-body path (`generateBodies`, lines 1125-1135): keep the existing
   container-solver handling. The option applies to the merged program in
   the same two places. The D-165 refusal already prevents both being
   present.
4. In `filmgen.cpp`, when the option is true, add the error
   `"conjugate_gradient is not available for film studies"`.
5. Write D-230 (or the next free number): the option, its default, the
   plain-gradient certification, the refusals, and that it was added after
   Task 62's evidence. Results are not certified by the option itself.

Tests:

- `test_fluiddesign`: default JSON has no key; round trip when true; a
  non-boolean is refused.
- `test_generator`: when true, the first and pre-`g 40` operations are as
  specified, and the last operation is `evolve.converge` with the unchanged
  tolerance and limit; a cylinder and a box contact are refused; default
  generated text is byte-identical to the text before this change for every
  template.
- `test_filmgen`: a film is refused.

Default-bytes check: run the D-227 script pattern
(`.sdd/mcp-research/convergence-default-bytes.py`) old against new for the 15
templates and the 7 research designs; require a strict match. Record it in
`finalize-64/checks.txt`.

Checks: Qt build; the three suites; all suites.

Commit: `feat(fluid): add a conjugate-gradient approach with plain-gradient certification`

### Task 65: Study conjugate-gradient option, MCP and GUI

**Product.** Tier B. Size: about 7 files with small edits. Depends: 64. UI
change, so it ends with screenshots and stops for the user's approval.

Read: `gui/mcp/designops.cpp:45-55` and `:305-320`; `gui/mcp/hosttools.cpp:40`
(the `study` guide); `gui/mcp/version.cpp`; `gui/fluid/designpanels.cpp`
around `studyConvergenceIterations` (line 689, about 20 lines);
`gui/user-guide.html` and `gui/README.md` (search `convergence`);
`gui/tests/test_mcpdesignops.cpp` (search `convergence_iterations`);
`gui/verify_criticalfill.cpp` (search `convergence`); `git show 8a60b4ed --stat`.

Do:

1. `set_study` accepts `conjugate_gradient` (boolean only).
2. The `study` guide text says: default off; plain-gradient certification;
   refused for cylinder and box tanks and for films; not proof of
   equilibrium.
3. Bump the catalog minor version.
4. Add a GUI checkbox named `studyConjugateGradient`, with the label
   "Conjugate-gradient approach", next to the maximum-convergence-iterations
   field. Its tooltip says the same as the guide text. It edits through the
   existing setting lambda, which goes through `Shell::applyDesignEdit`.
5. Update the user guide and README in one sentence each.

Tests:

- `test_mcpdesignops`: accepts true and false; refuses a string or number.
- `verify_criticalfill.cpp`: one check that toggling the checkbox writes
  `study.conjugate_gradient` and that Undo restores the previous bytes,
  following the D-227 check.

Routes: `--verify-critical-fill` and `--verify-agent-attach` (same-output).
Take full-window Design captures at actual DPR 1 and 2 that show the Study
panel. Stop for the user's screenshot approval.

Checks: Qt build; `mcpDesignOps`; all suites; SDK 11/11; the two routes.

Commit: `feat(mcp): expose the conjugate-gradient study option`

### Task 66: Large-tank convergence attempt

**Campaign.** Tier C. Depends: 62, and either 65 (conjugate-gradient branch)
or 63 (schedule branch). User gate: confirm the budget (U2a) covers the
estimate before starting.

Conjugate-gradient branch:

1. Before running, record amendment A-22 and an input file with these gates:
   - known-case equivalence: rerun the certified R0.1 published refinement-1
     pair (same design, bracket and workload as runs `20261024-152737-2/-3`)
     through `critical_fill_find` with `study.conjugate_gradient: true` and
     `require_convergence: true`;
   - pass when each probe's energy is within relative 1e-9 of the certified
     energy, the topology class is equal, the relative volume is ≤ 1e-8, and
     the fresh CLI replay agrees at 1e-12;
   - reason for 1e-9: both runs are certified to |ΔE| ≤ 1e-10 at energy of
     order 1.
2. Run the known case. If it fails, stop: the option does not reproduce a
   certified equilibrium. Record that and go to the schedule branch only
   with the user's agreement.
3. If it passes: run the R4.5 published refinement-1 pair, cold, final cap
   10000, gates 1e-10 and 1e-8, `require_convergence: true`. If that passes,
   replay both probes, then run and replay the hydrostatic pair.
4. If the large pair fails: record it, preserve it, and stop for the user.
   Do not run a second variant.

Schedule branch: take the top-ranked candidate from Task 63. Record it as
amendment A-22 before running. Run one R4.5 published refinement-1 pair with
that candidate, and apply the same stop rules.

Both branches: write `reports/R3.1-large-convergence-attempt.json` and run
`target_evaluate` for all nine targets.

Commit: `research(veal): attempt large-tank convergence`

## Phase F3: Chapter 3 campaign

The Chapter 3 campaign rules in Global Constraints apply to every card here.

### Task 67: Compute plan, exact equivalence check and budget request (U2b, U5)

**Campaign.** Tier C. Depends: 66 (at least one convergent large pair).

1. From the run status files, measure the engine-seconds per probe for each
   radius, refinement and coefficient, and the replay seconds.
2. Exact equivalence check (no solve): `design_generate` `sphere-R9` with the
   published coefficient at ρ, and again with the hydrostatic coefficient at
   2ρ. Change density through `design_edit` on a copy that is never saved
   over the original design. Compare the two generated datafiles. Pass when
   they differ only in the coefficient and density-derived parameter lines,
   and the products k·B_gg agree to 1e-15 relative. If they differ in any
   other line, record that and do not use the Bo_eff option.
3. Write `data/inputs/chapter3-compute-plan.json`. List per target the
   searches, probes, refinement levels and replays, with engine-hours for
   the full and lean rules (section 3) from the measured costs.
4. Ask the user U2b (the budget) and U5 (the scope) with that table. Record
   the answers as assumptions and amend the campaign plan files with new
   amendment files; never edit old ones.

Commit: `research(veal): plan the Chapter 3 compute budget`

### Task 68: R3.1 completion

**Campaign.** Tier C. Depends: 67.

- Run the remaining R4.5 cases (published and hydrostatic, at the refinement
  levels chosen in U5) with the Task 66 schedule.
- For every qualified probe, call `moments_get` and `topology_get` on a live
  session reproduced from the run. This is the handoff's "standalone live
  moments/topology".
- Update `data/results/R3.1.result.json`, with the classes per radius and
  coefficient, and evaluate.

Commit: `research(veal): complete R3.1`

### Task 69: R3.2 and R3.3, 9 m sphere critical fill and gas volume

**Campaign.** Tier C. Depends: 68.

- Run `critical_fill_find` with event `severed`, for both coefficients, with
  the U5 bracket and tolerance, then the mesh confirmation (A-03).
- R3.3: keep two comparisons separate (`reports/chapter3-source-clarifications.md`):
  the actual gas volume against the solver's own target, at relative
  < 1e-10, and the printed reference of 946.7 m³.
- Run the D-04 sensitivity in the U5 form: σ ± 20 % and ρ ± 10 %, as explicit
  searches, or as a Bo_eff curve if Task 67's check passed.
- Update D-04 with the evidence through `discrepancy_update`.

Commit: `research(veal): run R3.2 and R3.3`

### Task 70: R3.6 and R3.7, moments and perturbation

**Campaign.** Tier C. Depends: 68.

- R3.6: the zero-g baseline (Table 3.1) as its own input case, distinct from
  the 45 % gradient case (D-03). Gate |M|/(V·R) < 1e-10, with the moments
  from `moments_get`.
- R3.7: `move_seed` perturbation under the gradient field and at zero g, and
  the CM offset of +0.85 m. Record the sign of the centroid shift from the
  engine moments, and set the `review` gate to pending for a person.
- Update D-03 with the conclusion about distinct input cases.

Commit: `research(veal): run R3.6 and R3.7`

### Task 71: R3.4 and R3.5, capsules

**Campaign.** Tier C. Depends: 68.

- R3.4: vertical capsule at 45 %. The `review` gate stays pending for a
  person.
- R3.5: horizontal capsule at 45 % is connected (`topology_class`). Zero-g
  critical fill severs at 0.59 (`interval_overlap`).

Commit: `research(veal): run the capsule targets`

### Task 72: R3.8 and R3.9, vanes

**Campaign.** Tier C. Depends: 71.

- R3.8: capsule critical fill (0.78), four vanes (0.45), and the full-vane
  residual (0.025). Use the Task 46 vane designs and `VANES.md` assumptions.
- R3.9: asymmetric horizontal vanes, contact at 0.90 and 0.55, using the
  `touches_feature` or `touches_wall` events. The `review` gates stay pending.

Commit: `research(veal): run the vane targets`

### Task 73: Front and isometric captures (U4)

**Campaign.** Tier B. Depends: 68-72 (captures of qualified runs only).
User gate: U4.

1. Ask the user to enable Preferences › Automation, open
   `research/veal-2026` in the GUI and accept the consent dialog for this
   client.
2. For each figure-matching target, load the qualified run's frozen source in
   the attached session and reproduce its final state, as in Task 63 step 3.
   Then call `viewport_capture` for the saved views `Front` and `Isometric`,
   and `figure_register` the captures.
3. Images are display evidence only. No number comes from an image.
4. `review` gates stay pending. Ask the user to review in
   RESEARCH › Figures.

Commit: `research(veal): capture Chapter 3 views`

### Task 74: Chapter 3 close-out (completes Task 47)

**Campaign.** Tier C. Depends: 69-73.

Update through `discrepancy_update`:

- D-01: both coefficients side by side for every Chapter 3 target, plus the
  G-GG2 calibration from checkpoint B. The user decides how the author is
  told (U8).
- D-03 and D-04: their conclusions.
- D-06: resolved by the Task 66 schedule, with evidence.

Then evaluate all nine targets and list them by status in the report.

Commit: `research(veal): run the Chapter 3 targets`

## Phase F4: MATLAB chapters

The MATLAB rules in Global Constraints apply to every card here. These cards
complete original cards 48-50.

### Task 75: Connect the MATLAB MCP Core Server (U3)

**Campaign** (operations). Tier B. User gate: U3.

1. MATLAB R2025b is on PATH (`C:\Program Files\MATLAB\R2025b\bin\matlab.exe`,
   verified 2026-10-24). After the user authorizes it, or installs it
   themselves, obtain the Windows release of the MATLAB MCP Core Server from
   `https://github.com/matlab/matlab-mcp-core-server/releases`. Follow its
   README for arguments. Do not invent options.
2. The user registers it in the MCP client that runs Tasks 76-81: `.mcp.json`
   for Claude Code, or the client's own configuration for Codex. Record the
   server path, version and SHA-256 in `research/veal-2026/reports/matlab-server.json`.
3. Smoke check through MCP: `run_matlab_test_file` on the Task 36 library
   tests under `research/lib/matlab/`. All must pass. Record the output
   summary.

Commit: `research(veal): record the MATLAB MCP server`

### Task 76: R2.1, R2.2 and RA.5

**Campaign.** Tier C. Depends: 75.

- Write `matlab/R2_1.m`, `R2_2.m` and `RA_5.m` with their
  `data/inputs/*.json`.
- Cross-check ω against `acceleration_compute` for Earth 320 km, Earth 80 km,
  Moon 50 km and Mars 125 km (R = 3390 km).
- Run the scripts, then `target_evaluate`.

Commit: `research(veal): replicate Chapter 2 and Appendix A.5 in MATLAB`

### Task 77: R4.1 with both area variants and figure traces (U8)

**Campaign.** Tier C. Depends: 76.

- Run both area variants (D-02).
- Crop Figs. 4.2 and 4.3 with `research/tools/pdf_figure.py`, trace them with
  `digitize_curve.m`, then `figure_register`. Ask the user to approve the
  overlays in RESEARCH › Figures before computing MAPE and RMSE.
- Update D-02.

Commit: `research(veal): replicate R4.1`

### Task 78: R4.2 to R4.6

**Campaign.** Tier C. Depends: 77. The R4.2 overlay needs the user's
approval.

Commit: `research(veal): replicate Chapter 4 in MATLAB`

### Task 79: R5.1 to R5.3, steady model

**Campaign.** Tier C. Depends: 75.

- Use `ode45` with the 1e-6 m stop and the gravity-gradient sign of
  Eq. 5.19.
- Trace Fig. 5.6 for the overlay gate, which needs the user's approval.

Commit: `research(veal): replicate the Chapter 5 steady model`

### Task 80: R5.4 to R5.7, transient model

**Campaign.** Tier C. Depends: 79.

- Lax-Wendroff with F_mult 2.5 and cyclic boundaries.
- Trace Fig. 5.14.
- Record the §5.8.1 volume loss.
- LOX and CH4 at Earth 80 km, Moon 50 km and Mars 125 km, with ω from
  `acceleration_compute`.

Commit: `research(veal): replicate Chapter 5 in MATLAB`

### Task 81: RA.6 and RA.7

**Campaign.** Tier C. Depends: 78, 80.

Commit: `research(veal): add appendix targets`

## Phase F5: report, release and review

### Task 82: Replication report and checkpoint D (completes Task 50)

**Campaign.** Tier C. Depends: 74, 81.

1. Run `report_build` (Markdown and HTML) and review the report:
   - every one of the 27 targets has a status;
   - every discrepancy has evidence and a conclusion;
   - Chapter 3 shows both coefficients side by side;
   - the open `review` and overlay gates are listed for a person.
2. Write `planning/agent/validation/checkpoint-D/checks.txt` (targets by
   status, open discrepancies, and the budget used against the budget given).
3. Stop for the user's checkpoint D approval and the D-01 communication
   choice (U8).

Commit: `research(veal): add the replication report`

### Task 83: Release refresh (completes Task 53)

**Product** (validation only). Tier B. Depends: the last product card (60,
or 65 if built). It may run while F3 and F4 continue, but rerun it if any
product file changes later.

1. Run, in this order, logging each run under `build-mcp-gui/p9-final/`:
   - both pinned builds;
   - all unit suites;
   - protocol CTest and its two Python harnesses;
   - the SDK harness;
   - `planning/gui/validation/24-numerical.py`;
   - the CLI smoke;
   - the full regression batch with
     `planning/gui/validation/regressions.ps1 -Build build-mcp-gui -Engine build-native/bin/evolver-engine.exe`,
     every route in `regression-routes.txt`, critical-fill included;
   - `V14-coverage.py`;
   - `packaging/windows/stage.ps1` (no install), with the manifest hashes
     verified and the portable checks.
2. Rewrite `planning/agent/validation/P9/checks.txt` with the current
   results. Keep the old text as a dated "superseded" block below it.
3. Add a dated entry at the top of `planning/gui/STATUS.md` covering
   D-228, D-229, D-230 (if built) and this refresh.

Do not install or publish. A failing route is reported verbatim. Fix rounds
follow the execution contract, in a separate product card.

Commit: `build(package): refresh release checks after finalization`

### Task 84: Independent review (U6)

**Review.** Tier C. Depends: 83.

1. If the user chose `/code-review ultra`, the user launches it on the
   branch. The controller only records the findings it returns.
2. Otherwise, in a fresh session (another model if possible), run the
   reviewer prompt from `mcp-research-prompts.md`:
   - for each product card 55-60 and 64-65, with that card's review package
     (`scripts/sdd/review-package.ps1 -Base <card BASE> -Name finalize-N-review`);
   - for a risk-ranked sample of earlier cards: policy and roots (7, 35),
     the sandbox (8), jobs and runs (18, 19), attach and consent (38-40) and
     critical fill (24).
3. Critical and Important findings go to a fix card each. Record the verdicts
   in `.sdd/mcp-research/progress.md` and replace "independent review pending"
   only where a real independent review passed.

Commit: `docs(mcp): record independent review results` (the evidence file only)
