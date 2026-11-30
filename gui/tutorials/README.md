# Writing a guided tutorial

A lesson is one UTF-8 JSON file. It can use modules from other files in the
same folder, so copy the whole folder when you share a lesson. Open it with
Help > Tutorials > Open lesson file. The file is checked completely before the
lesson starts. Each problem is listed in the Tutorial dock with the file,
module, step and field it is in.

The simplest way to start is to copy `design-tour.json`, give it a new `id`,
and edit the text.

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

- `format_version` must be 1. `id` uses letters, digits, `.`, `_` and `-`.
  Saved progress is stored under this id.
- `practice.model` is optional. It is resolved relative to the lesson file.
  Start copies it to the learner's data folder and opens the copy in the live
  session. The original is never changed.
- `practice.design` is optional: a fluid design (`.fe` with its design block, or
  `.evfd`). Start copies it to the learner's data folder and opens the copy in
  Design, with the usual prompt if the Design document has unsaved changes.
  Nothing is loaded into the engine.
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

Unknown fields are errors, so a misspelt field is caught before the lesson starts.

## Events

| Event | Completes when |
| --- | --- |
| `continue` | The learner chooses Continue. |
| `target.activated` | The learner triggers the step's target: a click, its menu item or its shortcut. |
| `workspace.Evolve`, `workspace.Editor`, `workspace.Design` | That workspace is shown. |
| `model.loaded` | A model load sent during the step succeeds. |
| `engine.commandSucceeded` | Any command sent during the step finishes without error. |
| `engine.stepSucceeded` | A one-iteration command (`go 1`, Step, F10) finishes without error. |
| `engine.runSucceeded` | A multi-iteration `go n` (Run, F5) finishes without error. |
| `evolve.appliedDocumentShown` | Apply and open Evolve loads the document and shows Evolve. |
| `exercise.passed` | The step's exercise check passes and the learner chooses Continue. |
| `design.detachedDocumentOpened` | Detach opens the lesson's practice design as an Editor document. Needs `practice.design`. |
| `evolve.appliedPracticeShown` | Apply and open Evolve loads the last checked exercise copy, unchanged since its check, and shows Evolve. Needs an earlier exercise. |

An engine event counts only for a command sent while the step is current and
the lesson is not paused. Apply events count only for an Apply begun during the
step. A failed command leaves the step open and tells the
learner.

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

## Targets

A Design step can pin a tag to a feature of the open design with
`feature:NAME`, the feature's name in the browser. The tag points at a visible
point of the feature and disappears while the feature is suppressed, hidden or
behind another part. Its step needs `"workspace": "Design"`.

`tutorial/lesson.cpp` (`targets()`) is the catalog. Each entry maps a stable
id to the production control's object name and its workspace. Ids that start
with `workspace.` or `search.` are in every workspace. The Editor's `editor.tabs` and
`editor.applyOpenEvolve` appear once a document is open. To add a target, add
a row there. The `--verify-tutorial` route checks that every row resolves
to a visible control.
