# Native guided tutorials for Surface Evolver

**Design proposal for review · 28 November 2026**

A lesson should teach a learner to do something they can repeat unaided. The first lesson asks them to identify a free surface in Design, read and complete an Evolver declaration in Editor, load the source, and take one iteration in Evolve. The same player should also support an Editor-only coding lab or a tour of an Evolve panel.

The [interactive mockup](guided-tutorial.html) and its [editable lesson](tube-first-step.json) illustrate the five-step route. The mockup embeds a copy of the JSON for offline viewing. Its tiny source excerpt, immediate transitions and literal-answer check are demonstrations. Native acceptance requires a real practice document and engine replies.

## What learners see

Open a bundled lesson or a local lesson file from Help > Tutorials. Before starting, show the learning objective, required workspace or model, practice files and expected result. Create a learner-owned practice copy. If starting a lesson would replace a live model or unsaved document, use the existing open/apply workflow and its prompts. Cancel returns to the current work.

The dock shows the lesson outline, current step, one instruction and progress. Its position persists across workspace changes. A reading step has Continue. An action step names the expected action and advances when its outcome arrives. Toolbar, menu and keyboard equivalents count. A failed action leaves the instruction visible with the normal diagnostic and a retry path. The learner can pause, review a previous explanation or exit at any point. Reviewing a step shows its text and recorded result without replaying a command.

### Text attached to highlighted targets

Give each step one primary target and optional labeled annotations. Authors write the instruction in the dock and place short explanations beside the things they describe. For example, highlight the whole Design viewport, pin **Free surface** to the liquid interface, and pin **Wall** to the cylinder. In Editor, attach **Embedding dimension** directly to the answer range. A button tag can explain the consequence of Apply before the learner presses it.

| Target | How the native player places the tag |
| --- | --- |
| Button, field, dock or viewport | Resolve a stable tutorial ID to the visible Qt widget or action presentation. Map its current rectangle into the window overlay. |
| Editor token, selection or blank | Resolve the practice document and tracked text range. Recompute its rectangle on edits, scroll, wrap and zoom. |
| Design feature or displayed model element | Ask the owning view for a visible projected point and current identity. For an engine element, bind to generation, revision and oriented source ID. Re-resolve or withdraw the pin after a mesh change. |

Keep tags outside input hit areas. Use a short leader line and a numbered marker when several targets share a view. On overlap, collapse secondary tags to markers and list their full text in dock order. The same list supports keyboard focus, screen readers, high contrast and large text. A learner can collapse and reopen a tag. Scrolling a target out of view changes its tag to **Show target** in the dock. Reveal the correct panel or document on request. A disabled control uses its existing capability explanation. An unresolved feature gets a named dock explanation and retry or exit.

## Teaching activities

| Activity | Example | Completion and feedback |
| --- | --- | --- |
| Worked example | Identify the contact line where the free surface meets the wall. | Reveal the two labels, then let the learner continue. |
| Guided action | Detach the generated source and open it in Editor. | Match the opened document to this design and request. Clicking Detach alone is insufficient. |
| Fill in code | Complete the integer in `SPACE_DIMENSION ___` for a tube with x, y and z coordinates. | Check the blank. For `2`, explain the difference between surface dimension and embedding dimension. For `3`, explain why three coordinates are required. |
| Predict, run, explain | On a fresh default cube, predict the direction of the energy change after ten iterations. | Record the prediction before Run. Show the actual before/after energies from that run and explain the result. A wrong prediction opens discussion and a retry. |
| Diagnose and repair | Repair an invalid vertex reference in a practice datafile. | Offer the relevant Problems entry, let the learner edit, then recheck with the disposable preview engine. |
| Independent challenge | After a guided run, use a fresh cube, refine once and run ten iterations with the labels hidden. | Observe the requested operations and their successful results. Offer hints on demand. Recap what the learner did independently or with help. |

Use progressive help: first a conceptual hint, then a local manual link or worked example, then an explicit **Reveal solution** action. Keep revealed answers available for another attempt and mark them as assisted in the recap. No timers or penalties. Review mode can show all explanations. Practice mode withholds answers until requested.

## Editor exercise design

1. Open an ordinary editable practice copy of a complete fixture in the real Editor. Resolve named blanks from authored template markers when instantiating the copy. Keep markers, prompt text and answer keys outside the resulting source. Display empty slots as editor decorations. A blank can cover a token, expression or command block.
2. Focus the first blank. Support keyboard movement among blanks, normal typing, paste and Editor Undo. Evaluate the existing snippet expansion and tab-stop code for insertion, then give exercises their own tracked ranges and lifetime. Keep exercise indicators clear of diagnostic, snippet and math-view indicators. Test byte offsets with UTF-8 text.
3. **Check answer** first reports empty or invalid slots, selects the earliest one and preserves the attempt. Use an authored integer or token check for vocabulary, accepted alternatives for syntax variants, and a behavioral check when different code can solve the same task. Whitespace and case rules belong to each checker. Keep an exact-spelling rule only for lessons that teach it.
4. For behavioral checks, preview a disposable copy through the Editor's existing engine workflow. For example, load a completed cube datafile and check an engine-reported body volume against a fixture target and stated tolerance. A successful parse alone cannot establish that the model satisfies the exercise. A checker reports **correct**, **try again** or **could not check**. Timeout, missing engine or stale document replies produce the third result.
5. After a correct answer, show the explanation and an explicit Continue when the learner needs time to inspect the code. Editing a passed answer invalidates checks that depend on it. If a broad edit destroys a blank's anchors, offer to restore that exercise in a fresh copy, preserving the learner's current text. Applying a completed model to the live session remains the learner's explicit action.

## Authoring contract

Use versioned UTF-8 JSON with a shipped schema and a target/event catalog. The preview uses an ordered module list and an inline library of single-step modules. Extend this compatibly with reusable multi-step modules, relative references to module files, optional annotations, practice fixtures, check definitions, hints and feedback. Expand references relative to their declaring file. Validate once before launching. Diagnostics name the file, module, step and field.

The following proposed annotation can be added to an inspection step. Both targets are resolved by the Design view. The IDs illustrate catalog entries to implement.

```json
"annotations": [
  {
    "target": "design.exampleTube.freeSurface",
    "label": "Free surface",
    "text": "These triangles represent the liquid interface.",
    "placement": "auto"
  },
  {
    "target": "design.exampleTube.wall",
    "label": "Wall",
    "text": "The contact line lies where the liquid interface meets this wall.",
    "placement": "auto"
  }
]
```

Keep a simple author path: duplicate a shipped lesson, choose stable IDs from the catalog, edit the explanations, then select **Validate and preview**. The catalog shows control names, owning workspace, available outcome events and checker types. Author preview can jump directly to a step using its declared practice fixture. Package fixtures and shared modules beside the lesson so a folder can be copied and opened offline. Check missing assets, incompatible versions, duplicate IDs, reference cycles, unknown events, malformed blanks and unavailable checker fields before starting. Lesson metadata is declarative. A lesson starts engine activity only through an explicit learner operation, including an explicit exercise check.

## Native implementation

| Component | Responsibility and integration |
| --- | --- |
| Loader and catalog | Parse, resolve and validate the lesson into ordered step instances. Namespace shared module IDs. Keep fixtures, display text and checker definitions independent of widget pointers. |
| Session controller | Track current step, practice document, expected outcome, attempts and hints. Persist progress locally by lesson ID, content version and step instance. Resume after verifying the document and prerequisites. Offer a fresh practice copy if the context is gone. |
| Dock and target providers | Present instruction, optional tags, progress and feedback. Resolve targets through existing workspace controls, action registry, Editor and viewport owners. Follow the workspace bar and panel behavior in D-244. |
| Exercise adapter | Own blank ranges and checker results for each practice document. Reuse Editor editing, snippets, Problems, manual links and preview workflows from D-238. |
| Outcome observers | Correlate results with the active document, request and model generation. Listen through existing workflow results and published state. Live mutations continue through the owning UI and shared dispatcher. The engine supplies numerical results under D-003. |

The first implementation should use existing protocol v1 data. If a proposed checker requires an unpublished value, scope it to an explicit supported read or defer that checker until an additive protocol change is separately specified. A controller may resume an explanation after restart. Before enabling an action check, independently confirm the required model and document state. Cancel pending listeners on step exit, session close or workspace replacement so late replies cannot complete a different step.

## Delivery and acceptance

| Milestone | Deliverable | Exit check |
| --- | --- | --- |
| 1. Review the learning interaction | Five-step clickable prototype, attached explanations and an editable code blank. | User reviews tag placement, feedback and transition from practice back to Apply. |
| 2. Ship the native player foundation | Loader, catalog, reusable modules, dock, widget highlights, anchored tags, local progress and Help entry. | A Design-only lesson and an Evolve-only lesson use the same player. Resize, change DPI, hide a panel, pause and resume. The named control stays reachable. Invalid references identify the offending step. |
| 3. Teach in the real Editor | Practice copies, tracked blanks, corrective feedback, hints, worked answer and engine-backed check. | An Editor-only exercise accepts an alternative valid answer, rejects an incorrect one, preserves text through retry and Undo, and leaves the original fixture intact. |
| 4. Deliver the cross-workspace lesson | Tube walkthrough with feature pins, Detach, Editor exercise, tracked Apply and one Evolve step. | Complete the route from Design. Repeat with failed Apply, a different live document and a late engine reply. Only the matching successful action advances. |
| 5. Add independent practice and author tools | Prediction, repair and transfer lessons, assisted/independent recap, schema, target catalog, validation and author guide. | A second author builds a lesson from reusable modules and a fixture with no C++ edits for supported targets and checks. Replay it using keyboard only and at 200% display scale. |

Use unit tests for reference resolution, validation, range tracking and session transitions. Add a real-window tutorial verification route covering learner actions against the native engine, then run affected workspace, Editor, Apply and Evolve regressions and the CLI smoke check. Verify that tagged controls still receive pointer and keyboard input. Check crowded callouts, hidden targets, detached docks and document replacement. For numerical exercises, record the fixture, commands, units, tolerances and independent CLI reference. Follow the [GUI validation rules](../../../gui/AGENTS.md) for builds, evidence and packaging.
