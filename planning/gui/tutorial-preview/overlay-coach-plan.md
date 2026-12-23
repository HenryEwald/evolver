# Tutorial overlay coach: plan for milestones 6-9

**Approved by the user on 2 December 2026 (D-251), with the four recommended
decisions at the end. Implementation cards: [overlay-coach-tasks.md](overlay-coach-tasks.md).**

The guided tutorial player (D-246 to D-249) works, but it teaches from a dock.
The instruction sits at the edge of the window, away from the control it
describes. The dock takes width from every workspace. A layout reset can close
it (`Player::keepDockShown` exists only to prevent this). Workspace changes snap
the outline from one place to the next. Practice is limited to Editor blanks,
Predict, Repair and event-sequence challenges. There is no quiz, no in-card
answer, and no "try it yourself" that measures the learner's result and offers
a retry from a known state.

This plan replaces the dock with an **overlay coach**: a floating card beside
the target, a spotlight on the target, and one continuous lesson across Evolve,
Editor and Design. It adds four activity types (guided tour, quiz, fill in the
blank, try it yourself) and a worked lesson for the Problem 5 elliptic-tube end
drop.

The [clickable mockup](overlay-coach-mockup.html) plays that lesson in a mock of
the three workspaces. Review it before any code changes.

## 1. What the learner sees

### The coach card

The card follows the attached reference: dark surface, accent outline, a thin
progress bar along the top, an accent `STEP n OF m` label with the activity
type, a short condensed title, one or two sentences of body text, and a footer
with Back and a gradient primary button. The card also has these parts:

| Part | Behaviour |
| --- | --- |
| Progress bar | Fills by completed steps. Tour stops fill a step's share proportionally. |
| Header | Activity icon, `STEP 4 OF 12 · TRY IT`, a Lesson map button and Pause. |
| Body | Instruction, then the activity's own controls: choices, a numeric field, criteria, blanks list. |
| Feedback strip | Green for correct or pass, amber for try again, grey for could not check. It is announced to screen readers. |
| Footer | Back, then secondary help (Hint, Show me, Reveal), then the primary action: Next, Check, Check my result, Retry or Finish. The primary action names what happens. |

The width is 360 device-independent pixels (clamped to 300-420). It follows
the GUI palette, so light and dark themes both work. The card can be dragged.
A dragged card stays where it was put until the target moves to another
workspace.

### Spotlight and scrim

The step's primary target gets a rounded accent ring with a soft glow. The rest
of the window dims (scrim at 55% for read and tour steps, 30% for action
steps). Secondary annotation targets get a thin ring and a numbered marker. A
step chooses a scrim policy:

- `dim` (default): only visual. Every control stays usable.
- `block`: used for tours. A click outside the cutout is swallowed and makes the
  card pulse once. Keyboard input is never blocked.
- `none`: no scrim, ring only. This is for long engine runs and for crowded
  layouts.

### Placement and motion

1. The placement order is right, below, left, above, or a step's
   `card.placement`. The first position that fits inside the window with a 12 px
   margin and does not overlap the target wins. If none fits, the card goes to
   the lower right corner and the ring stays visible.
2. Placement is computed when the target changes. After that it is recomputed
   only if the target's rectangle moves more than 4 px. Small layout updates
   never move the card.
3. The card and the ring glide to the new place in 180 ms with ease-out. The
   scrim fades in 120 ms. With reduced motion (the system setting, or
   Preferences > Accessibility) the card moves at once.
4. After a workspace switch, a panel reveal or a scroll, the target must hold
   the same rectangle for two frames (300 ms at most) before the ring moves.
   This settle check removes the flicker the dock outline showed during
   layout.
5. A target that scrolls out of view changes the ring to an edge marker
   pointing toward it, plus a **Show target** link in the card.

### One lesson across three workspaces

There is one coach per top-level window, above the workspace stack. A floating
dock gets its own coach overlay, so a target in a floating panel is still ringed.

- When the next step is in a different workspace, the card first rings that
  workspace's button in the workspace bar and says **This step is in Editor**,
  with a **Go to Editor** button. The learner's own switch, by click, shortcut or
  that button, advances to the step. The lesson never switches workspace by
  itself, except as the documented result of a learner action such as Detach or
  Apply and open Evolve.
- A **lesson chip** in the workspace bar shows the lesson name and progress in
  every workspace. Clicking it opens the lesson map.
- The **lesson map** is a side sheet that replaces the dock outline. Steps are
  grouped by workspace and show done, current, with help and retried. A learner
  can open it to review a step. Review shows the recorded result and replays no
  command, as now.
- **Pause** collapses the card to a pill in the lower right corner (`Paused ·
  Step 4 of 12 · Resume`). The ring and scrim go away. Resume restores both after
  the settle check.
- During a long run (`fluid_solve`, `converge`, Run 300) the card collapses to a
  **running pill**: the command, the elapsed time and Stop. Stop is the existing
  Stop action, sent through `Shell::dispatch`. The card opens again on the
  completion snapshot.

The dock remains as an optional **Lesson panel** (View > Tutorial panel) for
authors, screen-reader users and anyone who prefers it. It shows the same state
as the card, from the same session object.

### Keyboard and accessibility

Ctrl+Alt+T moves focus into the card. In the card, Tab moves between controls,
Enter runs the primary action, Alt+Left goes back, and Esc pauses. The card is
an accessible dialog with a live region for feedback. High-contrast mode uses a
3 px ring and no glow. At 200% scale the card keeps its dp width and wraps
text. The ring never covers the target's own focus indicator.

## 2. Activities

Every step has a `kind`. Lessons in format version 1 get a kind inferred from
their fields, so all seven bundled lessons play in the coach unchanged.

| Kind | Example in the P5 lesson | Completes when | Feedback |
| --- | --- | --- | --- |
| `read` | Lesson objective | Next | None |
| `tour` | Five stops through the Design browser, profile, wall, shapes and parameters | The last stop's Next | Dots show stops. Back moves one stop. |
| `quiz` | "As AR rises, b ..." | The answer is correct, then Next | One explanation for each wrong choice. Reveal answer marks the step assisted. |
| `blank` | `parameter th = ___` in the practice datafile | Check answer passes, then Next | As milestone 3: empty, invalid, wrong per blank, then the disposable-engine check |
| `action` | Choose Detach | The matching outcome event | A **Waiting for Detach** chip. Show me pulses the target. |
| `try` | Solve the end drop at V* = 0.5 | Every criterion passes on a learner-requested check | A criteria list with measured values, then **Pass** or **Not yet** with Retry |
| `predict`, `repair`, `challenge` | Existing milestone 5 activities, restyled into the card | As now | As now |
| `recap` | The closing summary | Finish | Mastery list |

### Quiz

Quiz types:

- `single` and `multi`: choices, each with optional `feedback`.
- `numeric`: an answer with `tolerance` and optional `units`. Optional
  `feedback` entries match expected wrong values, such as entering a·b instead
  of √(a·b).
- `hotspot`: click a region of the viewport or a catalog target. Regions are
  named features (`feature:Tube`) or engine elements resolved by the view, for
  example `contact-line`, which means the edges on constraint 1. Each region can
  have its own wrong-click text.

A quiz can sit in the card (`"in": "card"`) or be attached as a tag to its
target. There are no timers or penalties. Attempts are counted only for the
recap.

### Fill in the blank

The Editor blanks from milestone 3 stay, with the card now listing the blanks
and their state. There are two additions:

- `choice` blanks show a small drop-down in the slot (for example `gap_constant`
  0 or 1). They are checked with the existing `token` checker.
- In-card blanks (`"in": "card"`) put a sentence or formula with slots inside
  the card, for concepts that do not belong in a source file:
  `E* = E / ___²`.

### Try it yourself

A `try` step states a goal and a list of criteria. **Check my result** reads
only values the learner's own actions produced. The coach sends no command.

```json
"try": {
  "goal": "Solve the end drop at V* = 0.5.",
  "criteria": [
    {"label": "V* = 0.5", "value": "bodies[1].volume / (parameters[aa].value*parameters[bb].value)^1.5",
     "equals": 0.5, "tolerance": 1e-3},
    {"label": "E* matches the Problem 5 result", "value": "total_energy / (parameters[aa].value*parameters[bb].value)",
     "equals": 0.2935, "tolerance": 2e-3, "source": "research/jaron-2008/reports/problem5.html"},
    {"label": "fluid_solve finished", "event": "engine.commandSucceeded", "command": "^fluid_solve\\b"}
  ],
  "checkpoint": "seed",
  "wrong": {"V* = 0.5": "V* is {value}, the seed volume. fluid_solve ramps the volume to vstar."}
}
```

- **Sources.** A criterion's value is a published protocol v1 value, a Design
  document value (`design:parameters.AR`, `design:activeShape`), or a derived
  value. A derived value uses `+ - * / ^`, `sqrt` and parentheses over published
  values only. Derived values are display arithmetic on engine numbers. The
  engine remains the numerical authority (D-003). A value the engine reports as
  not current gives **could not check**, never a pass.
- **Pass.** The card turns green, lists each measured value next to its target,
  and shows the step's `success` text. Then Next.
- **Not yet.** Each failing criterion shows its measured value and its `wrong`
  text. The buttons are **Retry from checkpoint**, Hint and Show me. Retry
  reopens a fresh copy of the named checkpoint fixture through the host's open
  route, an explicit learner action. With no checkpoint, Retry clears the result
  and waits for the next check.
- **Show me** rings the right control and, for a console step, types the command
  into the console input without sending it.
- **Checkpoints** are named fixtures in the lesson
  (`"checkpoints": {"seed": "fixtures/p5/enddrop-seed.fe"}`). Each Retry uses a
  fresh learner-owned copy, as practice models do now.

### Recap and mastery

The recap keeps the milestone 5 help ladder (independent, hint, manual,
solution or revealed). It adds quiz attempts and try-it retries, and a
per-workspace summary: "Design 4/4 on your own · Editor 3/3, one hint ·
Evolve 3/3, one retry". **Review mistakes** reopens, in review mode, each step
where help was used.

## 3. Lesson format changes (format version 2)

Format version 2 is additive. The loader keeps reading version 1. The schema
and catalog are generated from `tutorial/lesson.cpp` as now, and the
`tutorialSchema` unit suite keeps them in step.

| Field | Where | Meaning |
| --- | --- | --- |
| `kind` | step | One of the kinds above. Required in version 2, inferred in version 1. |
| `stops` | tour step | List of `{target, title, text, annotations}` |
| `quiz` | quiz step | `{type, question, choices or answer, tolerance, units, regions, feedback, explanation, in}` |
| `try` | try step | As above |
| `checkpoints` | lesson | Name to fixture path |
| `card` | step | `{placement, width}` hints |
| `scrim` | step | `dim`, `block` or `none` |
| `blanks[].choices` | exercise | Turns a blank into a drop-down |

New events: `tour.finished`, `quiz.passed`, `try.passed`,
`design.valueChanged` (with `name`). New targets: `design.parameter:NAME`
(a Properties row), `evolve.inspector:KEY` (an Inspector row),
`evolve.consoleInput`, `editor.line:N` (the practice document's line), and the
viewport hotspot regions `contact-line`, `free-surface` and `wall`. Every new
target needs a catalog row and a check in `--verify-tutorial` that it
resolves to a visible control.

## 4. Native implementation

| Component | Files | Responsibility |
| --- | --- | --- |
| Coach overlay | `tutorial/coach.{h,cpp}` (new), from `Overlay` in `player.cpp` | Per-window transparent widget. Paints scrim, cutout and rings with QPainter. Owns the card and the pills. Input passes through except on the card, and outside the cutout for `block`. |
| Card | `tutorial/card.{h,cpp}` (new) | Header, body slot, feedback, footer. The activity views go in the body slot. Palette tokens from the GUI theme. |
| Placement | `tutorial/placement.cpp` (extend) | Candidate order, fit, 4 px hysteresis, settle check, edge markers |
| Motion | `QVariantAnimation` on card geometry and ring rectangle | 180/120 ms, off with reduced motion |
| Activity views | `tutorial/quizview`, `tutorial/tryview` (new), `exerciseview` (extend) | Quiz, try-it criteria and result, card blanks and choice blanks |
| Criteria | `tutorial/criteria.{h,cpp}` (new) | Published-value lookup (shared with the engine checks in `exercise.cpp`), Design values through a new `Host::designValue`, the derived-value parser |
| Session | `tutorial/session.cpp` | Tour stop index, quiz attempts, try results, checkpoint use, version 2 progress records |
| Player | `tutorial/player.cpp` | Splits into the controller and views. The dock becomes the optional Lesson panel that reads the same session. |
| Shell | `tutorial/tutorialshell.cpp`, `shell.cpp` | The lesson chip in the workspace bar, `designValue`, inspector and console target providers, Design `valueChanged` events |

Rules kept from D-246 to D-249: the player sends no engine command. Every
mutation is the learner's action through the owning UI and `Shell::dispatch`.
Listeners carry the step token, so late replies cannot complete another step.
Protocol v1 stays frozen. No change to `src/`.

## 5. Delivery

| Milestone | Deliverable | Exit check |
| --- | --- | --- |
| 6. Coach foundation | Coach overlay, card, spotlight, placement, motion, settle check, pause and running pills, lesson chip, lesson map, the dock as Lesson panel, version 1 lessons in the coach | All seven bundled lessons pass their routes in the coach. New `--verify-tutorial-coach`: card never overlaps the target, glide, settle after each workspace switch, reduced motion, 100/150/200% scale, a floating dock, keyboard only, pointer input on ringed controls. |
| 7. Quiz, tours, blanks | `tour`, `quiz` (single, multi, numeric, hotspot), choice blanks and card blanks, version 2 loader and schema | Unit tests for every checker and the version 1 inference. The route answers every quiz wrong, then right, and checks the explanation, the attempt count and the recap. |
| 8. Try it yourself | Criteria, derived values, checkpoints, the result card, Retry, Show me, Design values and events | A try step fails with the seed and names the measured value. Retry reopens a fresh checkpoint copy. A late snapshot from before Retry does not pass the step. A pass after a real run matches a fresh CLI replay. |
| 9. Problem 5 lesson | Section 6 lesson, fixtures and route `--verify-tutorial-p5`, author guide update, D-251, STATUS | The full route from Design to Evolve runs against the native engine at 100% and 200%. Values match a fresh CLI replay. The user plays the lesson once. |

Each milestone follows `gui/AGENTS.md`: native builds with the pinned kits,
units, the affected regression routes, CLI smoke, and the `bin/` copies verified
with `cmp`. The Windows-native gates still open for milestone 5
([handoff](../archive/tutorial-windows-finalize-handoff.md)) go first, so the coach starts from a
native baseline.

## 6. Worked lesson: the Problem 5 end drop

**Lesson** `p5-elliptic-end-drop`, "Problem 5: an end drop in an elliptic tube".
It takes 20-30 minutes, including one `fluid_solve` run of one to five minutes.

**Objective.** Set up the AR 1.5, 40° elliptic tube, read and complete its
datafile, solve the end drop at V* = 0.5, and check the result against the
Problem 5 report (E* = 0.2935).

**Practice files** (under `gui/tutorials/p5-elliptic/`):

| File | Source | Use |
| --- | --- | --- |
| `../fixtures/elliptic-tube.fe` | Already bundled for the tube lesson; byte-identical to template 17 (`gui/fluid/templates/17-elliptic-tube.fe`) | `practice.design`, opened in Design |
| `fixtures/p5-enddrop-exercise.fe` | `AAE518-Project5/submission/p5_AR1.5_th40_enddrop.fe` with four `{{blank:ID}}` markers | The Editor exercise |
| `fixtures/p5-enddrop-seed.fe` | The same file, complete (508 facets, 2 refinements, seed volume 0.44777) | The `seed` checkpoint and the Apply target |

Remove the header line with team names from both copies before they are
bundled. The fixtures are physics-identical to the submitted case, so the
reference E* applies. Record the hashes of the source file and the fixtures in
the milestone 9 evidence.

**Why two Editor files.** Template 17's generated source has `fluid_solve` but
no `report`, `converge`, `goto_vstar`, `vstar` or `Lref`. The submission file
adds them. The lesson detaches the generated source so the learner sees the
link between the design and its datafile. It then opens the exercise fixture
for the blanks. The generator stays unchanged, and no template hashes move.

| # | Workspace | Kind | Step | Completes on |
| --- | --- | --- | --- | --- |
| 1 | any | read | Objective, practice files, run time. Start opens the practice design. | Start |
| 2 | Design | tour | Browser, then Tube profile (ellipse at perimeter 2π), then Tube (constraint 1, never meshed), then starting shapes (End drop active), then Parameters (AR, th) | `tour.finished` |
| 3 | Design | quiz single | "The perimeter stays 2π. As AR rises from 1.1 to 1.5, b gets longer / shorter / stays 1." | `quiz.passed` (shorter, b = 0.79206) |
| 4 | Design | try | Set AR = 1.5 and th = 40 and keep End drop active. Criteria read `design:parameters.AR`, `design:parameters.th` and `design:activeShape`. | `try.passed` |
| 5 | Design | action | Choose Detach in the Study panel | `design.detachedDocumentOpened` |
| 6 | Editor | blank | Four blanks: `parameter th = ___` (integer 40), `gap_constant ___` (choice 0 or 1, answer 1), `Lref := sqrt(___)` (token `aa*bb`, whitespace ignored, `bb*aa` accepted), `vstar := ___` (0.5, engine check `parameters[th].value` = 40) | `exercise.passed` |
| 7 | Editor | quiz single, tagged on `editor.line:1700` | "`set pin_axis target pin_axis.value` keeps the drop from sliding along the infinite tube / changing volume / changing contact angle." | `quiz.passed` |
| 8 | Editor | action | Apply and open Evolve with the checked copy | `evolve.appliedPracticeShown` |
| 9 | Evolve | try | Solve the end drop at V* = 0.5: run `fluid_solve`, then `report`. Criteria as in section 2. Checkpoint `seed`. | `try.passed` |
| 10 | Evolve | quiz numeric | "Lref = √(a·b) with a = 1.18809, b = 0.79206. What is Lref?" 0.97007 ± 0.001. Wrong-value feedback for 0.941 (a·b). | `quiz.passed` |
| 11 | Evolve | quiz hotspot | "Click the contact line." Regions `contact-line` (correct), `free-surface`, `wall` | `quiz.passed` |
| 12 | any | recap | Mastery by workspace, Review mistakes | Finish |

Expected failure paths to test, by hand and in the route:

- Step 4 with the template defaults (th = 30) names `th` with its value and
  the wrong text.
- Step 6 with `gap_constant 0` explains that the straight contact-line edges
  cut across the curved wall and need the gap energy during the solve. It is
  switched off only for `eigenprobe`.
- Step 9 after `g 10` instead of `fluid_solve` fails V* (0.4905, the seed) and
  E*. Retry from checkpoint reopens the seed copy.
- Step 9 with Stop pressed during `fluid_solve` gives could not check if the
  volume is not current, or not yet with the measured values.

**Reference values and tolerances.** E* = 0.2935 at AR 1.5, 40°, V* = 0.5
(end drop) is the value in the Problem 5 report and the submitted deck. The
tolerance of 2e-3 covers mesh differences between refinement levels. Milestone
9 replaces 0.2935 with the fresh CLI replay of the seed fixture plus
`fluid_solve`, to ten digits, and keeps 2e-3 only if the replay is within it.
The geometry values a = 1.1880891049665099, b = 0.7920594033107907 and
Lref = 0.9700707 come from the fixture's parameters.

**Possible later lessons** built on the same fixtures: a plug at V* = 3
(E* = 0.47961, the AR 1.5 plug in the submission), and a stability probe that
reads `eigenprobe` counts from the console. These are not part of this plan.

## Decisions (approved 2026-12-02: the recommended option of each)

1. **Overlay coach replaces the dock as the default.** The dock becomes an
   optional Lesson panel. (Recommended. The other option keeps the dock as
   the default and adds the card as an option.)
2. **Workspace changes.** The coach asks the learner to switch, with a Go to
   button, rather than switching by itself. (Recommended. This keeps D-031's
   rule that every change is a learner action.)
3. **Problem 5 reference.** Use E* = 0.2935 from the report until milestone 9
   replaces it with the fresh replay.
4. **Mockup.** Approve the look and flow, or mark changes on the card, ring,
   pills or map.
