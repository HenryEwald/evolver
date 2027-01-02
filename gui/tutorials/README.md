# Writing a guided tutorial

A lesson is one UTF-8 JSON file. It can use modules from other files in the
same folder, so copy the whole folder when you share a lesson. Open it with
Help > Tutorials > Open lesson file. The file is checked completely before the
lesson starts. Each problem is listed in the Tutorial dock with the file,
module, step and field it is in.

You do not have to write JSON: the tutorial maker writes the same file (see
"Make a lesson with the tutorial maker"). To write one by hand, copy
`design-tour.json`, give it a new `id`, and edit the text.

## Make a lesson with the tutorial maker

Learn > My tutorials > Make one opens the maker (D-297). The user guide section
"Make a tutorial" explains each field. What an author of this folder needs:

- The maker writes format version 3. A saved tutorial is a folder in the
  tutorials folder of the user's local data, `library/<id>/`, with `lesson.json`
  and its datafiles. An unfinished one is saved also and listed as such.
- Copy to my tutorials makes an editable copy of a bundled lesson, with its
  modules written out as steps of the lesson. It gets an `id` of its own.
- Share writes a `.evtutorial` file: one JSON file with the lesson and its files
  (`gui/learn/package.h`).
- To bundle a tutorial made there, copy its folder here, choose the `id`, and
  do what "Format version 3" says about `files.cmake` and `topics.json`. Then
  add a walk in the real window (`gui/verify_learnwalk.cpp`).

These fields have no form. Write them in the file afterwards: `icon`,
`tools`, `problems`, `offer_on`, `skip_if`, `annotations`, `card.placement`,
`try.checkpoint`, and shared module files. The maker keeps a field it has no form for.

| Category | Steps that work well | Clicks, with the test |
| --- | --- | --- |
| `tool` | read, action, quiz, recap | 48 |
| `problem` | read, a recorded action, predict, try, recap | 61 |
| `fix` | read, repair, recap | 42 |

The clicks are those of route `learn-maker` (`gui/verify_learnwhole.cpp`), which
makes, plays and saves these three from an empty start; it writes `clicks.txt`.

## The coach and the Lesson panel

A lesson plays in the coach (D-251): a card beside the step's target, a ring
around the target and a dimmed window. The card shows `STEP n OF m`, the step's
kind, its title and text, the activity (choices, fields, criteria), a feedback
strip and the step's actions. The ring and the card move only after the target
has held still for two frames, and glide in 180 ms unless motion is reduced
(Preferences, the system setting, or `EVOLVER_TUTORIAL_REDUCE_MOTION=1`). A step
in another workspace rings that workspace's button and offers Go to it; the
lesson never switches workspace by itself. The lesson chip in the workspace bar
opens the lesson map, where any earlier step can be reviewed. Pause and a
command that is still running collapse the card to a pill in the lower right
corner (Resume, or Stop). Ctrl+Alt+T focuses the card; Enter runs its primary
action, Alt+Left goes back and Esc pauses.

Window > Panels > Tutorial panel shows the same lesson in the dock instead (for authors,
screen readers, or by preference). The panel and the card read the same
session, so a lesson needs nothing special for either.

## Lesson file

```json
{
  "format_version": 1,
  "kind": "evolver-tutorial",
  "id": "my-lesson",
  "title": "Shown in the dock and the Help menu",
  "summary": "One sentence.",
  "objective": "What the learner can do afterwards.",
  "requires": "What starting the lesson does, e.g. replaces the live model.",
  "result": "What the learner has at the end.",
  "practice": {"model": "fixtures/cube.fe"},
  "modules": ["intro", "common.json#workspace.orient"],
  "library": { "intro": { "...": "a step or a module" } }
}
```

- `format_version` is 1, 2 or 3 (see Format version 2 and 3 below). `id` uses letters,
  digits, `.`, `_` and `-`.
  Saved progress is stored under this id.
- `practice.model` is optional. It is resolved relative to the lesson file.
  Start copies it to the learner's data folder and opens the copy in the live
  session. The original is never changed.
- `practice.design` is optional: a fluid design (`.fe` with its design block, or
  `.evfd`). Start copies it to the learner's data folder and opens the copy in
  Design, with the usual prompt if the Design document has unsaved changes.
  Nothing is loaded into the engine.
- `practice.files` is optional: sample files the learner opens by hand, inside
  the lesson's folder. Start copies them to the same relative paths beside the
  practice model or design. `sequences/lesson.json` uses it.
- `modules` lists the lesson's steps in order. A plain name refers to this
  file's `library`. `file.json#name` refers to another file's library,
  relative to the file that names it. One module can be used more than once.
  Reference cycles are refused.

## Steps and modules

A library entry is either a step or a module with `"steps"`. Each item in
`steps` is an inline step (give it an `id`) or a reference to another module.

| Field | Meaning |
| --- | --- |
| `title`, `text` | Required. One instruction per step. |
| `workspace` | `Evolve`, `Editor` or `Design`. The dock offers to open it. |
| `target` | The control to outline, from the catalog below. |
| `complete` | Required. The event that completes the step (see below). |
| `tag` | Shorthand for one annotation on the target: `"Label · text"`. |
| `exercise` | An Editor fill-in exercise (see below). |
| `annotations` | Tags on any catalog target: `target`, `label`, `text`, `placement` (`auto`, `right`, `left`, `above`, `below`). |
| `hints` | A list shown one at a time on request. Start with a concept, not the answer. |
| `solution` | The worked answer behind Show solution. |
| `success` | Shown after the step completes: explain what the learner just saw. |
| `requires` | `"model"`: the action only counts with a live model loaded. |
| `manual` | A page of the local manual, `"single.htm#g"` or `{"page": "datafile.htm#edges section", "label": "the edges section"}`. Offered after the first hint (see Progressive help). |
| `predict` | A Predict, run, explain activity (see below). Completes on `prediction.explained`. |
| `challenge` | An independent challenge (see below). Completes on `challenge.completed`. |
| `kind` | Version 2, required there: `read`, `tour`, `quiz`, `blank`, `action`, `predict`, `repair`, `challenge` or `recap`. |
| `stops` | Version 2, `tour`: the stops, each `{target, title, text, annotations}`. |
| `quiz` | Version 2, `quiz`: a quiz in the coach card (see Format version 2). |
| `card` | Version 2: hints for the coach card, `{placement, width}`. `placement` is `auto`, `right`, `below`, `left`, `above` or `inside-tr`; `width` 300-420. |
| `scrim` | Version 2: `dim` (default), `block` (clicks outside the ringed target are swallowed; used for tours and hotspots) or `none`. |
| `agent_hints` | Version 2, optional: a list of hints for an attached agent (D-258), conceptual first. The learner never sees them; `tutorial_state` returns them and the agent should prefer them to its own wording. |

Unknown fields are errors, so a misspelt field is caught before the lesson starts.

## Events

| Event | Completes when |
| --- | --- |
| `continue` | The learner chooses Continue. |
| `target.activated` | The learner triggers the step's target: a click, its menu item or its shortcut. |
| `target.changed` | The learner commits a new value in the step's target: a choice in a list, a click on a tick box, Enter or leaving the field for a number or text, or a slider let go. A change made by the program, or a value put back to the one at step start, does not count. |
| `workspace.Evolve`, `workspace.Editor`, `workspace.Design` | That workspace is shown. |
| `model.loaded` | A model load sent during the step succeeds. |
| `engine.commandSucceeded` | Any command sent during the step finishes without error. |
| `engine.stepSucceeded` | A one-iteration command (`g`, `g 1`, `go 1`, Step, F10) finishes without error. |
| `engine.runSucceeded` | A multi-iteration `g n` or `go n` (Run, F5) finishes without error. |
| `evolve.appliedDocumentShown` | Apply and open Evolve loads the document and shows Evolve. |
| `exercise.passed` | The step's exercise check passes and the learner chooses Continue. |
| `design.detachedDocumentOpened` | Detach opens the lesson's practice design as an Editor document. Needs `practice.design`. |
| `evolve.appliedPracticeShown` | Apply and open Evolve loads the last checked exercise copy, unchanged since its check, and shows Evolve. Needs an earlier exercise. |
| `engine.refineSucceeded` | A whole-mesh refine (Refine, Ctrl+R, `r`) finishes without error. |
| `prediction.explained` | A run sent after the learner records a prediction matches it, and the learner chooses Continue. Needs `predict`. |
| `challenge.completed` | Every operation of the step's `challenge` succeeds, in order, during the step. Needs `challenge`. |
| `tour.finished` | Version 2: the learner chooses Next on the tour's last stop. Needs `stops`. |
| `quiz.passed` | Version 2: the learner's answer is correct and the learner chooses Next. Needs `quiz`. |

An engine event counts only for a command sent while the step is current and
the lesson is not paused. Apply events count only for an Apply begun during the
step. A failed command leaves the step open and tells the
learner.

## Format version 2

Version 2 (D-251) adds the coach card's activities. It is additive: every
version 1 file keeps loading, and a version 1 file that uses a version 2 field
(`kind`, `stops`, `quiz`, `card`, `scrim`, `try`, `agent_hints`) is refused with the field named and
"needs format_version 2". Module files keep their own version, so a version 2
lesson can use the version 1 modules in `common.json`.

Every version 2 step names its `kind`. A version 1 step gets one from its
fields: an exercise is `blank` (or `repair` with `repair`), `predict`,
`challenge`, `continue` is `read`, and anything else is `action`.

| Kind | Holds | Completes on |
| --- | --- | --- |
| `read` | Text only. | `continue` (the default). |
| `tour` | `stops`, at least one. The ring follows the current stop. | `tour.finished` (the default). |
| `quiz` | `quiz`. | `quiz.passed` (the default). |
| `blank`, `repair` | `exercise`. | `exercise.passed`. |
| `action` | A `target` and an outcome event. | That event. |
| `predict`, `challenge` | `predict` or `challenge`. | `prediction.explained` or `challenge.completed`. |
| `recap` | Text; the card adds the mastery list. | `continue` (the default). |

A tour:

```json
{
  "kind": "tour", "workspace": "Design", "title": "The Design workspace",
  "text": "Five stops through the controls you will use.",
  "stops": [
    {"target": "design.browser", "title": "Browser", "text": "Lists the design's features."},
    {"target": "design.properties", "title": "Properties", "text": "Edits the selected feature.",
     "annotations": [{"target": "design.ribbon", "label": "Ribbon"}]}
  ]
}
```

A quiz. `type` is `single` (exactly one choice is correct), `multi` (at least
one), `numeric` (`answer` and `tolerance` greater than 0, optional `units` and
`feedback` for expected wrong values) or `hotspot` (`target` and `regions`,
exactly one correct; the regions of `evolve.viewport` are `contact-line`,
`free-surface` and `wall`). Each wrong choice or region may explain itself;
`explanation` is shown with Correct. Reveal answer marks the step assisted.

```json
{
  "kind": "quiz", "workspace": "Design", "title": "Perimeter fixed",
  "text": "The perimeter stays 2π.",
  "quiz": {
    "type": "single", "question": "As AR rises from 1.1 to 1.5, b gets",
    "choices": [
      {"text": "longer", "feedback": "With a fixed perimeter, a longer a needs a shorter b."},
      {"text": "shorter", "correct": true},
      {"text": "stays 1"}
    ],
    "explanation": "b = 0.79206 at AR 1.5."
  }
}
```

```json
{
  "kind": "quiz", "workspace": "Evolve", "title": "Lref",
  "text": "Lref = √(a·b) with a = 1.18809 and b = 0.79206.",
  "quiz": {
    "type": "numeric", "question": "What is Lref?", "answer": 0.97007, "tolerance": 0.001,
    "feedback": [{"value": 0.941, "text": "That is a·b. Lref is its square root."}]
  }
}
```

## Format version 3

Version 3 (D-297) adds the Learn metadata. Every field is optional, so version 1
and 2 files load unchanged; a file that uses one is refused unless it says
`"format_version": 3`. A version 3 step needs `kind`, as in version 2.

| Field | On | Value |
| --- | --- | --- |
| `category` | lesson | `tool`, `problem` or `fix` |
| `group` | lesson | Section heading on its page, such as `Hessian and stability` |
| `icon` | lesson | A `Theme::icon` name |
| `level` | lesson | `basic`, `intermediate` or `advanced` |
| `minutes` | lesson | Whole number, 1 to 120 |
| `skills` | lesson | Skill ids it teaches |
| `tools` | lesson | Help catalog ids it teaches |
| `problems` | lesson | Problem tutorial ids it prepares for |
| `prerequisites` | lesson | Lesson ids to take first |
| `runs_on` | lesson | `practice`, `own` or both; `["practice"]` by default. `own` is the open design for a lesson with `practice.design`, or with no practice file and Design as the first workspace a step names; otherwise the open model |
| `offer_on` | lesson, `category` `fix` | `[{"source": S, "match": REGEX}]`; `S` is `engine-error`, `engine-warning` (offered in a notice, once for each command), `load-error` (a failed model load), `editor-problem` or `design-check`. The regular expression is matched against the notice's own text; the first guide in index order that fits is offered as "Fix guide" |
| `skill` | step | The skill that completing the step shows |
| `recorded` | step | `true` while the text is as the tutorial maker's recorder wrote it. The maker removes it when the text is edited; the player ignores it |
| `skip_if` | step or module with `steps` | Skill ids; when the learner knows all of them, the player offers to skip the step, or on its first step the whole module. Refused where later steps need the result: a step with a prediction or checkpoint, one that opens a document or model, and an exercise whose copy is applied later |

To bundle a lesson, list its files in `files.cmake` and put its id in its topic
in `topics.json`. That file also holds the topics, the page order of the groups,
the text of each skill, and `synonyms`: groups of phrases that mean the same to
Learn search. A topic names a lesson that is not written yet under
`planned`; move the id to its place in `lessons` when the lesson exists. The unit
suite `learnIndex` fails on an unknown skill, control, prerequisite or lesson id.

Version 3 also accepts `control:ID` wherever a target goes: any control of the
help catalog (`gui/help/controls.json`) by its id, such as
`control:evolve.solverConjGradBox`. The control must be in the step's workspace
or be global. `target.activated` needs a control whose catalog `act` is
`trigger`; `target.changed` needs one that is set, toggled or selected.
When the control is not on screen and Show target cannot raise it, as in a
closed dialog, the card shows "How to reach it" with the catalog's `how` text
and rings the control once its window opens.

Version 3 shows live values in a step's `text`, `success` (or `feedback`) and a
stop's `text`:

- `{value:EXPRESSION}` uses the expression grammar of `try` criteria. A single
  path shows the engine's own text, an expression its result to 10 digits.
- `{value:EXPRESSION|DIGITS}` rounds to 1 to 15 significant digits:
  `The energy is {value:total_energy|4}.`
- A value that is not published shows as `not available`. The text is updated
  after each published state.

## Editor exercises

A step with an `exercise` is done in the Editor and completes on
`exercise.passed`: the learner's Check answer passes, then the learner chooses
Continue. Starting the step writes a practice copy of the template into the
learner's data folder and opens it in the Editor. The original is never changed.

```json
"exercise": {
  "document": "fixtures/cube-exercise.fe",
  "explanation": "Shown with Correct.",
  "blanks": [
    {"id": "dim", "label": "Embedding dimension",
     "check": {"type": "integer", "accept": [3]},
     "feedback": [{"answer": "2", "text": "Why 2 is not right."}],
     "explanation": "Shown with Correct.", "solution": "3"},
    {"id": "volume", "label": "Body volume", "check": {"type": "engine"}, "solution": "1"}
  ],
  "engine": [
    {"value": "bodies[1].target_volume", "equals": 1, "tolerance": 1e-12,
     "blank": "volume", "wrong": "The engine reads {value}."}
  ]
}
```

- The template marks each blank with `{{blank:ID}}` where the answer goes. Every
  blank needs exactly one marker. The markers are removed from the practice copy,
  so the learner sees ordinary source with empty slots. Answers, feedback and
  prompts stay in the lesson.
- Checkers: `integer` accepts whole numbers in `accept`. `token` accepts any
  spelling in `accept`, with `case` (`sensitive` or `insensitive`) and
  `whitespace` (`trim`, `collapse`, `ignore` or `exact`). `engine` defers the
  blank to the `engine` checks.
- An `engine` check loads the learner's text in a disposable engine and reads
  a published state value: a field (`space_dimension`), a nested field
  (`counts.facets`), or a list entry by ordinal, id or name
  (`bodies[1].target_volume`, `parameters[radius].value`). The value passes when
  it is within the absolute `tolerance` of `equals`. A body `volume` that the
  engine reports as not current cannot be checked. Use `target_volume` for a fixed
  volume.
- `feedback` explains expected wrong answers. It is matched with the blank's
  own whitespace and case rule, and also applies to `engine` blanks.
- Show solution lists each blank's `solution` unless the step has its own
  `solution`.
- `"document": "detached"` builds the exercise from the source an earlier
  `design.detachedDocumentOpened` step opened. It needs `edits`: each is
  `{"find": "regular expression", "replace": "text"}`, the expression is
  matched per line (`^` and `$` are line ends) and must match exactly once, and
  the replacements carry the `{{blank:ID}}` markers. Edits also work on a fixture
  template.
- A step's `target` and annotation targets may be `blank:ID`. The tag follows the
  blank as the learner types and scrolls.

### Choice blanks and card blanks (version 2)

A blank can offer its answers in a drop-down: add `choices`, a list of at
least two strings, to the blank. The drop-down sits in the blank's slot in the
Editor; choosing writes the text into the practice copy through the editor, as
one Undo step, and the blank's own `integer` or `token` check judges it. At
least one choice must be an accepted answer.

```json
{"id": "gap", "label": "gap_constant", "choices": ["0", "1"],
 "check": {"type": "token", "accept": ["1"]},
 "feedback": [{"answer": "0", "text": "The straight contact-line edges cut across the curved wall."}]}
```

A card blank puts a sentence or formula with slots in the coach card, for an
idea that does not belong in a source file. It is a quiz of type `blank`:
`text` holds `{{blank:ID}}` markers and `blanks` the slots, with `integer` or
`token` checks (no engine checks). Empty and invalid slots are reported first,
then wrong ones, left to right.

```json
{"kind": "quiz", "title": "Scale the energy", "text": "Energies are compared without units.",
 "quiz": {"type": "blank", "question": "Complete the scaling", "text": "E* = E / {{blank:len}}^2",
          "explanation": "Lref = sqrt(a b) makes E* independent of the tube's size.",
          "blanks": [{"id": "len", "label": "the length scale", "check": {"type": "token", "accept": ["Lref"]}}]}}
```

## Try it yourself (version 2)

A `try` step states a goal and the criteria that measure the learner's own
result. Check my result reads only what the engine has published (protocol v1
state values) and the open Design document; the tutorial sends nothing. A value
that is not published, or a body volume the engine marks as not current, gives
"could not check", never a pass.

```json
{"kind": "try", "workspace": "Evolve", "title": "Lower the energy", "text": "Run 10 iterations.",
 "target": "evolve.consoleInput", "solution": "go 10",
 "try": {"goal": "Run until the energy is below 5.2.", "checkpoint": "seed",
         "criteria": [{"label": "E < 5.2", "value": "total_energy", "below": 5.2, "wrong": "The energy is {value}."},
                      {"label": "a run finished", "event": "engine.runSucceeded"}]}}
```

- A value criterion has `value`, an expression over published value paths
  (`total_energy`, `bodies[1].volume`, `parameters[aa].value`) with `+ - * / ^`,
  unary minus, parentheses and `sqrt`, and `equals` with `tolerance`, or `below`
  or `above`. A `design:` path reads the Design document:
  `design:parameters.AR` reads the expression as typed and
  `design:parameterValues.AR` reads its numeric value using the Design evaluator.
  `design:openChains` and `design:closedProfiles` count sketch chains and regions.
  `design:extrusions` and `design:revolutions` count unsuppressed solids made
  from closed profiles with positive volume.
  `design:liquid.NAME` reads the fluid assigned to an active liquid feature.
  `design:wallAngle.WALL.FLUID` evaluates the wall contact angle in degrees.
  `design:uniformGravity` reads the enabled gravity magnitude and
  `design:accelerationModel` reads the field selection.
  `design:stepReferences` counts STEP references in millimetres and
  `design:convertedWalls` counts active walls linked to a reference.
  `design:activeShape` reads the only unsuppressed starting shape and
  `design:features.NAME.suppressed` reads a feature's state. `design:checks.errors`,
  `design:checks.warnings` and `design:checks.CODE` count the rows of Design's
  Checks. Results of the panels:
  `design:limitSearch.*`, `design:limitFamily.*`, `design:sequence.*`, `design:stability.*`, `design:report.*`,
  `design:sweep.*` and `design:regimeMap.*`; also `design:agent.*` and `design:research.*`
  for the attached agent and the open research project; all listed
  in `gui/tutorial/designvalue.h`. Give `text` to
  compare a string.
- An event criterion has `event` (an outcome seen during the step) and an
  optional `command` pattern, such as `^\\s*fluid_solve\\b`.
- `wrong` is shown when a criterion fails, with `{value}` replaced by the
  measured value; `source` notes where a reference value comes from.
- `checkpoint` names one of the lesson's `checkpoints` (name to fixture,
  relative to the lesson file). After a failed check, Retry from the checkpoint
  opens a fresh copy of it, as Start does, and values from before that copy is
  published do not count.
- Show me rings the control and, for `evolve.consoleInput` or `evolve.console`,
  types the step's `solution` into the console input without sending it. It
  counts as help in the recap.
- A Design edit clears a result that read the document before it (and fires
  `design.valueChanged`).

## Practice activities

### Predict, run, explain

```json
"predict": {
  "value": "total_energy", "label": "Total energy",
  "question": "After ten iterations, the total energy...",
  "choices": ["decrease", "increase", "unchanged"],
  "tolerance": 1e-9, "run": "engine.runSucceeded",
  "explain": {"decrease": "Why it fell.", "unchanged": "Why it would not move."},
  "discussion": "What to think about after a wrong prediction."
}
```

- The learner chooses a direction and Record prediction. A run sent before that
  does not count, and the dock says so. The run itself is the learner's
  ordinary Run, Step or console command (`run` names which one counts;
  `engine.commandSucceeded` counts any command, such as Refine).
- `value` is a published state value (as in engine checks). The dock reads it
  from the snapshot the engine published before the run and the first one after
  it, and quotes both strings. The lesson never sends `print` or `recalc`.
  A change of at most `tolerance` (absolute) counts as `unchanged`.
- `digits` (1 to 15) in place of `tolerance` counts a change of at most half a unit
  in that significant digit of the value before the run as `unchanged`. Use it in a
  lesson that runs on the learner's own model.
- A matching prediction shows the comparison and `explain` for the direction
  the engine reported, then Continue. A wrong one shows `discussion` and
  Predict again; the step is not done until a run matches. Reveal answer shows
  the step's `solution`.
- `retry` is `fresh` (the default): Predict again reopens a fresh copy of the
  lesson's practice model, because the run already changed it. Use `same` when
  the result does not depend on the model's state, as for a refine.
- The step is in Evolve and needs a model.

### Diagnose and repair

An exercise with `repair` and no blanks: the practice copy is the fixture as it
is, with a fault you wrote into it.

```json
"exercise": {
  "document": "fixtures/cube-repair.fe",
  "repair": {"problem": "vertex 9.*not defined", "explanation": "Shown when it loads."},
  "engine": [{"value": "counts.bodies", "equals": 1, "tolerance": 0}]
}
```

- Show the problem selects the first Editor Problems entry whose message
  matches `problem` (a case-insensitive regular expression) and goes to its
  line. The entry comes from the Editor's own checks and preview engine.
- Check repair loads the learner's text in the disposable engine. It passes when
  the engine accepts it and every `engine` check holds. Otherwise the dock
  quotes the engine's first error.
- `repair.solved` may name the file without the fault. The tutorial maker checks
  with it; the learner never sees it.

### Independent challenge

```json
"challenge": {"operations": [
  {"event": "model.loaded", "label": "Open a fresh practice cube"},
  "engine.refineSucceeded",
  {"event": "engine.runSucceeded", "iterations": 10, "label": "Run ten iterations"}
]}
```

- A challenge step has no `target`, `tag` or `annotations`: nothing is
  outlined. Put the guidance in `hints`.
- Each operation must succeed in order during the step. Step and Iterations
  toward `iterations` together. A model load starts the sequence again (with a
  practice model, only a load of the practice copy counts). A listed operation
  out of order, such as a second refine, resets it with the reason. Other
  commands are ignored.
- Operations: `model.loaded`, `engine.refineSucceeded`, `engine.stepSucceeded`,
  `engine.runSucceeded`, `engine.commandSucceeded`.

## Progressive help and the recap

Help comes in stages: Hint (one at a time), then the step's `manual` link, then
Show solution (Reveal answer on an exercise or a prediction). The manual link
appears after the first hint, or at once when the step has no hints. There are
no timers or penalties.

The closing recap lists every step as done independently, with a hint, with the
manual, with the solution or with the answer revealed (the strongest help used),
and notes retries after a wrong prediction or a failed try. A quiz answered in
more than one try says how many. Show me counts as "with help". A last line
sums up by workspace: "Design 2/2 on your own · Evolve 3/3, one hint". Progress
saved by an older build reads as "with help".

### Ask agent (D-258)

The coach card's header and the Lesson panel have **Ask agent**. It opens the
Chat tab of the Agent dock with the lesson and the step as context. An attached
agent reads the step with `tutorial_state`: lesson and step, kind, target,
attempts, last outcome, checkpoints, the quiz prompt and options (never which
option is correct), and the step's `agent_hints`. When the agent gives real
help it calls `tutorial_note` with `kind: "help_used"`, which counts as Show me
in the recap. The agent never completes a step: it may not press Continue, the
card's main action, Check answer, a quiz or prediction choice, or the step's
own target while the lesson runs.

## Author tools

- **Help > Tutorials > Validate and preview lesson...** opens a lesson file for
  its author. Problems are listed with the file, module, step and field.
  Validate again rereads the files after you save them. Choose a step and
  Preview from this step: the lesson's practice model or design is opened as
  for Start and the lesson begins at that step. A preview saves no progress.
  A step that depends on an earlier one (a detached exercise, an Apply of a
  checked copy) says what it is missing.
- **Help > Tutorials > Author catalog** lists every target id with its control
  name and workspace, every event and every checker.
- `tutorial.schema.json` beside this file is a JSON Schema (2020-12) for lesson
  and module files, for editors that check JSON as you type. It is generated
  from the same catalog as the loader; the loader also checks what a schema
  cannot (files exist, references resolve, no cycles, blank markers).
- Ctrl+Alt+T moves keyboard focus into the coach card (or the Tutorial panel),
  to the next thing to do: the choices of an unanswered question, else the main
  action. With no tutorial open it goes to the tutorial maker. Tab moves between its buttons; Space presses one.

## Build a lesson from modules and a fixture

A second author needs no C++ change for the targets, events and checks in the
catalog. Put the lesson, its shared modules and its fixtures in one folder:

```text
box-lesson/
  lesson.json
  modules.json
  fixtures/box.fe
  fixtures/box-exercise.fe
```

`modules.json` holds steps any lesson can reuse:

<!-- example: box-lesson/modules.json -->
```json
{
  "format_version": 1,
  "kind": "evolver-tutorial-modules",
  "library": {
    "orient": {
      "title": "Find the workspaces",
      "text": "Evolve runs the live surface, Editor edits datafiles and Design builds fluid models.",
      "target": "workspace.bar",
      "complete": "continue",
      "annotations": [
        {"target": "workspace.evolve", "label": "Evolve", "text": "The live engine session."},
        {"target": "workspace.editor", "label": "Editor", "text": "Datafiles and scripts."}
      ]
    }
  }
}
```

`fixtures/box.fe` is the practice model, a box of volume 2:

<!-- example: box-lesson/fixtures/box.fe -->
```text
// box.fe: a 2 x 1 x 1 box of fixed volume
vertices
1 0 0 0
2 2 0 0
3 2 1 0
4 0 1 0
5 0 0 1
6 2 0 1
7 2 1 1
8 0 1 1
edges
1 1 2
2 2 3
3 3 4
4 4 1
5 5 6
6 6 7
7 7 8
8 8 5
9 1 5
10 2 6
11 3 7
12 4 8
faces
1 1 10 -5 -9
2 2 11 -6 -10
3 3 12 -7 -11
4 4 9 -8 -12
5 5 6 7 8
6 -4 -3 -2 -1
bodies
1 1 2 3 4 5 6 volume 2
```

`fixtures/box-exercise.fe` is the same box as an exercise template, with two
blanks:

<!-- example: box-lesson/fixtures/box-exercise.fe -->
```text
// box-exercise.fe: the box, with its dimension and volume left out
SPACE_DIMENSION {{blank:dim}}
vertices
1 0 0 0
2 2 0 0
3 2 1 0
4 0 1 0
5 0 0 1
6 2 0 1
7 2 1 1
8 0 1 1
edges
1 1 2
2 2 3
3 3 4
4 4 1
5 5 6
6 6 7
7 7 8
8 8 5
9 1 5
10 2 6
11 3 7
12 4 8
faces
1 1 10 -5 -9
2 2 11 -6 -10
3 3 12 -7 -11
4 4 9 -8 -12
5 5 6 7 8
6 -4 -3 -2 -1
bodies
1 1 2 3 4 5 6 volume {{blank:volume}}
```

`lesson.json` uses the shared module, a prediction on the practice model and
the exercise:

<!-- example: box-lesson/lesson.json -->
```json
{
  "format_version": 1,
  "kind": "evolver-tutorial",
  "id": "box-lesson",
  "title": "A box of volume 2",
  "summary": "Predict how a box relaxes, then write its volume.",
  "objective": "Predict an energy change and declare a body volume.",
  "requires": "Starting opens a practice copy of box.fe in the live session.",
  "result": "A relaxed box and a completed datafile.",
  "practice": {"model": "fixtures/box.fe"},
  "modules": ["modules.json#orient", "relax", "write"],
  "library": {
    "relax": {
      "workspace": "Evolve",
      "title": "Predict one iteration",
      "text": "Record what you expect, then choose Step (F10).",
      "target": "evolve.step",
      "complete": "prediction.explained",
      "predict": {
        "question": "After one iteration, the total energy...",
        "choices": ["decrease", "increase"],
        "run": "engine.stepSucceeded",
        "explain": {"decrease": "An iteration moves the vertices down the area gradient while the volume holds at 2."},
        "discussion": "Gradient descent moves the surface so that its area falls. Predict again and step once more."
      },
      "hints": ["The energy is the area of the box. Does a box have the least area for its volume?"],
      "manual": "single.htm#g",
      "solution": "It decreases."
    },
    "write": {
      "title": "Write the box's volume",
      "text": "Fill in the dimension and the volume, then choose Check answer.",
      "target": "blank:volume",
      "complete": "exercise.passed",
      "exercise": {
        "document": "fixtures/box-exercise.fe",
        "blanks": [
          {"id": "dim", "label": "Dimension", "check": {"type": "integer", "accept": [3]}, "solution": "3"},
          {"id": "volume", "label": "Volume", "check": {"type": "engine"}, "solution": "2"}
        ],
        "engine": [{"value": "bodies[1].target_volume", "equals": 2, "tolerance": 1e-12, "blank": "volume"}]
      },
      "hints": ["The box is 2 long, 1 wide and 1 high."]
    }
  }
}
```

Open `lesson.json` with Validate and preview lesson, fix anything it lists, and
preview each step. The `--verify-tutorial-author` route builds this folder from
the blocks above and replays it with the keyboard only.

## Catalog

Generated from `tutorial/lesson.cpp`; the `tutorialSchema` unit suite checks
that this listing, the schema and the loader agree.

<!-- catalog:begin -->
```text
Targets (id | workspace | control | label | description)
  workspace.bar | any | workspaceBar | Workspace bar | Switches between Evolve, Editor and Design.
  workspace.evolve | any | workspaceEvolve | Evolve | Opens the Evolve workspace.
  workspace.editor | any | workspaceEditor | Editor | Opens the Editor workspace.
  workspace.design | any | workspaceDesign | Design | Opens the Design workspace.
  workspace.lessonChip | any | workspaceLessonChip | Lesson chip | Shows the open lesson and its progress in every workspace; opens the lesson map.
  search.actions | any | ribbonSearch | Search actions | Finds any operation by name (Ctrl+Shift+A).
  evolve.viewport | Evolve | modelViewport | Viewport | Shows the live surface the engine published.
  evolve.step | Evolve | stepAction | Step | Runs one iteration (F10).
  evolve.run | Evolve | runAction | Run | Runs the number of iterations beside it (F5).
  evolve.runCount | Evolve | runCount | Iterations | The iteration count Run uses.
  evolve.stop | Evolve | stopAction | Stop | Requests a safe stop (Shift+F5).
  evolve.modelTree | Evolve | model | Model tree | Lists the bodies, constraints and quantities.
  evolve.inspector | Evolve | inspector | Inspector | Shows the published engine values.
  evolve.console | Evolve | console | Console | Sends commands to the engine.
  evolve.consoleInput | Evolve | consoleInput | Command input | Type an engine command; Enter sends it.
  evolve.history | Evolve | history | History | Records every command that was sent.
  evolve.panelRail | Evolve | evolvePanelRail | Panel rail | Opens the Evolve panels.
  evolve.openModel | Evolve | openModelAction | Open model | Loads an Evolver datafile.
  evolve.refine | Evolve | refineAction | Refine | Subdivides the whole mesh once (Ctrl+R).
  design.viewport | Design | modelViewport | Viewport | Shows the design and its generated mesh.
  design.ribbon | Design | designRibbon | Ribbon | Holds the Design tools, grouped by task.
  design.ribbonTabs | Design | designRibbonTabs | Ribbon tabs | Chooses a task: sketch, fluid, mesh, study.
  design.browser | Design | designBrowser | Browser | Lists the design's features.
  design.properties | Design | designProperties | Properties | Edits the selected feature.
  design.history | Design | designHistory | History bar | Steps back through design edits.
  design.documentStrip | Design | designDocumentStrip | Document strip | Names the design and its apply state.
  design.applyOpenEvolve | Design | ribbonApplyOpenEvolve | Apply and open Evolve | Loads the generated datafile into the live engine.
  design.study | Design | designStudyDock | Study panel | Generates, previews, applies and detaches the design's datafile.
  design.detach | Design | designStudy_detach | Detach | Opens the generated datafile as a new Editor document. (in designStudyDock)
  design.fluid | Design | designFluidDock | Fluid setup panel | Sets the fluids, gravity, tide and steady spin.
  design.mesh | Design | designMeshDock | Mesh panel | Sizes the mesh and checks it against a mesh target.
  design.results | Design | designResultsDock | Results panel | Shows reports, STL export and saved sequences.
  editor.tabs | Editor | ideTabs | Documents | The open source documents.
  editor.projectTree | Editor | ideProjectTree | Project | Files beside the current document.
  editor.applyOpenEvolve | Editor | ideApplyOpenEvolve | Apply and open Evolve | Loads this document into the live engine.
  editor.activity | Editor | ideActivity | Activity bar | Switches the Editor side panel.
  editor.problems | Editor | ideBottom | Problems | Lists the local and engine diagnostics of the current document.
  blank:ID | Editor | a blank of the step's exercise
  feature:NAME | Design | a feature of the open design
  design.parameter:NAME | Design | the Properties field of design parameter NAME (version 2)
  evolve.inspector:KEY | Evolve | the Inspector row KEY: a caption, a parameter or a row name (version 2)
  editor.line:N | Editor | line N of the lesson's practice document (version 2)
  control:ID | the entry's own | any control of the help catalog, gui/help/controls.json (version 3)
Hotspot regions of evolve.viewport (quiz.regions[].id)
  contact-line | an edge on a constraint (CONSTRAINT_EDGE), or a free-surface rim edge (valence 1 or on a boundary, not fixed)
  free-surface | a facet of the model, not a constraint surface
  wall | a constraint surface the display draws, or a fixed edge
Events (id | description)
  continue | The learner chooses Continue.
  target.activated | The learner triggers the step's target (button, menu or shortcut). Needs target.
  target.changed | The learner commits a new value in the step's target (a list, tick box, number, text or slider). Needs target.
  workspace.Evolve | The Evolve workspace is shown.
  workspace.Editor | The Editor workspace is shown.
  workspace.Design | The Design workspace is shown.
  model.loaded | A model load the learner started during this step succeeds.
  engine.commandSucceeded | A command sent during this step finishes without error.
  engine.stepSucceeded | A Step sent during this step finishes without error.
  engine.runSucceeded | A Run sent during this step finishes without error.
  evolve.appliedDocumentShown | Apply and open Evolve, chosen during this step, loads the document and shows Evolve.
  exercise.passed | The exercise check reports correct and the learner chooses Continue.
  design.detachedDocumentOpened | Detach opens the lesson's practice design as a new Editor document.
  evolve.appliedPracticeShown | Apply and open Evolve loads the checked practice copy and shows Evolve.
  engine.refineSucceeded | A whole-mesh refine sent during this step (Refine, Ctrl+R, r) finishes without error.
  prediction.explained | A run sent after the learner records a prediction matches it, and the learner chooses Continue. Needs predict.
  challenge.completed | The step's challenge operations are all observed, in order, during this step. Needs challenge.
  tour.finished | The learner chooses Next on the tour's last stop. Needs stops.
  quiz.passed | The learner's answer to the step's quiz is correct, and the learner chooses Next. Needs quiz.
  design.valueChanged | The learner commits an edit to the open Design document during this step.
  try.passed | Every criterion of the step's try passes on a check the learner asked for, and the learner chooses Next. Needs try.
Checkers (id | field | description)
  integer | exercise.blanks[].check | The blank holds a whole number listed in accept.
  token | exercise.blanks[].check | The blank holds a spelling listed in accept, with its case and whitespace rules.
  engine | exercise.blanks[].check | The blank is judged by an exercise.engine check that names it.
  engine check | exercise.engine[] | The disposable engine loads the learner's text; a published value must be within tolerance of equals.
  repair | exercise.repair | The disposable engine loads the repaired text without error; Problems offers the entry the pattern matches.
  prediction | predict | The direction of a published value across the learner's run (decrease, increase, unchanged) matches the prediction.
  challenge | challenge.operations[] | Each listed operation succeeds in order during the step; Step and Run may count iterations.
  single | quiz.type | Exactly one choice is correct; each wrong choice may explain itself.
  multi | quiz.type | Every correct choice and no wrong one is chosen.
  numeric | quiz.type | The number is within tolerance of answer; feedback names expected wrong values.
  hotspot | quiz.type | The click lands in the correct region of the quiz's target.
  blank | quiz.type | Each slot in the card's text passes its integer or token check.
  try criterion | try.criteria[] | A published value or expression is within tolerance of equals (or below, above), a Design value has the text, or an outcome was seen during the step.
```
<!-- catalog:end -->

## Targets

A Design step can pin a tag to a feature of the open design with
`feature:NAME`, the feature's name in the browser. The tag points at a visible
point of the feature and disappears while the feature is suppressed, hidden or
behind another part. Its step needs `"workspace": "Design"`.

`tutorial/lesson.cpp` (`targets()`) is the catalog (Help > Tutorials > Author
catalog shows it, and the Catalog section above lists it). Each entry maps a stable
id to the production control's object name and its workspace. Ids that start
with `workspace.` or `search.` are in every workspace. The Editor's `editor.tabs` and
`editor.applyOpenEvolve` appear once a document is open. To add a target, add
a row there, then regenerate the schema and the listing above: run
`evolver-gui-unit` with `EVOLVER_WRITE_TUTORIAL_SCHEMA=gui/tutorials/tutorial.schema.json`
and `EVOLVER_WRITE_TUTORIAL_CATALOG=<file>`, and paste that file between the
catalog markers. The `--verify-tutorial` route checks that every row resolves
to a visible control.
