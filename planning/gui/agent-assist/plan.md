# Live agent assist: chat, highlights, interface control and control help

Approved by the user on 2026-12-06 as D-258. Mockup:
[mockup.html](mockup.html) (published copy: claude.ai artifact "Live Agent
Assist"). Task cards: [tasks.md](tasks.md). Execution prompts:
[prompts.md](prompts.md).

## 1. Goal

A user can talk to the connected agent from inside the Evolver window. The
agent answers by pointing at the real interface: it rings controls, numbers
them, opens callouts, and marks ranges in the Editor. With the user's
consent it also drives the interface where the user can watch each step,
for example adding a vane to the open tank in Design. The same machinery
serves four uses:

1. **Tutorial feedback.** Ask about the current lesson step and get an
   answer tied to the lesson's own targets.
2. **Live code help in the Editor.** Explain a file, a selection, a keyword
   or an engine error; propose edits as an inline diff.
3. **Interface control.** "Create a new vane with [dimensions] in the design
   editor" becomes a plan card, then visible, undoable changes.
4. **Control help.** Every control has a short tooltip and a long help
   entry (what, how, when, inputs, command, related). Users see the long
   entry on hover or F1. The agent reads the same entry before it explains
   or presses a control.

The MCP server instructions and guides are rewritten to match the current
build, and a standing rule records broken tools and features for a later
session.

## 2. Settled decisions (2026-12-06)

| Topic | Decision |
|---|---|
| Chat transport | `chat_wait` long-poll for every MCP client, plus a push notification where the client supports server messages. The GUI never calls a model API itself. |
| Consent level | Three levels: Explain, Ask each change, Edit this session. Default **Ask each change**. Set in Preferences > Automation and from the Agent dock. Persists between sessions in `QSettings` with the other automation preferences. |
| Workspace switching | Allowed while driving an approved plan. In Explain the agent rings the workspace button and offers Go to, as the coach does (D-251). |
| Help card trigger | 0.8 s hover, or F1 on the focused control, or the context menu item "Help on this control". |
| Help text sources | Written by the agent from Brakke's manual (`doc/*.htm`), the source (`src/`, `gui/`) and the Collicott notes (`reference/collicott-guide/`). Every entry lists its sources. |
| Research instruction | The existing line "Read evolver://guide/research for research workflow and provenance. Use explicit sessions and the documented project budget." stays verbatim in the new instructions. |
| Broken tools | Any tool, control or feature found non-functional or unusable is recorded in the fix ledger at once and listed under "Recorded for fixing" in the chat's session summary. |

## 3. Constraints carried over

- The engine is the numerical authority (D-003). The agent quotes numbers
  from `state_get`, `results_get`, `checks_get`, never from captures.
- Every engine command goes through `Shell::dispatch` and appears in History
  (D-031, D-244). Design changes go through the Design `QUndoStack`.
- Protocol v1 is frozen. This work is GUI-side and MCP-side only; no new
  engine state field is required.
- The tutorial player never acts (D-246). The agent cannot press Continue,
  Check answer or any control that completes a step for the learner. This is
  enforced in the tool layer, not by prompt text.
- Attach still needs Automation preferences enabled and the user's consent
  (D-220). Revoke ends chat, clears overlays and cancels any running plan.
- No synthesized OS input. The ghost pointer is a widget painted inside the
  window. Verify routes never move the OS cursor or take focus from other
  applications (memory: no desktop interference).
- Real-window graphics for every GUI route; never an offscreen platform.
- Builds land in `bin/` (CLAUDE.md).

## 4. Architecture

The MCP host runs inside the GUI process (`AutomationHost`), and the
`evolver-mcp` relay forwards stdio to it over a local socket
(`gui/mcp/relay.cpp`). The new assist tools are therefore registered only by
the GUI host; the headless host returns "requires an attached GUI session".

```
User types in Chat tab ──► ChatQueue (gui/assist) ──► chat_wait (long-poll, ≤20 s)
                                                        │
Agent ◄─────────────────────────────────────────────────┘
  │ ui_snapshot / ui_describe / editor_get / editor_outline / tutorial_state
  │ ui_highlight / ui_callout / editor_mark / editor_reveal / ui_clear
  │ chat_reply (markdown, target links, streamed parts)
  │ ui_plan_propose ──► plan card in chat ──► approved | edited | cancelled
  │ ui_act / design_edit / action_run ──► ConsentGate ──► ghost pointer
  │                                          │            + QAction / Design command / Shell::dispatch
  │                                          │            + one undo group "Agent: …", History tag Agent
  │ issue_record ──► FixLedger               └─► refused with reason in Explain
  └ session_summary ──► chat "Session summary" with "Recorded for fixing"
```

### 4.1 Control help catalog

- File: `gui/help/controls.json`, compiled into the resources. Schema:
  `gui/help/controls.schema.json`.
- One entry per control id. Fields: `id`, `object` (object name or action
  id), `workspace`, `title`, `short`, `what`, `how`, `when`, `inputs`
  (name, unit, range, meaning), `command` (engine text or Design op),
  `shortcut`, `effects` (`mesh`, `history`, `design`, `file`, `none`),
  `undo` (`design-stack`, `engine-checkpoint`, `none`), `related`,
  `manual` (file#anchor), `sources` (list of `doc/…#…`, `src/file.c:function`,
  `gui/file.cpp:symbol`, `reference/collicott-guide/file.md#heading`),
  `act` (how `ui_act` operates it: `trigger`, `set`, `toggle`, `select`, or
  absent for read-only controls), `since`.
- The id space merges three existing sources: `ActionSpec` ids
  (`gui/actions.h`), tutorial target ids (`targets()` in
  `gui/tutorial/lesson.cpp`), and the identities recorded by the control
  ledger route (`--verify-control-ledger`). The tutorial catalog keeps its
  own API; it gains a lookup into the help catalog for its explanation text.
- `ActionSpec.summary` and `ParamSpec.help` remain the short texts; the
  catalog adds the long ones. The catalog `short` is its own tooltip text (at most 80 characters) and need not equal `ActionSpec.summary` (Task 3 decision, 2026-12-09).

### 4.2 Agent overlay

- `gui/assist/agentoverlay.{h,cpp}` reuses `Tutorial::Coach` drawing (rings,
  numbered markers, placement from `coachplace`) with `ScrimPolicy::None`,
  the agent palette (violet, distinct from the tutorial teal) and no input
  capture.
- Targets resolve from catalog ids to visible widgets; dynamic ids keep the
  coach's forms (`evolve.inspector:KEY`, `blank:ID`) and add
  `editor.range:FROM-TO` and `design.feature:NAME`. A target that is not
  visible returns where it lives (workspace, dock, tab) so the agent can
  say "in Design > Properties" or, while driving, go there.
- Overlay life: cleared on workspace switch (unless the agent re-highlights),
  on Revoke, on `ui_clear`, and after an optional `after_ms`.

### 4.3 Chat

- Chat tab in the Agent dock (`gui/agentdock.cpp`), beside the existing
  activity list, questions and budget tiles.
- `gui/assist/chatqueue.{h,cpp}`: messages with id, author, text, context
  and consent level. `chat_wait` returns the next unread user message or
  `{"idle":true}` after the wait (max 20 s, as `job_wait`). A server
  notification `notifications/evolver/chat` is sent as a hint for clients
  that listen; `chat_wait` stays the source of truth.
- Context attached to each message: workspace, selection, Editor file and
  range, lesson id and step, the help id of the control the user came from
  (Ask agent buttons), and consent level. The user can drop a chip before
  sending.
- `chat_reply` posts markdown. Links of the form `[label](evolver-target:ID)`
  re-highlight on click; `[label](evolver-line:FILE:LINE)` scrolls the
  Editor. Parts with the same `reply_id` stream into one bubble.
- Transcript per session in the automation data folder; never sent anywhere
  but the attached client.

### 4.4 Consent and driving

- `AutomationPreferences` gains `assistConsent` (`explain`, `ask`, `edit`;
  default `ask`), read and written with the other keys, validated, and
  shown in the consent dialog and Preferences > Automation. The Agent dock's
  segmented control writes the same setting.
- `ConsentGate` (`gui/assist/consentgate.{h,cpp}`) decides each changing
  call: Explain refuses with a reason; Ask requires an approved plan whose
  steps cover the call; Edit allows calls without a plan but still shows
  them.
- `ui_plan_propose` shows a plan card (numbered steps, the resolved command,
  Approve and watch / Edit plan / Cancel). Edit plan returns the user's text
  to the agent.
- `ui_act` operates a control through its catalog `act` binding: it triggers
  the `QAction`, sets a field's value through the widget's own editing path,
  or switches a workspace. Before each operation the ghost pointer
  (`gui/assist/ghostpointer.{h,cpp}`) moves to the control. Interface motion
  Off or Reduced skips the travel.
- Undo: Design operations of one plan run inside one
  `QUndoStack::beginMacro("Agent: …")`. Engine commands are tagged
  `origin = "agent"` in `Shell::dispatch` and grouped in History. Esc or Stop
  cancels; the macro is ended and undone.
- Tutorial guard: while a lesson runs, `ui_act` refuses the step's
  completing target, Continue, Check answer and quiz submits.

### 4.5 Editor help

- `editor_get` (buffer text, path, unsaved flag, selection, caret),
  `editor_outline` (reuses `gui/ide/outlinemodel.h`), `editor_mark`
  (QScintilla indicator with numbered margin tags), `editor_reveal`.
- Explain selection, Explain error (Console `ERROR nnnn` lines map to the
  `kb_error` call site, the datafile line when known, and the manual),
  Explain keyword on hover (keyword lookup in `doc/*.htm`).
- `editor_propose` shows a diff inline with Accept and Reject. Accept is one
  Editor undo step and runs the Editor's Check.

### 4.6 Tutorial feedback

- Ask agent button on the coach card and in the Lesson panel.
- `tutorial_state`: lesson id and title, step id and number, kind, target,
  attempts, last outcome, checkpoints, and quiz prompt and options without
  the correct answers.
- `tutorial_note(kind:"help_used")` marks the step "with help", as Show me
  does (D-251).
- Optional lesson field `agent_hints` (format version 2, additive): an
  author-written hint ladder the agent should prefer.

### 4.7 Fix ledger and session summary

- Standing rule for every agent session and every implementer of this plan:
  a tool, control or feature found non-functional or unusable is recorded,
  not silently worked around. Recording does not mean fixing in the same
  session.
- `gui/assist/fixledger.{h,cpp}` appends entries to a Markdown ledger.
  Default path: `planning/gui/fix-ledger.md` when the GUI runs from a
  repository checkout (the existing dev-build detection), else
  `<automation data folder>/fix-ledger.md`. Preferences > Automation shows
  and can change the path.
- Entry: `FIX-nnn`, date, build, control or tool id, what was tried,
  observed, expected, exact error text, workaround used, status `open`.
  A second report of the same id and symptom appends to the existing entry.
- `issue_record` (agent) and "Report broken" (help card and context menu,
  user) write the same ledger.
- `session_summary` posts a chat bubble titled "Session summary" with what
  was done and a "Recorded for fixing" section listing each entry from this
  session (FIX id, control, one line). It shows "None" when nothing was
  recorded. It is posted automatically on Revoke, `session_close` and End
  chat when the agent did not post one.
- The next session reads open entries first (`issue_list`). A fix closes
  its entry with the commit and validation link. The ui-sweep triage table
  (`planning/gui/validation/ui-sweep/bugs.md`) stays the record for that
  sweep; its open rows are linked from the ledger, not copied.

### 4.8 MCP instructions and guides

- `gui/mcp/mcpserver.cpp` initialize instructions are rewritten (draft in
  section 6). `serverVersion` 0.2.0, `catalogVersion` 1.40.0 (additive tools
  only).
- New guides in `doc/agent/`: `index.md`, `ui-assist.md`, `tutorials.md`,
  `editor.md`, `design.md`; served as `evolver://guide/<name>` through the
  existing `:/agent-guides` resource. `fluid-statics.md` and
  `sketch-operations.md` are updated for Revolve axes and Apply diagnostics
  (D-255, D-256).
- Every `tools.csv` row is audited against current behaviour; new rows for
  the assist toolset and `issue_record`, `issue_list`, `session_summary`.
- Drift test: fails when a registered tool is missing from `tools.csv`, a
  toolset or guide is missing from the instructions, or a guide named in the
  instructions does not exist.
- Update `gui/mcp/AGENTS.md`, `.claude/skills/evolver-mcp-upkeep`,
  `.claude/skills/evolver-research/SKILL.md` (fix-ledger rule) and CLAUDE.md
  (one line pointing to this plan and the ledger rule).

## 5. New MCP tools

| Tool | Toolset | Purpose | Changes state |
|---|---|---|---|
| `chat_wait` | assist | Next user chat message with context and consent level | no |
| `chat_reply` | assist | Post markdown with target links; streamed parts | no |
| `ui_snapshot` | assist | Visible controls of the current workspace: id, label, enabled and reason, value, region | no |
| `ui_describe` | assist | Help entries for catalog ids | no |
| `ui_highlight`, `ui_callout`, `ui_clear` | assist | Agent overlay | overlay only |
| `editor_get`, `editor_outline`, `editor_mark`, `editor_reveal` | assist | Editor buffer, outline, marks | overlay only |
| `editor_propose` | assist | Inline diff with Accept and Reject | after Accept |
| `tutorial_state`, `tutorial_note` | assist | Lesson state; record help used | progress flag only |
| `ui_plan_propose` | assist | Plan card; returns the user's choice | no |
| `ui_act` | assist | Operate a control with the ghost pointer | yes, gated |
| `manual_lookup` | assist | Section of `doc/*.htm` for a keyword or command | no |
| `issue_record`, `issue_list` | core | Fix ledger | ledger only |
| `session_summary` | core | Post the end-of-session summary | no |

## 6. Draft server instructions

```
Surface Evolver 2.70a desktop. Three workspaces: Evolve (engine session),
Design (fluid design document), Editor (datafiles). The engine is the
numerical authority; quote values from state_get, results_get and
checks_get, never from screenshots.
Start: session_open, then read evolver://guide/index.
Live help: loop on chat_wait. Each message carries workspace, selection,
editor range and lesson step. Answer with chat_reply. Point at things with
ui_highlight, ui_callout and editor_mark using ids from ui_snapshot; read
ui_describe before you explain or press a control.
Changing things: check consent in chat_wait (the user sets it in
Preferences > Automation; default ask). "explain" allows no change. "ask"
requires ui_plan_propose and approval. Then use ui_act, design_edit or
action_run so the user sees each step. Never complete a tutorial step or
press Check answer.
Broken things: when a tool, control or feature fails or cannot be used,
call issue_record right away, then continue or stop. Before you finish,
call session_summary; it lists every recorded issue under "Recorded for
fixing".
Read evolver://guide/research for research workflow and provenance. Use
explicit sessions and the documented project budget.
Guides: index, ui-assist, tutorials, editor, design, fluid-statics, physics,
study, critical-fill, topology, moments, jobs, research, matlab-contract.
```

## 7. Phases

| Phase | Content | Tasks | Gate |
|---|---|---|---|
| M1 | Help catalog: schema, loader, seed, lint, content | 1-6 | gui-unit help lint: ribbon 100%, panels and dialogs ≥ 95% |
| M2 | Hover card, F1, Help > Control help | 7-8 | `--verify-control-help` at 100/150/200% |
| M2b | Fix ledger, Report broken, `issue_*` tools | 9-10 | unit tests; ledger appears in session summary (Task 16) |
| M3 | Agent overlay and UI surface tools | 11-12 | `--verify-agent-overlay` |
| M4 | Chat queue, Chat tab, consent setting, session summary | 13-16 | `--verify-agent-chat` |
| M5 | Tutorial feedback | 17 | `--verify-tutorial-coach` unchanged pass count, new tutorial-agent checks |
| M6 | Editor help | 18-19 | `--verify-idenavigation`, `--verify-editor-assist` |
| M7 | Plan cards and driving | 20-22 | `--verify-agent-drive` |
| M8 | MCP instructions, guides, audit, drift test, docs | 23-24 | MCP tests, drift test |
| M9 | Validation, `bin/`, STATUS | 25 | affected routes pass; `bin/` current |

Checkpoints for user approval: after Task 6 (help text, reviewed by area),
after Task 16 (chat usable end to end), after Task 22 (driving).

## 8. Risks

- **Help text volume.** About 700 controls. Content is split across three
  cards by workspace, each with a source list; the lint keeps entries
  complete. Physics statements cite Collicott notes or Brakke's manual,
  never memory.
- **Field editing through widgets.** Some Properties fields commit on focus
  loss or Enter. `ui_act set` uses the field's documented commit path and
  verifies the resulting document value; a mismatch is reported with
  `issue_record` (the mockup's FIX example).
- **Long-poll clients.** A client that never calls `chat_wait` sees nothing.
  The Chat tab shows "Agent is not listening" when no `chat_wait` arrived in
  the last 30 s.
- **Overlay over moving layouts.** Rings re-resolve on layout change, as the
  coach does.
