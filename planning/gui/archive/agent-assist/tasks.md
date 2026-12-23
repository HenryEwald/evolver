# Live agent assist: task cards

Plan: [plan.md](plan.md) (D-258). Mockup: [mockup.html](mockup.html).
Prompts: [prompts.md](prompts.md). Extract one card with:

```powershell
scripts/sdd/task-brief.ps1 -Task N -Plan planning/gui/archive/agent-assist/tasks.md -Workspace .sdd/agent-assist
```

## Global Constraints

- Native Windows Qt 6.8.3 desktop app with MinGW-w64 GCC 13.1.0
  (`build-gui`), engine and CLI with TDM-GCC 10.3 (`build-native-270`).
  Never mix the two caches. Commands: `gui/README.md` "Pinned Windows kit".
- Read `gui/AGENTS.md` and `gui/mcp/AGENTS.md` before editing `gui/`.
  Read only the anchors a card lists. Never read these files whole:
  `gui/shell.cpp`, `gui/ide/editorworkspace.cpp`, `gui/actions.cpp`,
  `gui/fluid/designworkspace.cpp`, `gui/fluid/designpanels.cpp`,
  `gui/main.cpp`, `gui/CMakeLists.txt`, `planning/gui/DECISIONS.md`,
  `doc/*.htm`. Use `rg -n` and read at most 600 lines at a time.
- One card per session, one commit per card. Commit message ends with the
  attribution line in use for the session. Do not commit, stash or revert
  the user's unrelated changes.
- The engine is the numerical authority (D-003). Engine commands go
  through `Shell::dispatch`; Design changes through the Design
  `QUndoStack`. Protocol v1 stays frozen: no engine change in this plan.
- The tutorial player never acts (D-246). No agent path may press
  Continue, Check answer, quiz submit or a step's completing target.
- No synthesized OS input (`QTest::mouseClick` on real windows,
  `SendInput`, `QCursor::setPos`) in product code or routes. The ghost
  pointer is a child widget. Routes run with windows off the desktop and
  never take focus from other applications.
- Real-window graphics for every GUI route; never `-platform offscreen`.
- New `.cpp` files are added to `gui/CMakeLists.txt` by hand (the build
  does not glob); unit tests join `evolver-gui-unit` the same way as
  `tests/test_agentlog.cpp`.
- MCP changes follow `gui/mcp/AGENTS.md` (tool efficiency checklist, add a
  curated tool, upkeep). Each new tool gets a `gui/mcp/tools.csv` row.
- **Fix-ledger rule.** If you find a tool, control or feature that does not
  work or cannot be used, and it is outside this card's scope, append an
  entry to `planning/gui/fix-ledger.md` (format in that file) and list it
  under "Recorded for fixing" in your report. Do not fix it in this card.
- Report at the end of every card: files changed, tests and routes run with
  pass counts, `bin/` files copied (verified with `cmp`) or why not, and
  "Recorded for fixing" (entries or "None").
- Builds land in `bin/`: copy each changed executable (`evolver-gui.exe`,
  `evolver-gui-unit.exe`, `evolver-mcp.exe` when changed) and verify with
  `cmp`.

## Phase M1: control help catalog

### Task 1: Help catalog schema and loader

Tier A. Size: 5 files, about 350 lines.

Read: plan section 4.1; `gui/actions.h` (whole, 140 lines);
`rg -n "struct TargetInfo" -A14 gui/tutorial/lesson.h`.

Create:

- `gui/help/controls.schema.json`: JSON Schema draft 2020-12 for
  `{"format_version":1,"entries":[...]}`. Entry fields exactly as plan 4.1.
  Required: `id`, `object`, `workspace`, `title`, `short`, `what`,
  `sources`. `workspace` is one of `evolve`, `design`, `editor`,
  `research`, `global`. `act` is one of `trigger`, `set`, `toggle`,
  `select`. `additionalProperties: false`.
- `gui/help/controlhelp.h/.cpp`, namespace `Help`:
  ```cpp
  struct Input { QString name, unit, range, meaning; };
  struct Entry { QString id, object, workspace, title, shortText, what, how, when,
                 command, shortcut, undo, manual, act, since;
                 QList<Input> inputs; QStringList effects, related, sources; };
  bool load(const QByteArray &json, QList<Entry> *out, QString *error); // error names entry id and field
  const QList<Entry> &catalog();            // loads :/help/controls.json once
  const Entry *find(const QString &id);
  const Entry *findByObject(const QString &objectOrActionId);
  QJsonObject toJson(const Entry &);        // used by ui_describe
  ```
  Unknown fields, duplicate ids and empty required strings are errors.
- `gui/help/controls.json`: `format_version` 1 with two sample entries
  (`evolve.ribbon.refine`, `evolve.ribbon.run`) written from
  `doc/` and `src/` sources.
- `gui/tests/test_controlhelp.cpp`: load success; each error case; lookups.

Edit: `gui/CMakeLists.txt` (sources to `evolver-gui` and `evolver-gui-unit`,
`qt_add_resources` prefix `/help` for `controls.json`).

Verify: build `evolver-gui-unit`, run `--suite controlhelp` (or the
suite filter the unit binary uses; `rg -n "argv" gui/tests/main*.cpp`).

### Task 2: Seed the catalog from actions, tutorial targets and the control ledger

Tier B. Size: 3 files, about 300 lines.

Read: `rg -n "^//" gui/verify_controlledger.cpp | head -40`;
`rg -n "QList<TargetInfo> list" -A30 gui/tutorial/lesson.cpp`;
`rg -n "const ActionSpec \*find|QList<const ActionSpec \*> all" gui/actions.h gui/actions.cpp`.

Create `scripts/help/seed-controls.py` (Python 3, stdlib only):
inputs are the control ledger CSV written by `--verify-control-ledger DIR`
(run it once on the current `bin/evolver-gui.exe`), a JSON dump of actions
and tutorial targets, and the existing `gui/help/controls.json`. Output:
the catalog with one entry per identity, existing entries kept verbatim,
new entries with `title`, `short` (from `ActionSpec.summary` or the
visible label), `object`, `workspace`, `command`
(`ActionSpec.commandTemplate` or `letter`), `shortcut`, `manual`
(`manualFile#manualAnchor`), empty `what` and `sources` marked
`"TODO"`.

Add a GUI option `--dump-help-seed FILE` (in `gui/main.cpp`, beside the
other dump options; `rg -n "dump-" gui/main.cpp`) that writes the actions
and tutorial targets JSON. It opens no window.

Verify: the seeded file loads in Task 1's loader with `TODO` allowed by a
`--allow-todo` flag of the lint (Task 3). Commit the seeded catalog.

### Task 3: Help lint test and coverage page

Tier A. Size: 3 files, about 250 lines.

Create `gui/tests/test_controlhelp_lint.cpp`:
- every `ActionSpec` id and every tutorial target id has an entry;
- `related` ids exist; `manual` file exists under `doc/` and the anchor
  exists in it (search `name="anchor"` or `id="anchor"`);
- `sources` paths exist (strip `#…` and `:symbol`);
- no `TODO` in `what`, `how`, `sources` for entries whose workspace is
  listed in `gui/help/complete-workspaces.txt` (starts empty; Tasks 4-6 add
  their workspace when done);
- `short` ≤ 80 characters for entries in a complete workspace. Decision
  (2026-12-09, user): the rule that `short` equals `ActionSpec.summary` is
  dropped; `short` is its own tooltip text, because 227 of 521 summaries
  are longer than 80 characters. A long `short` counts as incomplete.

Add Help > Control help (a dialog in `gui/help/coveragedialog.cpp`): per
workspace, entries complete / total, and a list of incomplete ids.

Verify: unit suite passes with the empty completeness list.

### Task 4: Help text: Evolve workspace

Tier C. Size: `gui/help/controls.json` entries for workspace `evolve` and
`global`, plus `complete-workspaces.txt`.

Sources, in order of authority: Brakke's manual (`doc/*.htm`; find a
command with `rg -n "name=\"refine\"" doc/`), the source (`src/command.c`
single-letter commands, `src/iterate.c`, `src/hessian*.c`, the action's
`commandTemplate` in `gui/actions.cpp`), then for physics meaning the
Collicott notes (`reference/collicott-guide/README.md` index). Every
entry lists what it used in `sources`. Do not state a behaviour that no
source shows; if a control's behaviour contradicts its manual text or the
control fails, record it in the fix ledger.

Write `what` (1-2 sentences), `how` (what the GUI sends and what the
engine does), `when`, `inputs` with units and ranges, `related`,
`effects`, `undo`. Plain language, short sentences, no marketing.

Verify: lint with `evolve` and `global` in the completeness list. Stop for
user review of a 20-entry sample (checkpoint shared with Tasks 5-6).

Done (2026-12-09): ledger-only entries the seed had put in `global` (an
objectName seen in several workspaces) moved to the workspace that owns
them, by name: 461 to `evolve` (Evolve panels, viewport, Files and
Checkpoints, console, engine menu actions), 221 to `design`, 83 to
`editor`, 20 to `research`; their ids changed from `global.<name>` to
`<workspace>.<name>` (the seed script matches by object, so a re-seed adds
nothing). All 858 `evolve` entries have text and `evolve` is in
`complete-workspaces.txt`. The 89 entries left in `global` (agent dock and
chip, tutorial player, workspace bar, theme, search, app menus) move to
Task 6 with the dialogs, so `global` joins the completeness list there.

### Task 5: Help text: Design workspace

Tier C. As Task 4 for workspace `design` (ribbon, sketch tools, feature
kinds including Plate, Rod, Ring, Tank, Revolve with Global X/Y/Z axes,
Properties fields, Study, Results, Checks, Critical fill, Regime map).
Sources: `gui/fluid/*.h` comments, `doc/agent/fluid-statics.md`,
`doc/agent/sketch-operations.md`, `gui/mcp/hosttools.cpp` guide strings,
Collicott chapters 4-5, 10-19 for wetting, Bond number, tanks and PMDs.

Done (2026-12-09): all 348 `design` entries have text and `design` is in
`complete-workspaces.txt`. The main source is `gui/user-guide.html` (Design
sections), checked against `gui/fluid/designpanel.cpp` `runDesignAction`,
`gui/fluid/designcommandmodel.cpp` (dialog fields and defaults),
`gui/fluid/sketchinfer.cpp` (constraint references) and
`gui/fluid/sketchpalette.cpp`. Manual links that pointed at
`datafile.htm#vertices section` now point at the matching user-guide
section. The `design` workspace also holds the RESEARCH tab actions, the
Agent dock action, the Stability and Convergence actions and
`viewport.section`, because they sit on the Design ribbon. FIX-013 records
that `design.sketch_constraint` does nothing.

### Task 6: Help text: Editor, Research, Agent dock, dialogs

Tier C. As Task 4 for `editor`, `research`, `global` (moved here from
Task 4: agent dock, tutorial player, workspace bar, app menus) and remaining
dialog controls.
Editor sources: `gui/ide/*.h`, `doc/datafile.htm`-family pages. Agent dock
and consent: `gui/agentdock.cpp`, `gui/consentdialog.cpp`, D-220.

Checkpoint: user reviews samples of Tasks 4-6 before Task 7.

Done (2026-12-09): all 88 `editor`, 20 `research` and 89 `global` entries
have text, and the three workspaces are in `complete-workspaces.txt`. Main
sources: `gui/user-guide.html` (editor, program, workspaces, console,
appearance, agent-dock, automation, connect-agent, research-workspace,
tutorials), checked against `gui/ide/editorworkspace.cpp` (`ribbonAction`,
`buildSide`, `buildCentre`, `buildRight`, `activate`, `replaceInProject`),
`gui/ide/findbar.cpp`, `gui/ide/searchpanel.cpp`, `gui/ide/problemspanel.cpp`,
`gui/ide/renamepreview.cpp`, `gui/agentdock.cpp`, `gui/researchpanel.cpp`,
`gui/shell.cpp`, `gui/session.cpp` and `gui/tutorial/*.cpp`. The RESEARCH
ribbon buttons reuse the text of the `research.*` actions. FIX-014 records
that the Editor ribbon's Symbol, Element, Hints and Settings buttons stay
disabled; their entries say so and name the keyboard equivalent.

## Phase M2: hover card and F1

### Task 7: Help card widget and triggers

Tier B. Size: 4 files, about 380 lines.

Read: `rg -n "class MotionStyle|enum class Motion" gui/motionstyle.h`;
`rg -n "setRole|static void" gui/theme.h`.

Create `gui/help/helpcard.{h,cpp}`: a frameless child of the top-level
window, sections as the mockup's hover scenario, footer buttons Open
manual, Copy command, Report broken, Ask agent (signals
`askAgent(QString id)`, `reportBroken(QString id)`).
Create `gui/help/helpfilter.{h,cpp}`: an application event filter that
shows the short tooltip (existing behaviour), opens the card after 800 ms
of hover on a widget whose object name or action id has an entry, on F1
for the focused widget, and from a context-menu item "Help on this
control" added where context menus are built (`rg -n "addAction" gui/contextmenus.cpp | head`).
Placement never covers the control; follows Interface motion; scales at
150% and 200%.

Install the filter in `Shell` construction (`rg -n "installEventFilter" gui/shell.cpp`).

### Task 8: Route `--verify-control-help`

Tier B. Size: 2 files, about 300 lines.

Create `gui/verify_controlhelp.cpp`, register in `gui/main.cpp` like
`--verify-tutorial-coach`. Checks: card opens on synthetic `QEvent::Enter`
plus timer (no OS cursor), on F1 via `QKeyEvent` posted to the widget, via
the context menu action; contents match the catalog; no overlap with the
control at 100/150/200%; Copy command puts the command on the clipboard;
Ask agent emits with the id. Writes `checks.txt` and captures.

Add the route to `planning/gui/validation/regression-routes.txt`.

## Phase M2b: fix ledger

### Task 9: Fix ledger file and class

Tier A. Size: 4 files, about 280 lines.

Create `planning/gui/fix-ledger.md` header (already seeded by D-258; keep
its format). Create `gui/assist/fixledger.{h,cpp}`:
```cpp
struct FixEntry { QString id, date, build, target, kind /*broken|unusable|wrong-doc*/, tried,
                  observed, expected, errorText, workaround, status /*open|fixed*/, session; };
class FixLedger { public:
  explicit FixLedger(QString path);
  QString record(FixEntry e, QString *error);   // returns FIX-nnn; same target+observed appends
  QList<FixEntry> open() const;
  QList<FixEntry> forSession(const QString &session) const; };
QString defaultFixLedgerPath(); // repo checkout: <root>/planning/gui/fix-ledger.md, else data folder
```
Repo checkout detection: walk up from `QCoreApplication::applicationDirPath()`
until a folder holds `planning/gui/DECISIONS.md`; stop at the drive root.
Writes are atomic (`QSaveFile`).

Unit test `gui/tests/test_fixledger.cpp`: numbering, append on duplicate,
round trip, session filter.

### Task 10: `issue_record`, `issue_list` and Report broken

Tier B. Size: 4 files, about 250 lines.

Create `gui/mcp/tools_issues.{h,cpp}` registering `issue_record` (fields of
`FixEntry` minus id, date, build, session, status; all strings ≤ 2000
characters) and `issue_list` (`status` filter). Register in
`registerHostTools` (`gui/mcp/hosttools.cpp:42`) for both hosts. Rows in
`tools.csv` (toolset core). Wire the help card's Report broken to a small
dialog (`gui/assist/reportdialog.cpp`) that writes the same ledger.
Preferences > Automation shows the ledger path with Change.

## Phase M3: agent overlay and UI surface tools

### Task 11: Agent overlay

Tier B. Size: 3 files, about 350 lines.

Read: `gui/tutorial/coach.h` (whole); `rg -n "resolve|findTarget" gui/tutorial/placement.h gui/tutorial/coachplace.h`.

Create `gui/assist/agentoverlay.{h,cpp}`: owns a `Tutorial::Coach` per top
window with `ScrimPolicy::None`, the agent accent (`Theme` token
`agentAccent`, add it in `gui/theme.cpp` for light and dark), numbered
rings, callout notes, no input capture. API:
```cpp
struct Resolved { QPointer<QWidget> widget; QRect rect; QString where; bool visible; };
Resolved resolve(const QString &id);  // catalog id, evolve.inspector:KEY, editor.range:A-B, design.feature:NAME
void highlight(const QStringList &ids, const QMap<QString,int> &numbers);
void callout(const QString &id, const QString &title, const QString &text, const QString &placement);
void clear(int afterMs = 0);
```
Clears on workspace switch, Revoke and `clear`. A lesson's coach and the
agent overlay can show together; the agent overlay draws above.

### Task 12: `ui_snapshot`, `ui_describe`, `ui_highlight`, `ui_callout`, `ui_clear`, `manual_lookup`

Tier B. Size: 4 files, about 380 lines.

Create `gui/mcp/tools_assist.{h,cpp}` with `registerAssistTools(ToolRegistry&, AssistHost*)`;
`AssistHost` is an interface in `gui/mcp/assisthost.h` implemented by the
GUI (`gui/assist/assisthostimpl.cpp`) and absent in the headless host,
where each tool returns `{"error":"requires an attached GUI session"}`.
`ui_snapshot` returns at most 200 visible controls (`id`, `label`,
`enabled`, `disabled_reason`, `value`, `region` as one of nine screen
regions) for the current workspace. `manual_lookup` returns at most 4000
characters of the matching `doc/*.htm` section as text.

Route `--verify-agent-overlay` (`gui/verify_agentoverlay.cpp`) calls the
tools through an in-process `McpServer` and checks rings, numbers and
resolution of hidden targets.

## Phase M4: chat

### Task 13: Chat queue and `chat_wait`, `chat_reply`

Tier A. Size: 4 files, about 350 lines.

Create `gui/assist/chatqueue.{h,cpp}`:
```cpp
struct ChatContext { QString workspace, selection, editorFile, lesson, step, fromControl, consent;
                     int editorFrom=-1, editorTo=-1; };
struct ChatMessage { QString id, author /*user|agent|system*/, text, replyId; ChatContext context; QDateTime time; };
class ChatQueue : public QObject { Q_OBJECT public:
  QString postUser(QString text, ChatContext);
  std::optional<ChatMessage> takeNextUser();
  void postAgent(QString text, QString replyId, bool final);
  bool agentListening() const;   // a chat_wait in the last 30 s
signals: void messageAdded(ChatMessage); void agentPartUpdated(QString replyId); };
```
Tools `chat_wait` (`wait_s` 0-20, default 15) and `chat_reply` (`text` ≤
16000, `reply_id`, `final`). Send `notifications/evolver/chat` on each
user message. Unit test with a fake transport.

### Task 14: Chat tab in the Agent dock

Tier B. Size: 3 files, about 380 lines.

Read: `gui/agentdock.cpp` (whole, 132 lines).

Add a tab bar (Chat, Activity, Questions, Budget) moving the existing
widgets into the last three tabs. Chat: `QTextBrowser` bubbles rendered
from markdown, `evolver-target:` and `evolver-line:` links handled by the
overlay and Editor, context chips with remove buttons, the input box
(Enter sends, Shift+Enter newline), "Agent is not listening" banner, End
chat button. Transcript to `<automation data>/chat/<session>.jsonl`.
Object names for every control, and catalog entries (Task 6 format).

### Task 15: Consent level setting

Tier A. Size: 4 files, about 200 lines.

Edit `gui/automationpreferences.{h,cpp}`: `QString assistConsent="ask";`
read and written as key `assistConsent`, validated to
`explain|ask|edit`. Edit `gui/consentdialog.cpp`: a combo "Agent may"
with "Only explain", "Ask before each change" (default), "Change things
this session". The Agent dock segmented control writes the same
preference through `writeAutomationPreferences`. Extend
`gui/tests/test_automationpreferences.cpp` and `--verify-automation` so
the value persists across a restart in the isolated store.

Create `gui/assist/consentgate.{h,cpp}`:
`Decision check(const QString &tool, const QJsonObject &args, const QString &planId)`
returning allowed / refused with reason.

### Task 16: Session summary and route `--verify-agent-chat`

Tier B. Size: 4 files, about 350 lines.

Tool `session_summary` (`done` list of strings ≤ 40, optional `notes`).
The GUI renders "Session summary" with a "Recorded for fixing" section
built from `FixLedger::forSession` (FIX id, target, observed, one line
each) or "None". Posted automatically on Revoke, `session_close` and End
chat when the agent posted none.

Route `gui/verify_agentchat.cpp`: a scripted fake client over the relay
(`gui/mcp/relay.cpp`) sends `chat_wait`, replies with target links,
records one issue, ends the session; checks the bubbles, the link
highlight, the summary's "Recorded for fixing" entry and the ledger file
(written to the route's temp folder, never the repo ledger).

Checkpoint: user tries chat end to end.

## Phase M5: tutorial feedback

### Task 17: `tutorial_state`, `tutorial_note`, Ask agent, `agent_hints`

Tier B. Size: 5 files, about 380 lines.

Read: `rg -n "class Session|currentStep|withHelp" gui/tutorial/session.h gui/tutorial/player.h`;
`rg -n "Show me" gui/tutorial/card.cpp`.

Add Ask agent to the coach card and the Lesson panel; it opens the Chat
tab with lesson and step chips. `tutorial_state` returns the fields of
plan 4.6 with quiz answers removed. `tutorial_note(kind:"help_used")`
sets the same flag Show me sets. Add optional `agent_hints` (array of
strings) to step schema version 2 in `gui/tutorials/tutorial.schema.json`
and the loader; document in `gui/tutorials/README.md`. The `ui_act` guard
for lesson targets is tested here with a stub `ui_act` call path.

Verify: `--verify-tutorial-coach` keeps its pass count; add checks for
Ask agent and the guard.

## Phase M6: Editor help

### Task 18: `editor_get`, `editor_outline`, `editor_mark`, `editor_reveal`

Tier B. Size: 4 files, about 350 lines.

Read: `gui/ide/outlinemodel.h`; `rg -n "SCI_INDIC|indicator" gui/ide/*.cpp | head`;
`rg -n "class EditorWorkspace" -A40 gui/ide/editorworkspace.h`.

Implement in `gui/assist/editorassist.{h,cpp}` through public
`EditorWorkspace` accessors (add the smallest needed:
`currentText()`, `currentPath()`, `selectionRange()`, `markRanges()`,
`clearAgentMarks()`, `revealLine()`). Agent marks use their own
indicator number and a margin tag with the label.

### Task 19: Explain selection, Explain error, keyword hover, `editor_propose`

Tier C. Size: 5 files, about 400 lines.

Context-menu items Explain selection, Explain error (on Console lines
matching `ERROR (\d+)`), Find where used; each posts a chat message with
the right context. Keyword hover shows the manual's first paragraph for
datafile and command keywords (`lexyy.c` keyword tables are the list; read
them with `rg -n "datafile_keywords\[\]" -A5 src/lexyy.c`). `editor_propose`
(`path`, `from`, `to`, `replacement`, `reason`) shows an inline diff with
Accept and Reject; Accept is one undo step and runs Check. Route
`--verify-editor-assist`.

## Phase M7: plan cards and driving

### Task 20: `ui_plan_propose` and plan cards

Tier B. Size: 3 files, about 300 lines.

Plan card in the Chat tab: title, numbered steps, the resolved command as
code, buttons Approve and watch, Edit plan, Cancel. The tool returns
`{"choice":"approved"|"edited"|"cancelled","text":…,"plan_id":…}` and
waits up to 20 s, then returns `{"pending":true,"plan_id"}` for
re-polling with `plan_id`. Approved plans are stored in `ConsentGate`.

### Task 21: `ui_act` and the ghost pointer

Tier C. Size: 5 files, about 400 lines.

`gui/assist/ghostpointer.{h,cpp}`: child widget, arrow plus "Agent" label,
travels 700 ms (motion Full), instant (Reduced/Off). `ui_act`
(`target`, `action` = `trigger|set|toggle|select|go_to_workspace`,
`value`, `plan_id`): checks `ConsentGate`, the tutorial guard and the
catalog `act` binding; moves the pointer; operates through `QAction::trigger`,
the field's own commit path (`setValue` then `editingFinished` for spin
boxes, `setText` then `returnPressed` for line edits, `setCurrentIndex`
for combos), or the workspace switch. Reads the resulting value back; a
mismatch returns an error and the agent must `issue_record` it.
Design operations of one plan run inside one
`QUndoStack::beginMacro("Agent: <plan title>")`; engine commands go
through `Shell::dispatch(command, "agent")`. Esc and Stop end and undo
the macro.

### Task 22: Route `--verify-agent-drive`

Tier B. Size: 2 files, about 350 lines.

Fake client: Design template with a tank, plan "Add Vane 3" (Plate, Wall,
40 × 2 × 38 mm, 90°), approve, drive, check the document, one undo step,
Checks run; Editor: `editor_propose` accepted; Evolve: approved `g 10`
appears in History tagged Agent; Explain level refuses with reason; Esc
mid-plan rolls back. No OS cursor movement (assert `QCursor::pos()`
unchanged).

Checkpoint: user tries driving.

## Phase M8: MCP instructions and guides

### Task 23: Instructions, versions and guides

Tier B. Size: 7 files, about 400 lines (mostly Markdown).

Edit `gui/mcp/mcpserver.cpp:50` to the instructions in plan section 6
(keep the research sentence verbatim). `gui/mcp/version.cpp`: server
0.2.0, catalog 1.40.0. Create `doc/agent/index.md`, `ui-assist.md`,
`tutorials.md`, `editor.md`, `design.md`; add them and
`sketch-operations.md` to the markdown guide list in
`gui/mcp/hosttools.cpp` (`rg -n "\"research\",\"fluid-statics\"" gui/mcp/hosttools.cpp`)
and to the `agent-guides` resource in `gui/CMakeLists.txt`. Update
`fluid-statics.md` and `sketch-operations.md` for D-255 and D-256.

### Task 24: Tool audit, drift test, docs and skills

Tier C. Size: 6 files.

Audit every `gui/mcp/tools.csv` row and tool description against the
current handler; fix text only (behaviour bugs go to the fix ledger).
Create `gui/tests/test_mcpdrift.cpp`: registered tools equal `tools.csv`
names; every toolset and every guide named in the instructions exists.
Update `gui/mcp/AGENTS.md` (upkeep section: assist toolset, ledger rule),
`.claude/skills/evolver-mcp-upkeep`, `.claude/skills/evolver-research/SKILL.md`
(ledger rule and session summary), and add one line to `CLAUDE.md` under
"Automation and MCP" pointing to `planning/gui/fix-ledger.md`.

## Phase M9: validation and release

### Task 25: Validation, `bin/` and STATUS

Tier B.

Run on the Windows kit: `evolver-gui-unit` all suites; routes
`--verify-control-help`, `--verify-agent-overlay`, `--verify-agent-chat`,
`--verify-editor-assist`, `--verify-agent-drive`, `--verify-tutorial-coach`,
`--verify-automation`, `--verify-agent-attach`, `--verify-mcp-attach`,
`--verify-idenavigation`, `--verify-visual-styles`, `--verify-motion`
through `planning/gui/validation/regressions.ps1 -Routes`; MCP protocol
tests (`gui/protocol/test_real_engine.py`). Evidence to
`planning/gui/validation/agent-assist/checks.txt`. Copy changed
executables to `bin/` and verify with `cmp`. Add a STATUS.md entry and
close D-258's "Not yet built" line. List every open fix-ledger entry
created during this plan in the report.
