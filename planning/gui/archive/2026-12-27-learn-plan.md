# Learn: implementation plan

Status: done, 2026-12-30 (D-297). Tasks 1 to 69 are finished; Task 70, the full regression and the package, is the last check and is tracked in [STATUS](../STATUS.md). Stage 6 (class tools) has no cards. The mockup is approved ([design note](2026-12-27-learn-design.md), [mockup](learn-mockups/learn-mockup.html)). Run the cards with the [prompts file](2026-12-27-learn-prompts.md).

Learn replaces the flat Help > Tutorials menu with one window where a user picks a tool, a problem, a topic or a symptom. It adds a maker for new tutorials, gives an attached agent access to the content on request, and grows the catalog from 9 lessons and one tour to 67 tutorials. The player, coach card, ring and dimmed window stay.

## Before Task 1

- The uncommitted SE-FIT tutorial (`gui/tutorials/se-fit/`, `gui/verify_tutorialsefit.cpp` and the edits to 23 tracked files that go with it) must be committed on `main`. Learn splits those files, so it cannot start from a branch without them.
- Work on branch `claude/learn` in the worktree `../evolver-learn`. The engine overhaul has its own branch, and Learn changes no file in `src/`.

## Findings that drive the plan

Read from the code on 2026-12-27. Line numbers move, so search for the quoted name.

| # | Finding | Where |
|---|---|---|
| F1 | The menu is five hand-written blocks, one per lesson group. A new lesson needs a C++ edit, a CMake edit and a catalog entry. | `gui/tutorial/tutorialshell.cpp:184-226`, `gui/CMakeLists.txt:317` |
| F2 | Action search finds tutorials by walking that menu, and the start card triggers `tutorialOpen.evolve-first-run`. | `gui/actionform.cpp:525-540`, `gui/workflow.cpp:842` |
| F3 | A lesson can point at 37 named targets. The help catalog has 1,668 controls, and the agent overlay already resolves any of them and says where a hidden one lives. | `gui/tutorial/lesson.cpp:37`, `gui/assist/agentoverlay.cpp` (`findControl`, `whereOf`, `resolve`) |
| F4 | `target.activated` completes a step for a button or menu action only. Nothing completes a step when the user changes a list, tick box or number outside Design. | `gui/tutorial/lesson.cpp` `events()` |
| F5 | The content version is a hash of the lesson file, so any edit to a lesson restarts a half-finished run of it. A finished record is kept under the lesson id. | `gui/tutorial/session.cpp` `resumeIndex` |
| F6 | Start always opens the lesson's practice copy. There is no way to run a lesson on the open model. | `gui/tutorial/player.cpp:556` `start` |
| F7 | Checkpoints are refused unless the engine is ready with a model, and finish later than the call returns. A checkpoint is not Undo (D-010). | `gui/checkpoints.cpp:402` `beginCheckpoint` |
| F8 | The SE-FIT route takes 429 s, of which one study family takes 237 s. | `gui/verify_tutorialsefit.cpp` |
| F9 | Each lesson has a hand-written route in C++. That does not scale to 67. `Assist::uiAct` already operates any catalogued control through its own path. | `gui/assist/agentdrive.h` |
| F10 | No zip library is linked. | `gui/CMakeLists.txt` |
| F11 | A datafile can run programs (`system`, `exec` and pipes are commands), so a shared tutorial is not passive data. | `src/lexyy.c:1112,1258` |
| F12 | The settings window is the precedent for a central window: created on first use, with search, links and a gear entry. | `gui/shell.cpp` `showSettingsWindow`, `gui/settings/` |

## Goals

1. One window offers every tutorial by tool, problem, topic and symptom, with search and level filters.
2. Every catalogued control has a quick guide without anyone writing it.
3. Adding a tutorial needs a lesson file and one line in a file list, no C++.
4. A user can make, test, save and share a tutorial with every feature the bundled ones use, without editing JSON.
5. An agent finds and reads tutorial content only when asked, and can offer one it made. The learner starts it and does every step.
6. Tool tutorials and fix guides can run on the user's open work, with a stated way back.

## Non-goals

- No change to protocol v1, to the engine or to `src/`.
- No change to how the coach card, ring, scrim or step checks look or work, beyond the additions listed here.
- No online library, account or upload. Sharing is a file.
- Class tools (assign a topic, export results) are stage 6 and have no cards here.

## Design

### Files

New code lives in `gui/learn/`, namespace `Learn`. Pure logic (no widget) is also built into `evolver-gui-unit`.

| File | Holds | Pure |
|---|---|---|
| `learn/index.{h,cpp}` | Entries, topics, groups, built from lesson files | yes |
| `learn/search.{h,cpp}` | Ranking over tutorials, controls and manual | yes |
| `learn/progress.{h,cpp}` | Finished tutorials and known skills | yes |
| `learn/quickguide.{h,cpp}` | A guide from a help catalog entry | yes |
| `learn/levelbadge.{h,cpp}` | The bars-and-word badge | |
| `learn/learnwindow.{h,cpp}`, `learn/learnpages.cpp`, `learn/learncard.{h,cpp}`, `learn/learndetail.{h,cpp}` | The window | |
| `learn/learnshell.cpp` | Shell side: button, menu, links, start | |
| `learn/draft.{h,cpp}`, `learn/package.{h,cpp}`, `learn/library.{h,cpp}` | Maker document, `.evtutorial` file, user folder | yes |
| `learn/maker*.{h,cpp}`, `learn/picker.{h,cpp}`, `learn/recorder.{h,cpp}` | The maker | |

### Lesson format, version 3

All fields are optional, so version 1 and 2 files load unchanged. A file that uses one of them must say `"format_version": 3`.

| Field | On | Value |
|---|---|---|
| `category` | lesson | `tool`, `problem` or `fix` |
| `group` | lesson | Section heading on its page, such as `Hessian and stability` |
| `icon` | lesson | A `Theme::icon` name |
| `level` | lesson | `basic`, `intermediate`, `advanced` |
| `minutes` | lesson | Whole number, 1 to 120 |
| `skills` | lesson | Skill ids taught, each defined in `topics.json` |
| `tools` | lesson | Help catalog ids it teaches. The help card uses these to find it |
| `problems` | lesson | Problem tutorial ids it prepares for |
| `prerequisites` | lesson | Lesson ids |
| `runs_on` | lesson | List of `practice` and `own`; default `["practice"]` |
| `offer_on` | fix lesson | List of `{"source": "engine-error" \| "load-error" \| "editor-problem" \| "design-check", "match": REGEX}` |
| `skill` | step | The skill that completing this step shows |
| `skip_if` | step or group | Skill ids. If the user knows all of them, the player offers to skip |
| `target` | step, stop, annotation | Also `control:<help catalog id>` |
| `complete` | step | Also `target.changed` |

Text fields accept `{value:EXPRESSION}` and `{value:EXPRESSION|DIGITS}`, using the expression grammar of `try` criteria. The player shows the published value, or "not available" when the engine has published none. A lesson never states a computed number as fixed text unless it comes from a formula or a cited source.

### Index

`gui/tutorials/topics.json` lists the eight topics (id, title, summary, ordered lesson ids), the groups in page order and the skills (id, "You can ..." text). Everything else about a tutorial comes from its own file. The index is built once at first use, from `:/tutorials` and the user's library folder. A lesson that does not load is left out and logged; the unit suite fails on a bundled one.

`gui/tutorials/files.cmake` holds the resource list, so a content card touches no build logic.

### Playing on your own work

| Workspace | Before start | Way back |
|---|---|---|
| Evolve | Checkpoint "Before tutorial: TITLE". Start waits for it to be written and validated. Refused with the reason if it cannot be saved | "Put my model back" on the last card and on exit restores that checkpoint, after a confirmation |
| Design | The undo position is remembered | "Undo the tutorial's changes" moves the undo stack back to that position |
| Editor | Practice copy only | Not needed |

A lesson may offer `own` only if every step works on any model. Problem tutorials always use their own model.

### Targets that are not on screen

The player first raises what holds the control: workspace, dock, tab, scroll position. If the control exists only while a dialog or form is open, the card shows "How to reach it" with the catalog's own `how` text, and rings the control once it appears.

### Shared file

`NAME.evtutorial` is JSON: `{"format": "evtutorial", "version": 1, "lesson": {...}, "files": [{"path", "size", "sha256", "data"}]}` with base64 data. Limits: 50 MB in total, 200 files, relative paths with no `..`, drive letter or reserved Windows name, and only the types `.fe .dmp .evfd .stl .step .stp .iges .igs .csv .png .cmd`. Nothing is written until every check passes. The import sheet names each datafile or script that contains `system`, `exec` or a pipe, and asks before importing it.

### Agent

The server instructions gain one sentence: Learn exists, and `learn_search` finds tutorials and control help. No content is loaded up front.

| Name | Does | Effect class |
|---|---|---|
| `evolver://learn/index` | One line per tutorial: id, title, level, minutes, summary | resource |
| `evolver://learn/{id}` | One lesson, without quiz answers and solutions of a lesson that is running | resource |
| `learn_search` | Best matches from tutorials, control help and the manual, 8 at most | Inspect |
| `lesson_draft` | Runs the maker's checks on a lesson and returns the problems | Inspect |
| `lesson_offer` | Shows a checked lesson as a card in the Agent dock. Only the user can start or save it | Propose |

### Checking lessons in the real window

A walk file `gui/tests/data/learn-walks/<id>.json` lists what a learner does on each step. One route per batch plays each lesson in the real window: it checks that the target is visible, that Check fails before the work is done, does the work through `Assist::uiAct` or the console, and checks that the step completes for the right reason. Walk files are test data and do not ship.

## Interaction table

| Situation | What the user sees |
|---|---|
| Learn button in the top bar, Help > Learn, or Ctrl+Alt+G | Learn window opens at the last page; Home the first time |
| Home | Continue (if a tutorial is unfinished), Start here, four ways in, suggested next |
| Click a card | Detail pane: what you will do, level, minutes, Before this, Work on, Start |
| A prerequisite is not finished | Listed with its own link. Start still works |
| Start on a practice copy | Learn hides, the workspace opens, the coach card appears. Today's unsaved-work prompt is unchanged |
| Start on my model | Card reads "Saving a checkpoint", then step 1. If refused, the reason and "Use a practice copy" |
| Step whose skill is known | "You already know this" with Skip and Do it anyway |
| Last card | What you did, skills gained, next tutorial, Back to Learn, and the way back if it ran on your work |
| Search | Tutorials first, then quick guides for controls, then manual pages. No result offers Ask agent |
| Help card on a control | Adds "Quick guide" and up to three matching tutorials |
| Error with a matching fix guide | The error notice gains "Fix guide". Nothing opens by itself |
| Pick on screen in the maker | Controls outline under the pointer. A click picks and does not press. Esc cancels |
| Record in the maker | Each dispatched action or committed value becomes a step to edit. Typing and mouse movement are not recorded |
| Agent offers a tutorial | A card in the chat with Start and Save. It is gone after the session unless saved |

## Large files, never read whole

Use `rg` for the anchor and read at most 150 lines around it: `gui/tutorial/player.cpp`, `gui/shell.cpp`, `gui/shell.h`, `gui/checkpoints.cpp`, `gui/actions.cpp`, `gui/actionform.cpp`, `gui/verify_tutorialcoach.cpp`, `gui/verify_settings.cpp`, `gui/settings/settingswindow.cpp`, `gui/assist/agentdrive.cpp`, `gui/help/controls.json`, `gui/user-guide.html`, `gui/README.md`, `gui/tutorials/README.md`, `planning/gui/DECISIONS.md`, `planning/gui/fix-ledger.md`.

## Global Constraints

These apply to every task. The task-brief script appends this section to each brief.

- Read `gui/AGENTS.md` first, then only the anchors the card lists. Large files are named in the plan; never read them whole.
- Every engine command goes through `Shell::dispatch`. Every Design edit goes through `Shell::applyDesignEdit`. No second parser or input path. No file in `src/` or `gui/protocol/` changes.
- The player and the maker never do a learner's step, and an agent never completes a step or presses Check answer.
- Settings use `appSettings()` only. Test runs never read or write the user's settings, tutorials folder or checkpoints.
- Colours come from `Theme::tokens(Theme::current())`, icons from `Theme::icon` or `Theme::themed`, motion from `gui/motion.h`. Text and level colours need 4.5:1 contrast in both themes, checked in the `themeContrast` unit suite. Colour is never the only cue.
- Existing object names, step ids and lesson ids stay as they are, except the SE-FIT ones that Tasks 25 to 27 remove. New object names are exactly those in the card.
- Version 1 and 2 lessons load and play exactly as before.
- Qt 6.8.3, C++17, match the style of the file you edit. No new third-party dependency. New `.cpp` files go in `gui/CMakeLists.txt`; pure logic also goes in `evolver-gui-unit` with a suite.
- A control you add gets an entry in `gui/help/controls.json`. Run the unit suites whose name starts with `controlHelp`.
- User-facing text is plain, short and says what happens. No text names SE-FIT.
- Per card, build `evolver-gui` and `evolver-gui-unit` with the pinned Windows kit, run the suites and routes the card names, copy changed executables to `bin/` and verify each with `cmp`. Send long output to a log and show errors and the last 40 lines.
- Routes run off the desktop with `planning/gui/validation/regressions.ps1 -Routes NAME`. Never use an offscreen platform, never move the cursor, never take the screen.
- Something broken outside the card goes in `planning/gui/fix-ledger.md`, not in the card's commit scope.
- About five files and 400 new lines per card. One commit per card, with the message given. No push or merge.

Extra rules for lesson content:

- Read `gui/tutorials/AUTHORING.md`. A lesson has a goal, 4 to 9 steps, at least one step the learner's own result decides (`try`, `challenge`, `predict` or `quiz`), and a recap that names the next tutorial.
- Check physics statements against `doc/` or `reference/collicott-guide/` and name the source in the step's `manual` link or `source` field.
- A tolerance in a check is fixed from the first run at the practice mesh, and the measured value and the known value both go in the walk's log. Do not widen a tolerance to pass; report it.
- A lesson ships only after its walk passes in the real window with the real engine.

Tiers: **A** transcribe, **B** integrate, **C** judgment.

## Phase overview

| Phase | Theme | Cards | Stage in the mockup | Gate |
|---|---|---|---|---|
| 0 | Start | 1 | | Baseline routes recorded |
| 1 | Format, index, search, walk harness | 2-10 | 1 | Unit suites; `learn-walk-current` |
| 2 | Learn window | 11-20 | 1 | `learn` route; **user approves screenshots** |
| 3 | Own work, skipping, fix offers | 21-24 | 1 | `learn-own`, tutorial routes |
| 4 | SE-FIT tour split into 8 | 25-28 | 1 | `learn-walk-split`; **user tries stage 1** |
| 5 | First content (18 tutorials) | 29-36 | 2 | `learn-walk-first`; **user tries stage 2** |
| 6 | Maker | 37-49 | 3 | `learn-maker`; **user approves** |
| 7 | Agent | 50-54 | 4 | `learn-agent`, `mcpDrift` |
| 8 | Remaining content (32 tutorials) | 55-66 | 5 | `learn-walk-*`; **user approves** |
| 9 | Finish | 67-70 | 5 | Full regression |

Stop at the end of Phases 2, 4, 5, 6 and 8 for the user. Phases 6 and 7 do not depend on Phase 5 and may move ahead of it. The full regression runs only in Task 70.

## Phase 0: Start

### Task 1: Branch, baseline and decision

Tier: A
Read: this plan's Goals, Design and Before Task 1; `rg -n "^## D-28" planning/gui/DECISIONS.md` and the last entry.

1. Confirm `git log -1 -- gui/tutorials/se-fit` prints a commit. If it prints nothing, stop and report: the tutorial work has not landed.
2. Build, then run routes `tutorial tutorial-exercise tutorial-tube tutorial-practice tutorial-author tutorial-coach tutorial-p5 tutorial-se-fit settings`. Save the summary as `planning/gui/validation/learn/baseline.txt`.
3. Add the next free decision number (D-285 when this was written): Learn window, format version 3, own-work rule, JSON shared file, agent access, SE-FIT tutorial name dropped. If the number is not D-285, use the new one in every later card.
4. Add a Learn row to `planning/gui/STATUS.md`.

Commit: `D-297: record the Learn decision and baseline`

## Phase 1: Format, index and checks

### Task 2: Format version 3 fields

Tier: B
Read: `gui/tutorial/lesson.h`; `gui/tutorial/lesson.cpp` `lessonFields`, `stepFields`, `version2StepFields`, `load`; `rg -n "format_version|version2" gui/tutorial/schema.cpp gui/tutorial/lesson.cpp gui/tests/test_tutorial.cpp`.

- `Lesson` gains `QString category, group, icon, level; int minutes = 0; QStringList skills, tools, problems, prerequisites, runsOn; QList<OfferOn> offerOn;` with `struct OfferOn { QString source, match; };`. `Step` gains `QString skill; QStringList skipIf;`.
- Add `const QStringList &version3LessonFields();` and `version3StepFields();`. A version 3 field in a file marked 1 or 2 is an error naming the field, as version 2 fields are today.
- Validate the allowed values, `minutes` range and each `match` as a regular expression. `loader` errors keep the file, step and field form.
- `FormatVersion = 3`. Update the schema builder and regenerate `gui/tutorials/tutorial.schema.json`.
- Document the fields in `gui/tutorials/README.md`, one table.

Tests: `tutorialLoad`, `tutorialSchema`, new suite `tutorialFormat3` (each field, each wrong value, a version 2 file unchanged).
Commit: `D-297 Task 2: lesson format version 3`

### Task 3: One control locator

Tier: B
Read: `gui/assist/agentoverlay.cpp` `findControl`, `whereOf`, `resolve`, `exposedEntries`; `gui/help/helpfilter.h` `entryFor`, `entryForAction`.

Move the catalog-id resolution out of the overlay into `gui/help/controllocator.{h,cpp}` with no change in behaviour:

```cpp
namespace Help {
struct Located { QPointer<QWidget> widget; QRect rect; QString where; bool visible = false; };
Located locate(QWidget *window, const QString &workspace, const QString &catalogId);
QWidget *findControl(QWidget *window, const Entry &);
}
```

`AgentOverlay::resolve` calls it for catalog ids and keeps its dynamic forms.

Routes: `agent-overlay`. Its checks must not change.
Commit: `D-297 Task 3: share the control locator`

### Task 4: Any control as a lesson target

Tier: B
Read: `gui/tutorial/lesson.cpp` `parameterisedTarget`, `events`; `gui/tutorial/player.cpp` `resolveParameterised`, `resolve`, `connectTarget`, `needsTargetReveal`, `revealTarget`.

- Accept `control:<id>`. The loader checks the id with `std::function<const Help::Entry *(const QString &)>`, defaulting to `Help::find`, so unit tests can supply their own. The entry's workspace must match the step's, or be global.
- The player resolves it with `Help::locate`. Reveal raises the workspace, dock, tab and scroll position, as it does for named targets.
- New event `target.changed`: the user commits a new value in the step's target. Connect `QComboBox::activated`, `QAbstractButton::clicked` for a checkable button, `editingFinished` for number and text fields if the value differs from the one at step start, and `QSlider::sliderReleased`. A change made by code does not count.
- `target.activated` works for a `control:` target whose catalog `act` is `trigger`.
- `agentGuard` also covers `control:` targets.

Tests: `tutorialFormat3` additions; extend route `tutorial-coach` with a throwaway lesson that uses a list, a tick box and a number field.
Commit: `D-297 Task 4: catalog controls as lesson targets`

### Task 5: Live values and "How to reach it"

Tier: B
Read: `gui/tutorial/activity.h` expression functions; `gui/tutorial/player.cpp` where try criteria read values (`rg -n "evaluate|expressionPaths" gui/tutorial/player.cpp`); `gui/tutorial/card.h`.

- Pure function `QString fillValues(const QString &text, const std::function<std::optional<QString>(const QString &path)> &read);` in `activity.cpp`. Without digits it shows the engine's own text for a single path; with digits it rounds. An unreadable value becomes `not available`.
- Apply it to a step's text, success, recap and stop text when the card is drawn and after each published state. The loader rejects a bad expression.
- When the target does not exist or cannot be raised, the card shows a "How to reach it" line with the catalog entry's `how`, object name `coachReach`. Recheck on `QEvent::Show` of a new window or form and then ring the control.

Tests: suite `tutorialValues`; route `tutorial-coach`: a control inside a closed dialog shows the line, and is ringed once the dialog opens.
Commit: `D-297 Task 5: live values and how to reach a control`

### Task 6: Index, topics and current lessons

Tier: B
Read: the plan's Index section and catalogue appendix; `gui/CMakeLists.txt` at `EVOLVER_TUTORIAL_FILES`; `gui/tutorial/session.cpp:1-30`; the head (first 30 lines) of each current lesson.

- `gui/learn/index.{h,cpp}`:

```cpp
namespace Learn {
enum class Origin { Bundled, Library, Agent };
struct Entry { QString id, path, title, summary, category, group, icon, level, workspace; int minutes = 0, steps = 0;
               QStringList skills, tools, problems, prerequisites, runsOn; QList<Tutorial::OfferOn> offerOn; Origin origin = Origin::Bundled; };
struct Topic { QString id, title, summary; QStringList lessons; };
class Index { public:
    static Index build(const QStringList &lessonPaths, const QString &topicsPath, const Tutorial::FileReader &, QStringList *problems);
    const QList<Entry> &entries() const; const QList<Topic> &topics() const; const Entry *find(const QString &id) const;
    QStringList groups(const QString &category) const; QString skillText(const QString &) const;
    QList<const Entry *> teaching(const QString &catalogId) const;   // by the lesson's tools
    const Entry *after(const QString &id, const QSet<QString> &finished) const; };   // next to suggest
const Index &bundled();
}
```

- `workspace` is the first step's workspace. `problems` reports unknown prerequisites, topics' missing lessons, unknown skills, unknown catalog ids, prerequisite cycles and duplicate ids.
- Write `topics.json` and `files.cmake` (`EVOLVER_TUTORIAL_FILES` moves there). A topic may list a lesson not written yet only under `"planned"`, which the index skips.
- Add version 3 fields to the nine current lessons, values from the appendix. The Project 5 course file is `research/aae518-project5/project5-lesson.json`. Steps are unchanged. Mention in the commit that a half-finished run of these restarts once (F5).

Tests: suite `learnIndex`, including "every bundled lesson loads with no problem reported".
Routes: `tutorial tutorial-p5`.
Commit: `D-297 Task 6: Learn index, topics and lesson details`

### Task 7: Search

Tier: B
Read: `gui/settings/settingssearch.{h,cpp}`; `gui/tests/test_settingssearch.cpp`; `rg -n "struct|search" gui/ide/manualindex.h`.

`Learn::search(const QString &text, const Index &, int limit)` returns `QList<Match>` with `struct Match { enum Kind { Tutorial, Control, Manual } kind; QString id, title, summary; int score; QList<QPair<int,int>> titleSpans; };`. Search title, summary, group, skills text, control titles and `what`. Rank title words first, then tools and skills, then summary. Join plural forms and a short synonym table kept in `topics.json` (`"synonyms"`), such as wetting = contact angle, blow up = energy goes up. Tutorials come before controls, controls before manual pages.

Tests: suite `learnSearch` with 20 real questions, among them "hessian", "drop falls", "leak", "my volume drifts", "contact angel". Budget: under 20 ms over the full catalog.
Commit: `D-297 Task 7: Learn search`

### Task 8: Progress and skills

Tier: B
Read: `gui/tutorial/session.cpp` `progress`, `resumeIndex`; `gui/tutorial/player.cpp` `saveProgress`, `savedProgress`; `gui/appsettings.h`.

- `Learn::Progress` reads `tutorials/progress/<id>` and the new key `learn/skills` (skill id to lesson id and date). API: `state(id)` is `New`, `Started` or `Finished`; `finishedIds()`, `knows(skill)`, `learn(skill, lessonId)`, `forget(skill)`, `reset(id)`, `resetAll()`, and a `changed()` signal carrier usable from the window.
- The player records a step's `skill` when the step completes without Show solution or Reveal answer. Finishing the lesson records its `skills`.
- Finished stays finished after a lesson's content changes.

Tests: suite `learnProgress` with a temporary settings file.
Commit: `D-297 Task 8: progress and skills`

### Task 9: Quick guides

Tier: B
Read: `gui/help/controlhelp.h` `Entry`; three catalog entries with `act` trigger, set and none (`rg -n -A18 '"id": "evolve.refine"' gui/help/controls.json`).

`Learn::QuickGuide quickGuide(const Help::Entry &, const Index &)` gives title, where it is, what it does, how to use it (split into steps at sentence ends), when to use it, inputs with limits, undo in words, command and shortcut, manual link, related controls and tutorials that teach it. Undo text maps `none`, `design-stack` and longer texts to plain sentences. `Tutorial::Lesson quickLesson(const Help::Entry &)` gives a one-step lesson that rings the control, used by "Show me where".

Tests: suite `learnQuickGuide`: every one of the catalog's entries gives a guide with a title, a place and at least one step, and no empty heading.
Commit: `D-297 Task 9: quick guides from the help catalog`

### Task 10: Walk harness and authoring guide

Tier: C
Read: `gui/assist/agentdrive.h`; `gui/verify_tutorialcoach.cpp:1-120`; `gui/verificationroutes.inc`; `gui/tutorial/player.h` verification members; `gui/AGENTS.md` Verification.

- `gui/verify_learnwalk.cpp`: `int walkLessons(Shell &, Engine &, const QString &out, const QStringList &ids)`. Walk file: `{"lesson": ID, "steps": {"<step id>": {"before": [...], "do": [...], "expect": {...}}}}`. Operations: `{"act": CONTROL, "action": ..., "value": ...}` through `Assist::uiAct`, `{"console": TEXT}` typed into the console input, `{"edit": {"find", "replace"}}` in the practice document, `{"answer": ...}` for a quiz or prediction, `{"wait": EVENT, "seconds": N}`. Read, tour and recap steps need no entry.
- Checks per step: the target resolves and is visible after reveal; a `try` or `quiz` does not pass before `do`; the step completes through its own event; the card stays inside the window and does not cover the target. A whole-lesson check: no `{value:}` shows `not available`, and Back then Next returns to the same step.
- Each step saves a picture under the route's folder. The log records measured values of each `try` criterion.
- Batch routes are small functions passing a list of ids. Add `learn-walk-current` for the seven current lessons without a long solve, with walk files. Leave the p5 and course lessons to their own routes.
- `gui/tutorials/AUTHORING.md`, 120 lines at most: how to choose a kind of step, wording rules, tolerances, the walk file, and the two list files to edit (`files.cmake`, `topics.json`).

Routes: `learn-walk-current`; `planning/gui/validation/route-inventory.ps1` reports 0 errors.
Commit: `D-297 Task 10: walk lessons in the real window`

## Phase 2: Learn window

### Task 11: Level badge and icons

Tier: B
Read: `gui/theme.h` `Tokens`; `gui/theme.cpp:20-60`; `gui/tests/test_theme.cpp`; `rg -n "lucide" gui/CMakeLists.txt`.

- Append tokens `level1, level2, level3` at the end of `Tokens` (the values are set by position). Dark `#4fc98a #e3b04b #f287b0`, light `#13774a #855300 #ad2563`.
- `Learn::LevelBadge`: three rising bars with one, two or three filled, then Basic, Intermediate or Advanced. `setCompact(true)` hides the word and sets it as accessible name and tooltip. Tooltip text is the Meaning column of the design note.
- Add the missing Lucide icons from the same release as the vendored ones: plus, wrench, route, download, upload, circle-stop, trash-2, undo-2. Record them where the icon licence list is kept.

Tests: `themeContrast` checks 4.5:1 for each level token on window, panel and raised in both themes.
Commit: `D-297 Task 11: level badge and icons`

### Task 12: Window frame and ways in

Tier: B
Read: `gui/shell.cpp` at `showSettingsWindow`, `agentChip`; `gui/settings/settingswindow.h`; `rg -n "evolver-settings" gui`.

- `Learn::LearnWindow` (`learnWindow`), created on first use, 1080 x 720 by default, smallest 760 x 520, position saved in `learn/geometry`. Left rail `learnRail` with Home, Tools, Problems, Topics, Fix something, My tutorials. Search field `learnSearch` at the top. Pages in `learnPages`. Below 900 px the rail shows icons only.
- `void Shell::showLearn(const QString &page = {}, const QString &id = {})`.
- Ways in: button `learnButton` (graduation-cap, "Learn") before `agentChip`; Help > Learn `learnOpen`, Ctrl+Alt+G (free on 2026-12-27; Ctrl+Shift+L and Ctrl+Alt+L are taken); link `evolver-learn:<lesson id>`, `evolver-learn:page/<page>` and `evolver-learn:control/<catalog id>` parsed by `Learn::parseLink`.
- Esc closes, focus returns to where it was. The window never blocks the main window.

Tests: `learnLinks`. New route `learn` (`gui/verify_learn.cpp`): each way in opens the right page at 1400 and 760 px width.
Commit: `D-297 Task 12: Learn window and ways in`

### Task 13: Cards and Home

Tier: B
Read: `gui/learn/index.h`, `gui/learn/progress.h`; `gui/tutorial/cardstyle.h`; the mockup's Home screen.

- `Learn::LessonCard` (`learnCard_<id>`): icon, title, summary, workspace, `LevelBadge`, minutes, state (nothing, "Step 3 of 7", Finished). Keyboard focus and Enter work like a click.
- Home: Continue (`learnContinue`) for the most recent unfinished tutorial, the Start here topic, four ways in with counts, and Next for you from `Index::after`.
- Flow layout that fits two to four columns without a horizontal scroll bar.

Route `learn`: Home new, Home with one unfinished and one finished tutorial, both themes.
Commit: `D-297 Task 13: lesson cards and Home`

### Task 14: Tools and Problems pages

Tier: B
Read: `gui/learn/learncard.h`; the mockup's Tools and Problems screens.

- Tools: sections by `group`, with workspace filter `learnFilterWorkspace` and level filter `learnFilterLevel` (bars shown in the filter). A line under the filters leads to quick guides for every control.
- Problems: larger cards with a drawing of the shape. Drawings are SVG icons, one per problem, drawn with theme colours: reuse `ev-shape-drop`, `ev-shape-bridge`, `ev-shape-plug`, `ev-shape-blob`, `ev-bubble`, `ev-tank`, `ev-film`, and add `ev-problem-<id>` for the rest.
- Filters are kept while the window is open. "Nothing matches these filters." has a Clear button.

Route `learn`: filter by each level and workspace, counts match the index.
Commit: `D-297 Task 14: Tools and Problems pages`

### Task 15: Topics, Fix something and My tutorials

Tier: B
Read: `gui/learn/learnpages.cpp`; `gui/tutorial/lessonmap.h`; the mockup's Topics screen.

- Topics: a list with "3 of 6 done"; a topic shows its tutorials as a numbered path with finished steps ticked and the next one marked.
- Fix something: symptom rows in the user's words, one line of likely cause, grouped by workspace. The intro line says they work on the open model and save a checkpoint first.
- My tutorials: entries of origin Library, with Edit, Share and Delete hidden until Phase 6. The empty state has "Make one", hidden until Phase 6, and "Ask the agent", hidden when no agent is attached.

Route `learn`: each page, an empty and a filled library folder.
Commit: `D-297 Task 15: Topics, fixes and My tutorials`

### Task 16: Detail pane and Start

Tier: B
Read: `gui/tutorial/tutorialshell.cpp` `openTutorial`; `gui/tutorial/player.cpp` `open`, `start`.

- `Learn::DetailPane` (`learnDetail`): title, badge, minutes, "You will" (from `skills`), "Before this" with state and links, "Work on" (`learnRunsOn`, shown only when `runsOn` has two values; "My open model" stays disabled until Task 21), steps list by title, Start `learnStart`, and Resume at step N `learnResume` plus Start over when unfinished.
- Start hides Learn, calls the existing `openTutorial` route and starts the lesson, without the intro panel's second Start.
- Leaving a tutorial from the coach card offers Back to Learn.

Route `learn`: start, leave at step 2, resume at step 2, start over.
Commit: `D-297 Task 16: tutorial details and Start`

### Task 17: Search in the window

Tier: B
Read: `gui/learn/search.h`; `gui/settings/settingswindow.cpp` where results replace the page (`rg -n "highlightHtml" gui/settings/settingswindow.cpp`).

Typing shows results in place of the page, in three sections: Tutorials, Quick guides for controls, Manual. Up and Down move, Enter opens, Esc clears. Matching words are marked. The last row is "Ask the agent" when one is attached, sending the text through the existing `askAgentAbout` route. Results update within one frame at the full catalog.

Route `learn`: "hessian" gives the stability tutorial first once it exists, and the Classify point guide; no result state.
Commit: `D-297 Task 17: search in Learn`

### Task 18: Quick guide page and help card

Tier: B
Read: `gui/learn/quickguide.h`; `gui/help/helpcard.{h,cpp}` footer; `gui/help/helpfilter.cpp` where `onAskAgent` is forwarded.

- Page `learnGuide` shows a `QuickGuide` with "Show me where" (`learnGuideShow`), which hides Learn and rings the control.
- Help card: button `helpCardGuide` "Quick guide" and up to three links to tutorials from `Index::teaching`. Forward `onLearn(id)` as `onAskAgent` is forwarded. The card keeps its width and its order of keyboard focus.

Routes: `learn control-help`.
Commit: `D-297 Task 18: quick guides from the help card`

### Task 19: Menu, start card and action search

Tier: B
Read: `gui/tutorial/tutorialshell.cpp:175-240`; `gui/actionform.cpp:520-545,630-640,690-700`; `gui/workflow.cpp:835-845`; `gui/verify_tutorial.cpp:85-120`.

- Replace the five hand-written blocks with a loop over the index. Every tutorial keeps an action `tutorialOpen.<id>`, owned by the main window. Use `aae518-project5` for the course's action name even though its catalog id is `aae518`, since existing checks use it.
- Help > Tutorials shows Open Learn, the Start here topic, then Open lesson file, Validate and preview lesson, Author catalog. The other actions exist but are not in the menu.
- Action search lists tutorials from the index, with level and "Learn" as the place.
- The start card keeps "Start the tutorial" and adds "Browse tutorials".
- Update catalog entries whose text says where a tutorial opens.

Routes: `tutorial tutorial-author learn actions`.
Commit: `D-297 Task 19: build the tutorial menu from the index`

### Task 20: Learn window review

Tier: C

- Compare each page with the mockup at 1400 and 900 px, 100% and 150% scale, both themes. Fix differences that are not deliberate.
- `learn` route complete and listed as Parallel if it passes eight at a time.
- User guide: replace the Tutorials section with Learn. README section and catalog entries updated.
- Save six screenshots under `build-regression/learn/` and list them in the report.

**Stop for the user's approval of the screenshots.**
Commit: `D-297 Task 20: Learn window complete`

## Phase 3: Own work, skipping and fix offers

### Task 21: Run on my open model

Tier: C
Read: `gui/checkpoints.cpp` at `beginCheckpoint`, `beginRestore`, and where `checkpointPending` is cleared; `gui/ide/programrunner.cpp:90-140`; `gui/tutorial/player.cpp` `start`, `runContext`, `resetPractice`.

- `Player::start` takes `RunOn { Practice, Own }`. Host gains `saveCheckpoint(label, done(bool ok, QString manifestOrReason))` and `restoreCheckpoint(manifest, done)`, built on the existing functions. Start waits for `done`; the card says "Saving a checkpoint".
- On refusal, show the reason and "Use a practice copy".
- On Own, no practice file is opened, "fresh copy" retries are hidden, and named lesson checkpoints are not offered.
- Last card and leaving: "Put my model back" (`coachRestore`) with a confirmation that says the tutorial's changes will be lost, and "Keep the changes". If the model was replaced meanwhile, the confirmation names both models.
- The checkpoint stays in the list either way.

Tests: new route `learn-own` (Serial): energy and coordinates before and after agree to 1e-12; refusal while running; model replaced during the lesson; the app closed during the lesson leaves the checkpoint usable.
Commit: `D-297 Task 21: tutorials on the open model`

### Task 22: Run on my open design

Tier: B
Read: `gui/shell.h` `designUndo`; `rg -n "designUndo" gui/shell.cpp gui/fluid/designworkspace.cpp`; Task 21's host functions.

Remember `designUndo.index()` and the document at start. "Undo the tutorial's changes" calls `setIndex` with it. If the document changed or the stack no longer holds that position, the button is replaced by a line saying why. Applying to Evolve inside such a lesson follows today's unsaved-work prompt.

Route `learn-own`: a Design lesson with three edits returns to byte-identical JSON.
Commit: `D-297 Task 22: tutorials on the open design`

### Task 23: Skip what you know, and what comes next

Tier: B
Read: `gui/learn/progress.h`; `gui/tutorial/player.cpp` `stepChanged`, `recap`; `gui/tutorial/session.h`.

- Entering a step whose `skip_if` skills are all known shows "You already know this" with Skip `coachSkip` and Do it anyway. For a group, Skip passes the whole group. `Session::skip()` marks steps skipped, and the recap says "skipped, known", not done.
- A step that later steps depend on must not carry `skip_if`; the loader rejects it on a step with `checkpoint` use, `predict` or an open-practice event.
- Recap: skills gained, the next tutorial (`coachNextLesson`) from the current topic or `Index::after`, and Back to Learn.

Tests: `tutorialSession` additions; route `tutorial-coach`.
Commit: `D-297 Task 23: skip known steps and suggest the next tutorial`

### Task 24: Fix guides in error notices

Tier: B
Read: `gui/feedback.h` `ErrorBanner`; `rg -n "showError\(" gui --glob "*.cpp"`; `gui/shell.h` `notify`; `rg -n "class Problems|struct Problem" gui/ide/*.h`; `rg -n "struct DesignCheck" gui/fluid/designchecks.h`.

- `const Entry *Learn::fixFor(const Index &, const QString &source, const QString &text)`: first match in index order.
- Error banner: button `errorFixGuide` "Fix guide". Editor Problems and Design checks: the same item in the row's context menu and its details. Clicking opens the guide's details in Learn; it does not start.
- Only existing notices are used. No new monitoring of energy or volume.

Tests: suite `learnFixOffer` with a throwaway index; route `learn`: a failed command shows the button with a matching test guide and not without one.
Commit: `D-297 Task 24: offer fix guides in error notices`

## Phase 4: Split the SE-FIT tour

### Task 25: Mesh target, steady spin, solid export

Tier: B
Read: `gui/tutorials/se-fit/lesson.json` steps `apply`, `mesh.*`, `stl`, `spin.*`; `gui/verify_tutorialsefit.cpp` parts for the same steps; `gui/tutorials/AUTHORING.md`; appendix rows.

- Create `gui/tutorials/mesh-target/`, `spin/` and `export-solid/`, each with `lesson.json` and its own practice file. The sphere-in-tank design becomes `gas-in-tank.evfd` with a matching internal id and name.
- Turn "compare it yourself" cards into checked steps where a value is published or a control event exists: Refine, the spin tick box, the spin value, Save STL.
- `spin` says plainly that spin is a preview and Apply is refused while it is on.
- Carry over the old route's checks that the walk does not cover (Outdated and Incomplete verdicts, STL units file) into the walk's `expect`.

Route: new `learn-walk-split`.
Commit: `D-297 Task 25: mesh target, spin and solid export tutorials`

### Task 26: Limits, study families, saved sequences

Tier: B
Read: the same lesson's steps `limit.*`, `family`, `queue`, `sequence`, `bubble`, and the matching parts of its route.

- Create `limit/`, `study-family/` and `sequences/`. Sample dumps move with `sequences`.
- `limit` keeps the statement that a geometric crossing does not show instability, and reads the bracket from the finished search.
- `study-family` teaches with the smallest run that still shows a bracket and an unresolved row, or a saved result opened from a file if no run finishes in under two minutes. Say which was chosen and why in the commit. The case queue is a read step, since only an agent saves one.

Route `learn-walk-split`, with the long searches in one place so the route has a known time.
Commit: `D-297 Task 26: limit, study family and sequence tutorials`

### Task 27: Tank form and cavity, and remove the tour

Tier: B
Read: the same lesson's steps `workshop`, `tank`, `cavity`, `leak`; `rg -n "se-fit|SE-FIT|sefit" gui tools planning/gui/validation/*.txt planning/gui/validation/*.ps1 --glob "!third_party/**" -l`.

- Create `tank-form/` and `cavity/` with `empty.evfd`, `box.stl` and `leak.stl`.
- Delete `gui/tutorials/se-fit/`, `gui/verify_tutorialsefit.cpp`, the route row, its list line and its CMake entries. Before deleting, list each of the old route's checks with the walk that now covers it in `planning/gui/validation/learn/se-fit-split.md`. A check with no new home is moved to the feature's own route.
- Replace the SE-FIT name in the user guide, tutorials README, unit suite `tutorialBundled` and `gui/mcp/hosttools.cpp:114,117`. Leave `since` fields, code comments and planning history.
- A saved progress record for `se-fit` is ignored.

Routes: `learn-walk-split tutorial learn`; unit `tutorialBundled learnIndex mcpDrift`.
Commit: `D-297 Task 27: tank form and cavity tutorials; remove the combined tour`

### Task 28: Stage 1 check

Tier: C

Run every tutorial and Learn route and the unit target. Update STATUS, README and the user guide. Copy the build to `bin/`. Report the 17 tutorials with their walk times and what the user should try.

**Stop for the user to try stage 1.**
Commit: `D-297 Task 28: stage 1 complete`

## Phase 5: First content

Each card writes the lessons, their walk files, and adds the lines in `files.cmake` and `topics.json`. Values for level, minutes, prerequisites and practice source are in the appendix. All use route `learn-walk-first`.

### Task 29: Convergence and mesh

Tier: B
Lessons: `converge`, `refine`.
Read: `doc/` pages on `g`, `r`, `u`, `V`, `K`, `t` (find with `rg -l "equiangulat" doc`); the mesh and convergence controls (`rg -n '"id": "(evolve.converge|mesh\.|evolve.mesh)' gui/help/controls.json`).

`converge` has the learner predict whether ten more iterations change the energy in the fourth digit, then use Run to convergence. `refine` compares energy at three meshes, then equiangulates and averages; a `try` step asks for a shortest edge above a stated limit. Both `runs_on` practice and own.
Commit: `D-297 Task 29: convergence and mesh tutorials`

### Task 30: Hessian and stability

Tier: C
Lessons: `stability`, `hessian-step`, `eigenmodes`.
Read: `doc/` pages for hessian, eigenprobe, ritz and saddle; Stability panel controls (`rg -n '"id": "[a-z]+\.[A-Za-z_]*([Cc]lassif|[Ee]igen|[Hh]essian|stability\.)' gui/help/controls.json`); `reference/collicott-guide/README.md` index.

State plainly: classification is valid only near equilibrium; a positive lowest eigenvalue shows a local minimum for the constraints in force; a Hessian step far from a minimum may go to a saddle. `eigenmodes` uses a practice model with a known unstable mode, and the walk records the eigenvalue count before and after.
Commit: `D-297 Task 30: stability tutorials`

### Task 31: Fix guides for Evolve, part 1

Tier: B
Lessons: `fix-up`, `fix-vol`, `fix-spike`.
Read: `gui/tutorials/AUTHORING.md`; `rg -n "motion scale|volume" doc -il`.

Form of a fix guide: is this your symptom, check the likely cause, change one thing, confirm on your model, and where to go next. 3 to 6 steps, `runs_on` own and practice, with a practice model that shows the fault. The confirm step is a `try` on the user's own published values. Add `offer_on` where the engine reports a matching message; take the text from the source call (`rg -n "kb_error" src`), not from memory.
Commit: `D-297 Task 31: first fix guides for Evolve`

### Task 32: Fix guides for Evolve and Editor

Tier: B
Lessons: `fix-hess`, `fix-refine`, `fix-load`.
Read: as Task 31, and `gui/tutorials/editor-repair.json`.

`fix-load` works on a practice datafile with two errors, first error first, and explains why later errors may vanish. It has `offer_on` for `load-error` and `editor-problem`. `fix-refine` ends with a short table of the learner's own energies at three meshes, using `{value:}`.
Commit: `D-297 Task 32: Hessian, refinement and load fix guides`

### Task 33: Fix guides for Design

Tier: B
Lessons: `fix-gen`, `fix-wall`.
Read: `gui/fluid/designchecks.h`; `rg -n "blocks|cannot generate" gui/fluid/designchecks.cpp`.

Use the check texts Design shows today for `offer_on`. `fix-wall` separates its two causes: a missing wall constraint, and a coarse mesh near a curved wall.
Commit: `D-297 Task 33: fix guides for Design`

### Task 34: Sessile drop and soap film

Tier: C
Lessons: `sessile`, `catenoid`.
Read: templates `01-sessile-drop.fe` header, `fe/cat.fe`; collicott guide index entries for sessile drops and catenoids.

`sessile` compares the zero-gravity height with the spherical-cap formula and then adds gravity. `catenoid` raises the ring spacing in steps and has the learner predict what happens past the known limit; the limit's value cites its source.
Commit: `D-297 Task 34: sessile drop and soap film tutorials`

### Task 35: Liquid bridge and hanging drop

Tier: C
Lessons: `bridge`, `pendant`.
Read: templates 02, 05, 06 and 07 headers; collicott guide entries for bridges and pendant drops.

`bridge` offers three starting shapes (plates, rods, spheres) and reads the force on one end. `pendant` brackets the load where no stable shape is found, and says a failed solve alone is not proof that the drop falls: use the lowest eigenvalue.
Commit: `D-297 Task 35: liquid bridge and hanging drop tutorials`

### Task 36: Propellant tank, and stage 2 check

Tier: C
Lesson: `tank`.
Read: template 09 header; `gui/tutorials/tank-form/lesson.json`; collicott guide entries for tanks.

Fill fraction, contact angle and Bond number, with a quiz on where the liquid sits. Then run every walk route, complete the Start here and Results you can trust topics, update STATUS and copy to `bin/`.

**Stop for the user to try stage 2.**
Commit: `D-297 Task 36: tank tutorial; stage 2 complete`

## Phase 6: Maker

### Task 37: Draft document

Tier: B
Read: `gui/tutorial/lesson.h`; `gui/tutorial/lesson.cpp` `load`, `FileReader`; `gui/tutorials/evolve-first-run.json`.

`Learn::Draft` holds the lesson as JSON plus its files in memory: `addStep(kind, at)`, `removeStep`, `moveStep`, `duplicateStep`, `setField(step, path, value)`, `setLessonField`, `addFile(path, bytes)`, `check()` returning `QList<Tutorial::Diagnostic>` from the real loader over an in-memory reader, `toJson()`, `fromLesson(path)`. Every change is a `QUndoCommand`; typing in one field merges. Modules used by a bundled lesson are flattened when it is copied into a draft. Unknown fields survive a load and save.

Tests: suite `learnDraft`: each of the ten kinds starts as a valid step once its required fields are set; every bundled lesson goes through `fromLesson` and `check` with no problem.
Commit: `D-297 Task 37: tutorial draft document`

### Task 38: Library folder and shared file

Tier: B
Read: the plan's Shared file section; `rg -n "writeAtomic|QSaveFile" gui/atomicwrite.h`; `gui/testwritepolicy.h`.

- `Learn::Library`: folder `tutorials/library/<id>/lesson.json` under the app data folder. `list`, `save(Draft)`, `remove` (moves to the recycle bin), `uniqueId(title)`. Writes are atomic and respect `TestWritePolicy`.
- `Learn::Package`: `write(Draft) -> bytes`, `read(bytes, Draft *, QStringList *problems, QStringList *warnings)`. Checks as in the plan. A lesson id that is already taken gets a new one on import; a bundled lesson is never replaced.

Tests: suite `learnPackage`: round trip of every bundled lesson; refused: `../x`, `C:\x`, `con.fe`, wrong checksum, 201 files, too large, wrong type, truncated JSON; warned: a datafile with `system`, `exec` or a pipe in its commands, and not for the same word in a comment.
Commit: `D-297 Task 38: tutorial library and shared file`

### Task 39: Maker dock

Tier: B
Read: the mockup's Tutorial maker screen; `gui/tutorial/lessonmap.h`; `gui/tutorial/player.cpp` `openForAuthor`.

- `Learn::MakerDock` (`makerDock`) on the right of the live app. Header: title, Undo, Redo, Test, Record, Save. Tabs Steps, About, Check. Steps: list `makerSteps` with kind icon, number and title, drag to reorder, and Add step (`makerAdd`) with the ten kinds, each with one line on when to use it.
- About: title, summary, category, group, level as three choices with bars, minutes (suggested from the steps), You will, before this, runs on, practice file.
- Ways in: "Make one" in My tutorials, "Copy to my tutorials" on a bundled one, Edit on your own.
- Closing with unsaved changes asks once: Save, Discard, Cancel. An autosaved draft is offered after a crash.

Route: new `learn-maker` (Serial).
Commit: `D-297 Task 39: tutorial maker dock`

### Task 40: Forms for read, action, tour and recap

Tier: B
Read: `gui/learn/draft.h`; `gui/tutorial/lesson.cpp` `events`; `gui/tutorials/design-tour.json` for stops.

`Learn::StepForm` base with fields shared by all kinds: title, text, control, hints (up to three), solution, note after success, manual page, skill. Choices for "Done when" are plain sentences from `EventInfo` and are limited to those valid for the chosen control and workspace. Tour has a list of stops, each with a control and text. A hidden Advanced section holds card size, dimming and agent hints.

Route `learn-maker`: make one of each by keyboard only.
Commit: `D-297 Task 40: maker forms for reading, actions and tours`

### Task 41: Pick on screen

Tier: C
Read: `gui/help/controllocator.h`; `gui/help/helpfilter.h` `entryFor`, `entryForAction`; `gui/tutorial/coach.h`.

- `Learn::Picker::start(std::function<void(Picked)>)`. While active, an application event filter outlines the control under the pointer with its catalog name. A click is consumed: nothing is pressed, focused or changed. Menus open so that an item can be picked. Scroll and workspace tabs work normally while Ctrl is held. Esc or a right click cancels.
- Result order: named target if one exists, then `control:<id>`, then `design.parameter:`, `evolve.inspector:`, `editor.line:` or `feature:` for rows, lines and shapes. A control in neither list shows "This control has no name yet" and offers its nearest named parent.
- Wheel or Up selects the parent, Down the child.

Route `learn-maker`: pick a button, a menu item, a number field, an Inspector row, an Editor line and a Design shape. After each, the app state and undo stacks are unchanged. Use synthetic Qt events to the widgets only.
Commit: `D-297 Task 41: pick a control on screen`

### Task 42: Forms for quiz and predict

Tier: B
Read: `gui/tutorial/activity.h` quiz structs; `gui/tutorial/practice.h` `PredictDef`; `gui/tutorial/quizview.h`.

Quiz types: one answer, several, number with tolerance and units, click a place, fill in. Each wrong choice has a "Why not" field. Predict: which value (a list of values published now, with their current value), choices, explanation for each result.

Route `learn-maker`: build each type, test it, answer wrong then right.
Commit: `D-297 Task 42: maker forms for quizzes and predictions`

### Task 43: Forms for blank and repair

Tier: B
Read: `gui/tutorial/exercise.h`; `gui/tutorials/editor-first-datafile.json`, `gui/tutorials/editor-repair.json`.

Blank: open the practice datafile in the Editor, select text, "Make this a blank" (`makerBlank`). Set accepted answers, or have the engine check it. Repair: edit the practice copy to add the fault; the form stores the faulty file and takes the problem pattern from the entry the Problems list shows. "Check with the engine" runs the existing disposable check on both the unanswered and the solved text, and expects them to differ.

Route `learn-maker`.
Commit: `D-297 Task 43: maker forms for blanks and repairs`

### Task 44: Forms for try and challenge

Tier: B
Read: `gui/tutorial/activity.h` try criteria; `gui/tutorial/practice.h` `ChallengeDef`; `gui/tutorial/designvalue.h`.

Try: a goal and rows "VALUE is near / below / above NUMBER". The value list shows what the engine and design publish now. "Use the current value" fills the number and suggests a tolerance, labelled as a suggestion. Event rows come from the outcomes seen since Record or Test started. Challenge: an ordered list of operations.

Route `learn-maker`.
Commit: `D-297 Task 44: maker forms for goals and challenges`

### Task 45: Type on the card and test from here

Tier: B
Read: `gui/tutorial/card.h`; `gui/tutorial/player.cpp` `openForAuthor`, `start` with `from`; `gui/tutorial/cardstyle.h`.

- The selected step's real coach card shows on the app beside its control. Title and text can be edited in place and write to the draft.
- Test plays the draft as a learner sees it, from the start or from the selected step (`makerTest`, `makerTestHere`). A bar says "Testing" with Stop. The practice files go to a separate folder, and progress and skills are not recorded.
- After Test, the maker returns to the step where testing stopped.

Route `learn-maker`: edit on the card, test, stop at step 3.
Commit: `D-297 Task 45: edit on the card and test`

### Task 46: Check tab

Tier: B
Read: `gui/learn/draft.h` `check`; `gui/tutorial/catalogview.h`; `gui/fluid/placefluidpanel.cpp` at `checksRow` for the row style.

Checks in plain words, each with a link to its field: format errors, controls that cannot be found in the running app, values not published now, missing files, steps without text, no step decided by the learner's own result, no recap, long text, long tutorial, a solution that does not pass. Errors block Share. Advice does not. Save always works.

Tests: suite `learnDraftAdvice`; route `learn-maker`.
Commit: `D-297 Task 46: check a tutorial`

### Task 47: Recorder

Tier: C
Read: `gui/workflow.cpp:640-680` (`commandSent`), `gui/shell.cpp` at `commandFinished`; `rg -n "designChanged" gui/fluid/designworkspace.cpp gui/fluid/designpanel.cpp`; `gui/actionshell.cpp` `runAction`.

- Sources: the actions run by `Shell::runAction`, commands seen by `commandSent` with their origin, committed Design edits with the property's catalog id, workspace changes, and committed values of catalogued fields. Mouse positions and keys are never stored. Origins `agent`, `Autosave`, `Checkpoint` and internal ones are ignored.
- One user action gives one step, even when it is seen by several sources. Repeated changes of one field merge. Steps get a title and a first sentence from the catalog's `what` and `how`, marked "Edit this text" until changed.
- A failed command adds a line in the recorder's list, not a step.
- The Record bar shows the count, Pause and Stop. Recording stops when a tutorial is started or the app closes.

Tests: suite `learnRecorder` on event lists; route `learn-maker`: record six actions in three workspaces, then Test passes with the walk harness.
Commit: `D-297 Task 47: record steps from actions`

### Task 48: Import and share

Tier: B
Read: `gui/learn/package.h`; the mockup's My tutorials screen.

Share writes a `.evtutorial` file with a sheet listing contents and size, and a warning when a file holds an absolute path or the user name. Import from My tutorials, File > Open and dropping the file on the window shows title, level, steps, files and warnings, then Add. Nothing starts by itself. Open lesson file still opens plain JSON.

Route `learn-maker`: share, delete, import, play. Import of a datafile with `system` asks first, and Cancel writes nothing.
Commit: `D-297 Task 48: import and share tutorials`

### Task 49: Maker review

Tier: C

Make one tutorial of each category from an empty start with the maker alone, and record the number of clicks. Fix what gets in the way. Write the user guide section "Make a tutorial" and extend `gui/tutorials/README.md`. Check both themes, 100% and 150% scale and keyboard-only use.

**Stop for the user's approval.**
Commit: `D-297 Task 49: maker complete`

## Phase 7: Agent

Read `gui/mcp/AGENTS.md` and use the repository skill `evolver-mcp-upkeep` in every card of this phase.

### Task 50: Learn resources

Tier: B
Read: `gui/mcp/hosttools.cpp:80-130`; `gui/CMakeLists.txt` where `evolver-mcp` gets its resources; `gui/learn/index.h`.

Serve `evolver://learn/index` (one line per tutorial, 100 bytes on average, under 10 KB) and the template `evolver://learn/{id}`. Both work without the desktop app, from the bundled resources; with the app attached, the user's library is listed under its own heading. The content is marked as data, not instructions. For a tutorial that is running, quiz answers, accepted blanks and solutions are left out. Serve quick guides as `evolver://learn/control/{id}`.

Tests: `mcpDrift`, `assistTools`; new checks for size and for the hidden answers.
Commit: `D-297 Task 50: Learn resources for agents`

### Task 51: learn_search

Tier: B
Read: `gui/mcp/tools_assist.cpp` `manual_lookup`; `gui/learn/search.h`; `gui/mcp/tools.csv`.

`learn_search {query, kind?, level?, limit?}` returns kind, id, title, one line, level, minutes and the resource address, 8 at most and 4 KB at most. Works without the desktop app. Description in two sentences. Effect `Inspect`.

Tests: `mcpDrift`, and the 20 questions from Task 7 through the tool.
Commit: `D-297 Task 51: learn_search`

### Task 52: lesson_draft

Tier: B
Read: `gui/learn/draft.h`; `gui/mcp/assisthost.h`; `gui/assist/assisthostimpl.cpp` at `tutorialNote`.

`lesson_draft {lesson, files?}` runs `Draft::check` and the Task 46 advice, and returns problems with the step, field and a fix. `lesson` is 64 KB at most. `files` holds at most four text files, `.fe` or `.evfd`, 256 KB each. Practice may also name a bundled file by its lesson id, or `own`. With the app attached it also checks that each control can be found and each value is published. Without it, the reply says those were not checked. Nothing is stored or shown. Effect `Inspect`.

Tests: suite `assistTools`: a good lesson, each kind of problem, a datafile with `system` is refused.
Commit: `D-297 Task 52: check an agent's tutorial`

### Task 53: lesson_offer

Tier: C
Read: `gui/assist/chatqueue.h`; `gui/assist/chatpanel.cpp` where plan cards are drawn (`rg -n "plan" gui/assist/chatpanel.cpp`); `gui/assist/planbook.h`.

- `lesson_offer {lesson, files?, note?}` checks again, then adds a chat card `agentLessonCard`: title, level, steps, minutes, "Made for you", what it works on, Start, Save, and the bundled tutorials it is based on. Returns the offer id. Effect `Propose`, allowed in the "explain" setting because it changes nothing.
- Start uses the same path as Learn, including the checkpoint for the open model. Save puts it in the library. An unsaved offer is dropped when the session ends.
- The agent can read the state of its offer through `tutorial_state` (offered, started, step, finished) and gets no way to start it.
- Agent guard, Check answer rule and help counting work as in a bundled lesson.

Route: new `learn-agent` (Serial) with a scripted MCP client: search, read, draft with one mistake, fix, offer; the user starts it; the agent's attempt to act on the step's control is refused.
Commit: `D-297 Task 53: offer an agent-made tutorial`

### Task 54: Agent guide and stage 4 check

Tier: B
Read: `doc/agent/tutorials.md`; `gui/mcp/version.cpp:15-32`; `.claude/skills/evolver-research/SKILL.md` head.

- Extend `doc/agent/tutorials.md` to 90 lines at most: when to search, when to answer in chat, when to point at a control, when to offer a bundled tutorial, and when to make one. Making one: read the closest bundled lesson, keep it to 3 to 6 steps, use the open model, draft, fix, offer. One short example lesson.
- Server instructions: add one sentence and no content. Raise the catalog version.
- Try it with a real agent on ten questions, among them "how do I use the Hessian tools on my drop?". Record in `planning/gui/validation/learn/agent-trial.md` what it read, the size of what it read and whether the lesson passed. Mark this step as not run if no agent is available.

Tests: `mcpDrift`, `mcpVersion`; route `learn-agent`.
Commit: `D-297 Task 54: agent guide for tutorials`

## Phase 8: Remaining content

Each card works like those of Phase 5. Try the maker first; if a lesson has to be finished by hand, record what the maker lacked in the fix ledger. Route names are given per card. Read the appendix rows, `AUTHORING.md`, and the catalog entries of the tools each lesson names.

### Task 55: Undo, selection and view

Tier: B
Lessons: `undo-check`, `select`, `view`. Route `learn-walk-evolve`.
`undo-check` explains that a checkpoint and Undo are different things and shows both. All three run on practice or own model.
Commit: `D-297 Task 55: undo, selection and view tutorials`

### Task 56: Export, settings and console

Tier: B
Lessons: `export`, `settings`, `console`. Route `learn-walk-evolve`.
`settings` changes a harmless setting and undoes it. `console` ends with the learner's own procedure that runs without error, checked with an event criterion with a `command` pattern.
Commit: `D-297 Task 56: export, settings and console tutorials`

### Task 57: Hessian settings and topology

Tier: C
Lessons: `hessian-opts`, `topology`. Route `learn-walk-evolve`.
Read: `doc/` pages for hessian_normal, linear_metric and the factorizers; pop and popfilm.
`hessian-opts` compares the lowest eigenvalue with and without the metric at two meshes, so the learner sees which one depends on the mesh.
Commit: `D-297 Task 57: Hessian settings and topology tutorials`

### Task 58: Sketch, solids and parameters

Tier: B
Lessons: `sketch`, `solid`, `params`. Route `learn-walk-design`.
Practice designs start empty or from a template copy. Checks read `design:` values. `sketch` needs a closed profile before it passes.
Commit: `D-297 Task 58: sketch, solid and parameter tutorials`

### Task 59: Fluid, loads and CAD walls

Tier: B
Lessons: `fluid`, `loads`, `cad`. Route `learn-walk-design`.
`loads` computes a Bond number by hand in a numeric quiz and compares it with the panel. `cad` uses a small bundled STEP file made for the lesson.
Commit: `D-297 Task 59: fluid, loads and CAD tutorials`

### Task 60: Sweeps, results and regime maps

Tier: C
Lessons: `sweep`, `results`, `regime`. Route `learn-walk-study` (long).
Sweeps run in parallel (D-280). Pick cases that finish in under a minute each and say in the lesson how long the run takes, measured on the walk. `results` names the source of each value: engine, formula or estimate.
Commit: `D-297 Task 60: sweep, results and regime tutorials`

### Task 61: Editor tutorials

Tier: C
Lessons: `editor-nav`, `constraints`, `quantities`. Route `learn-walk-editor`.
Read: `doc/` pages for constraints, energy integrands and named quantities; collicott guide notes on wall integrals.
`constraints` has the learner fill in the contact-angle energy integrand and its volume content. The engine checks both by value, not by spelling, and the gradient is compared with a finite difference in the walk.
Commit: `D-297 Task 61: datafile physics tutorials`

### Task 62: More drops and joints

Tier: C
Lessons: `inclined`, `layers`, `solder`. Route `learn-walk-problems`.
Practice from templates 03, 10 and 08. `inclined` says that the model has no contact angle hysteresis unless it is added, so a drop on a tilted plate needs a pinned line or a side limit.
Commit: `D-297 Task 62: inclined drop, layers and solder tutorials`

### Task 63: Channels and corners

Tier: C
Lessons: `channel`, `corner`. Route `learn-walk-problems`.
Read: collicott guide on Concus-Finn and interior corners; `fe/channel-stadium.fe` head.
`corner` has the learner compute the critical angle before running, then test one case on each side.
Commit: `D-297 Task 63: channel and corner tutorials`

### Task 64: Bubbles and vanes in tanks

Tier: C
Lessons: `bubble`, `vanes`. Route `learn-walk-problems`.
Practice from the gas-in-tank design and templates 09 and 15. Where a result is not validated for flight use, the lesson says so.
Commit: `D-297 Task 64: tank bubble and vane tutorials`

### Task 65: Bubbles, foam and rotation

Tier: C
Lessons: `double`, `foam`, `spinning`. Route `learn-walk-problems`.
`double` measures the 120 degree junction. `foam` uses `fe/twointor.fe`. `spinning` uses a new practice datafile with the rotational energy written as a named quantity, because Design's steady spin cannot be applied yet; check it against the known shape of a rotating drop before writing the lesson.
Commit: `D-297 Task 65: bubble, foam and rotation tutorials`

### Task 66: Agent and research, and stage 5 check

Tier: B
Lessons: `agent`, `research`. Route `learn-walk-agent`.
Read: `doc/agent/research.md`; `gui/assist/chatpanel.h`.
Steps that need an attached agent check for one, and say how to connect if there is none. Then complete all eight topics, remove every `planned` entry, and confirm the index holds 67 tutorials with the appendix's levels.

**Stop for the user's approval of the content.**
Commit: `D-297 Task 66: agent and research tutorials; content complete`

## Phase 9: Finish

### Task 67: Keyboard, screen reader and scale

Tier: B
Every Learn and maker control has an accessible name, a visible focus mark and a sensible Tab order. Check 100, 150 and 200% scale, a 1280 x 720 window and reduced motion. Extend the `learn` and `learn-maker` routes.
Commit: `D-297 Task 67: Learn accessibility`

### Task 68: Speed and size

Tier: B
Measure app start (no index is built then), first opening of Learn, typing in search, and the size of the bundled resources. Targets: start time unchanged within noise, first opening under 300 ms, each key under 50 ms. Record before and after in `planning/gui/validation/learn/performance.txt`.
Commit: `D-297 Task 68: Learn performance`

### Task 69: Documents

Tier: A
Bring the decision, `gui/ARCHITECTURE.md`, `gui/README.md`, `gui/user-guide.html`, `gui/tutorials/README.md`, `gui/mcp/AGENTS.md`, impact map and ownership files up to date. Run `tools/development/layout.ps1`, move finished plan files to `planning/gui/archive/` and mark the plan done.
Commit: `D-297 Task 69: Learn documents`

### Task 70: Full regression and package

Tier: C
Run the unit target and every route. Compare with Task 1's baseline and explain each difference. Build the package and record its hashes. Copy executables to `bin/` and verify. Report open ledger entries that this work added.
Commit: `D-297 Task 70: Learn final checks`

## Stage 6, later

Class tools are agreed but not planned: assign a topic to a class, and export results. Plan them after stage 5. Two things to settle then: what a result file contains about a student, and how it is protected from edits. Nothing in stages 1 to 5 sends or exports progress.

## Appendix: catalogue

Generated from the approved mockup. "Card" is the card that writes the tutorial; 6 means the lesson exists and only gains its details. Practice sources are starting points: a card may choose a better one and must say so. "Tour" marks material from the SE-FIT tour.

### Tools

| Id | Title | Workspace | Group | Level | Min | Before this | Card | Practice source |
|---|---|---|---|---|---|---|---|---|
| `evolve-first-run` | First run in Evolve | Evolve | Run and solve | Basic | 5 | none | 6 | current lesson |
| `evolve-predict` | Predict, run, explain | Evolve | Run and solve | Basic | 8 | `evolve-first-run` | 6 | current lesson |
| `evolve-transfer` | Refine and run on your own | Evolve | Run and solve | Basic | 8 | `evolve-first-run` | 6 | current lesson |
| `converge` | Run to convergence | Evolve | Run and solve | Intermediate | 6 | `evolve-first-run` | 29 | `fe/mound.fe` |
| `undo-check` | Undo, History and checkpoints | Evolve | Run and solve | Basic | 5 | none | 55 | `fixtures/cube.fe` |
| `stability` | Hessian tools: is this surface stable? | Evolve | Hessian and stability | Intermediate | 8 | `evolve-first-run`, `converge` | 30 | `fe/mound.fe` |
| `hessian-step` | Hessian step and Hessian seek | Evolve | Hessian and stability | Intermediate | 7 | `converge` | 30 | `fe/mound.fe` |
| `eigenmodes` | Eigenvalue probe, modes and perturbation | Evolve | Hessian and stability | Advanced | 12 | `stability` | 30 | `fe/cat.fe` near its limit |
| `hessian-opts` | Hessian settings that matter | Evolve | Hessian and stability | Advanced | 8 | `hessian-step` | 57 | `fe/mound.fe` |
| `refine` | Refine and clean a mesh | Evolve | Mesh and elements | Intermediate | 8 | `evolve-first-run` | 29 | `fe/mound.fe` |
| `select` | Select and inspect elements | Evolve | Mesh and elements | Basic | 5 | none | 55 | `fixtures/cube.fe` |
| `topology` | Topology changes: pop, split and merge | Evolve | Mesh and elements | Advanced | 10 | `refine` | 57 | new two-bubble film |
| `view` | Viewport, section plane and saved views | Evolve | View and export | Basic | 6 | none | 55 | `fe/mound.fe` |
| `export` | Export images, STL and datafiles | Evolve | View and export | Basic | 6 | none | 56 | `fe/mound.fe` |
| `console` | Console commands and scripts | Evolve | Commands and settings | Intermediate | 10 | `evolve-first-run` | 56 | `fixtures/cube.fe` |
| `settings` | Settings, profiles and engine options | Evolve | Commands and settings | Basic | 5 | none | 56 | none |
| `design-tour` | Tour of the Design workspace | Design | Build geometry | Basic | 4 | none | 6 | current lesson |
| `sketch` | Sketch a profile | Design | Build geometry | Basic | 8 | none | 58 | `empty.evfd` |
| `solid` | Extrude and revolve a profile | Design | Build geometry | Intermediate | 8 | `sketch` | 58 | new closed profile |
| `tank-form` | Configure a tank form | Design | Build geometry | Basic | 6 | none | 27 | `empty.evfd` (tour) |
| `cad` | Import STEP, IGES or STL walls | Design | Build geometry | Intermediate | 8 | none | 59 | new small STEP file |
| `cavity` | Import a cavity and find a leak | Design | Build geometry | Intermediate | 6 | `cad` | 27 | `box.stl`, `leak.stl` (tour) |
| `params` | Parameters and expressions | Design | Build geometry | Intermediate | 6 | `design-tour` | 58 | template `05-plate-bridge` |
| `fluid` | Place fluid and set contact angles | Design | Set up physics | Basic | 8 | `design-tour` | 59 | template `09-tank-ring`, fluid removed |
| `loads` | Gravity, tide and Bond number | Design | Set up physics | Intermediate | 7 | `fluid` | 59 | template `01-sessile-drop` |
| `spin` | Add steady spin | Design | Set up physics | Intermediate | 5 | `loads` | 25 | `gas-in-tank.evfd` (tour) |
| `mesh-target` | Reach a mesh target | Design | Set up physics | Intermediate | 6 | `refine` | 25 | `gas-in-tank.evfd` (tour) |
| `tube-first-step` | From design to first iteration | Design | Solve and study | Basic | 10 | `design-tour` | 6 | current lesson |
| `sweep` | Sweep a parameter | Design | Solve and study | Intermediate | 10 | `tube-first-step` | 60 | template `05-plate-bridge` |
| `limit` | Find a limit by bracketing | Design | Solve and study | Advanced | 8 | `sweep` | 26 | `gas-in-tank.evfd` (tour) |
| `study-family` | Study families and the case queue | Design | Solve and study | Advanced | 7 | `limit` | 26 | `gas-in-tank.evfd` (tour) |
| `regime` | Regime maps | Design | Solve and study | Advanced | 10 | `sweep` | 60 | template `16-flattened-tube` |
| `results` | Read results and reports | Design | Solve and study | Intermediate | 7 | `tube-first-step` | 60 | template `05-plate-bridge` |
| `sequences` | Play saved surfaces and read curvature | Design | Solve and study | Intermediate | 6 | `results` | 26 | mound and bubble dumps (tour) |
| `export-solid` | Export a solid STL | Design | Solve and study | Basic | 5 | none | 25 | `gas-in-tank.evfd` (tour) |
| `editor-first-datafile` | Complete a cube datafile | Editor | Datafiles | Basic | 8 | none | 6 | current lesson |
| `editor-repair` | Diagnose and repair a datafile | Editor | Datafiles | Intermediate | 8 | `editor-first-datafile` | 6 | current lesson |
| `editor-nav` | Outline, math view and find | Editor | Datafiles | Basic | 6 | none | 61 | `fe/mound.fe` |
| `constraints` | Write constraints and energy integrals | Editor | Physics by hand | Advanced | 15 | `editor-first-datafile` | 61 | `fe/mound.fe` with blanks |
| `quantities` | Named quantities and methods | Editor | Physics by hand | Advanced | 12 | `constraints` | 61 | `fe/mound.fe` |
| `agent` | Work with the agent | Agent | Agent and research | Basic | 6 | none | 66 | `fixtures/cube.fe` |
| `research` | Research projects and evidence | Agent | Agent and research | Advanced | 12 | `agent`, `sweep` | 66 | temporary research project |

### Problems

| Id | Title | Workspace | Group | Level | Min | Before this | Card | Practice source |
|---|---|---|---|---|---|---|---|---|
| `sessile` | Drop on a flat plate | Design | Drops | Basic | 10 | `tube-first-step` | 34 | template `01-sessile-drop` |
| `pendant` | Hanging drop and when it falls | Design | Drops | Intermediate | 14 | `sessile`, `stability` | 35 | template `02-pendant-drop` |
| `inclined` | Drop on a tilted plate | Design | Drops | Intermediate | 12 | `sessile` | 62 | template `03-inclined-drop` |
| `spinning` | Spinning ring of liquid | Evolve | Drops | Advanced | 12 | `spin` | 65 | new datafile |
| `bridge` | Liquid bridge between plates, rods or spheres | Design | Bridges and joints | Intermediate | 12 | `sessile` | 35 | templates `05`, `06`, `07` |
| `solder` | Solder joint | Design | Bridges and joints | Intermediate | 12 | `bridge` | 62 | template `08-solder-column` |
| `p5-elliptic` | End drop in an elliptic tube | Design | Tubes and channels | Intermediate | 25 | `tube-first-step` | 6 | current lesson |
| `aae518` | Project 5 course | Design | Tubes and channels | Advanced | 60 | `p5-elliptic` | 6 | current lesson |
| `channel` | Capillary channel | Design | Tubes and channels | Intermediate | 14 | `sessile` | 63 | `fe/channel-stadium.fe` |
| `corner` | Liquid in a corner | Design | Tubes and channels | Advanced | 12 | `channel` | 63 | new wedge design |
| `tank` | Propellant tank at low gravity | Design | Tanks | Intermediate | 16 | `tank-form` | 36 | template `09-tank-ring` |
| `vanes` | Tank with vanes | Design | Tanks | Advanced | 18 | `tank` | 64 | template `15-zero-vane-tank` |
| `bubble` | Bubble in a tank | Design | Tanks | Intermediate | 12 | `tank` | 64 | `gas-in-tank.evfd` |
| `catenoid` | Soap film between two rings | Evolve | Films and foams | Basic | 10 | none | 34 | `fe/cat.fe` |
| `double` | Two or more bubbles | Evolve | Films and foams | Intermediate | 10 | `evolve-first-run` | 65 | template `12-double-bubble` |
| `foam` | Periodic foam | Evolve | Films and foams | Advanced | 14 | `double` | 65 | `fe/twointor.fe` |
| `layers` | Two liquids in layers | Design | Drops | Intermediate | 12 | `sessile` | 62 | template `10-two-layer` |

### Fix guides

| Id | Title | Workspace | Group | Level | Min | Before this | Card | Practice source |
|---|---|---|---|---|---|---|---|---|
| `fix-up` | Energy goes up or the surface jumps | Evolve | Evolve | Basic | 3 | none | 31 | new model with the fault |
| `fix-vol` | Volume does not hold | Evolve | Evolve | Basic | 3 | none | 31 | new model with the fault |
| `fix-spike` | Spikes or slivers in the mesh | Evolve | Evolve | Basic | 3 | none | 31 | new model with the fault |
| `fix-hess` | Hessian step fails or makes it worse | Evolve | Evolve | Basic | 3 | none | 32 | new model with the fault |
| `fix-refine` | The answer changes when I refine | Evolve | Evolve | Basic | 3 | none | 32 | new model with the fault |
| `fix-load` | A datafile will not load | Editor | Editor | Basic | 3 | none | 32 | new model with the fault |
| `fix-gen` | A design will not generate | Design | Design | Basic | 3 | none | 33 | new model with the fault |
| `fix-wall` | Liquid passes through a wall | Design | Design | Basic | 3 | none | 33 | new model with the fault |

### Topics

| Id | Title | Order |
|---|---|---|
| `start` | Start here | evolve-first-run, evolve-predict, evolve-transfer, design-tour, tube-first-step, sessile |
| `fluids` | Fluid models in Design | sketch, solid, fluid, loads, mesh-target, sweep, results |
| `studies` | Forms, studies and export | tank-form, cavity, spin, mesh-target, limit, study-family, sequences |
| `trust` | Results you can trust | converge, refine, fix-refine, stability, hessian-step, eigenmodes |
| `files` | Datafiles by hand | editor-first-datafile, editor-repair, editor-nav, constraints, quantities, console |
| `limits` | Stability and limits | stability, pendant, corner, catenoid, limit, regime |
| `lowg` | Low-gravity tanks | tank, loads, bubble, vanes, limit |
| `auto` | Agents and research | agent, console, sweep, research |
