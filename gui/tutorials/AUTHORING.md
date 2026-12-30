# Writing a bundled tutorial

This is the working guide for lessons that ship with the program. Every field
and event is described in [README.md](README.md). The design behind Learn is in
`planning/gui/archive/2026-12-27-learn-plan.md`; its appendix has the level, minutes,
prerequisites and practice source of each planned lesson.

## Shape of a lesson

- One goal, stated in `objective`, and 4 to 9 steps.
- At least one step that the learner's own result decides: `try`, `challenge`,
  `predict` or `quiz`.
- A last step of kind `recap` that names the next tutorial. The last card adds the skills shown and a button for the next tutorial by itself.
- `format_version` 3, with `category`, `group`, `icon`, `level`, `minutes`,
  `skills` and `tools`. `minutes` is a learner's time, not the walk's.
- A problem's `icon` is the drawing on its card: `ev-shape-drop` (`sessile`),
  `ev-shape-bridge` (`bridge`), `ev-shape-plug` (`aae518`), `ev-tank` (`tank`),
  `ev-bubble` (`bubble`), `ev-film` (`catenoid`), and `ev-problem-<id>` for the
  other problems in the plan's catalogue.

## Which kind of step

| The learner should | Kind |
| --- | --- |
| Read one idea about one control | `read` |
| Find several places in one workspace | `tour`, 3 to 5 stops |
| Use one named control once | `action` |
| Reach a result by any route | `try`, with criteria on published values |
| Expect something before seeing it | `predict` |
| Recall or reason, with nothing to run | `quiz` |
| Complete part of a datafile | `blank` |
| Find and mend a fault | `repair` |
| Repeat the work without labels | `challenge` |

- Prefer `try` to a row of `action` steps once the learner knows the controls.
- Give each action the narrowest event. `engine.commandSucceeded` accepts any
  command; `engine.refineSucceeded` accepts only a refine.
- Do not follow one `read` step with two more. Use a `tour` or an `action`.
- Any catalogued control can be a target as `control:ID`. If it is in a dialog,
  the step's own text says how to open the dialog (FIX-477).
- Do not target a control that the work itself hides, as Open live source: the card
  then offers Show target in place of Next. Use an annotation on it.
- A ribbon button can be a target. When its group is folded into one button, the
  ring is on that button; say in a hint which command to choose in its menu.

## Wording

- Plain and short, for someone who has not used the program. One instruction
  per step, and at most three sentences in `text`.
- Use the names on the screen: "Choose Refine", not "press the button".
- Say what happens and why. `success` explains what the learner just saw.
- The first hint gives the idea, a later one gives the place, and `solution`
  gives the answer. `wrong` texts and quiz feedback say what the answer means.
- Never write a computed number as fixed text. Use `{value:EXPRESSION|DIGITS}`,
  a formula, or a number with its source.
- Check physics against `doc/` or `reference/collicott-guide/`, and name the
  source in the step's `manual` link or the criterion's `source`.
- Do not name other programs, tasks or plan numbers in text the learner reads.

## Tolerances

- Compare with a known result where there is one, and name it in `source`.
- Run the lesson once at its practice mesh and read the measured values in the
  walk's log. Set the tolerance from the error of that mesh, with room for a
  slightly different route to the same result, and then leave it alone.
- Use `below` or `above` when the direction is the lesson, not the number.
- A check that later fails is a finding. Do not widen the tolerance to pass:
  look for the cause, and record it if it is outside the lesson.
- An untouched practice model must fail the check. The walk tests this.

## Adding the lesson

1. Put `<name>.json` in this folder and its models in `fixtures/`. Reuse a
   fixture when one fits.
2. List every new file in `files.cmake`. A file that is not listed is not in the
   program, and the lesson then fails to load.
3. In `topics.json`, move the lesson's id from `planned` to its place in
   `lessons`, and add any new skill to `skills` as a full "You can ..." sentence.
4. Update the number of bundled lessons in the suite `learnIndex`, then run
   `learnIndex`, `learnSearch` and `tutorialBundled`.
5. Write the walk file and add the id to the route of its batch.

## The walk file

`gui/tests/data/learn-walks/<lesson id>.json` lists what a learner does on each
step. It is test data and does not ship.

```json
{
  "lesson": "evolve-first-run",
  "steps": {
    "evolve.iterate/step": {
      "do": [{"act": "evolve.step"}],
      "expect": {"total_energy": {"below": 6}}
    }
  }
}
```

A step's id is its library name, or `module/step` for a step inside a module.
Steps of kind `read`, `tour` and `recap` need no entry; every other step does.
`before` runs ahead of the check that the step is still open, so a near miss
belongs there. `do` is the work. `expect` maps a value or expression to a number,
a text, or an object with `equals` and `tolerance`, `below` or `above`. What the engine
does not publish is read from the window or the disk, as a text it must contain:
`label:OBJECT` for a label, `field:OBJECT` for the value of a field, list or tick box
(`on` or `off`), `file:NAME` for a file in the practice folder, `notice:` for the newest
notice, `shown:OBJECT` for a widget on screen (`yes, enabled`, `yes, disabled` or `no`),
`enabled:ACTION` for an action by its object name (`yes` or `no`),
`clear:OBJECT` for a widget the coach card does not cover (`yes` or `no`),
`checked:ACTION` for a checkable menu action (`on` or `off`),
and `drawn:PROPERTY` for a flag the viewport sets as it draws (`yes` or `no`).

| Operation | Does |
| --- | --- |
| `{"act": ID, "value": V}` | Operates a help catalog control. `action` is optional; `"confirm": BUTTON` answers the question it asks. `"seconds": N` waits longer than 2 s for a button that is still disabled |
| `{"click": TARGET}` | Clicks a target whose catalog entry has no `act` |
| `{"menu": ACTION}` | Chooses a registry action, such as `design.show_fluid_setup`, in its menu of the menu bar |
| `{"press": OBJECT}` | Clicks a button by its object name, for one without a catalog entry, such as `checkFix_CODE` in Checks. `"dialog": TEXT` types into the dialog it opens and accepts it |
| `{"expect": {"label:OBJECT": TEXT}}` | Checks a reading during a step, before a dialog closes |
| `{"menu": OBJECT, "in": MENU}` | Chooses an action by its object name in a menu, given by object name or by its title in the menu bar, such as `modelRedo` in `modelHistoryMenu`. `"dialog": TEXT` types into the dialog it opens and accepts it |
| `{"list": OBJECT, "text": TEXT}` | Clicks the first row of a list that contains TEXT |
| `{"outline": TEXT}` | Clicks the first row of the Editor's outline that contains TEXT |
| `{"pick": TYPE}` | Clicks in the viewport until a `facet`, `edge` or `vertex` is selected |
| `{"tab": TEXT}` | Clicks a tab, by its text |
| `{"row": TEXT}` | Clicks a row of the Design browser; `"tick": true` clicks its check box |
| `{"sketchPoint": [X, Y]}` | Clicks the visible sketch canvas at a pixel offset from its centre, positive right and down |
| `{"type": TARGET, "text": TEXT}` | Types into a field and presses Enter, which `target.changed` needs |
| `{"type": "object:NAME", "text": TEXT, "enter": false}` | Types into a field that has no catalog entry. Without `"enter": false` Enter accepts a dialog |
| `{"choose": OBJECT, "text": TEXT}` | Chooses an item of a list box by its object name, with the arrow keys |
| `{"console": TEXT}` | Types a command into the console |
| `{"open": "practice"}` | Chooses the practice model in File > Open recent |
| `{"edit": {"find": A, "replace": B}}` | Replaces text that occurs once in the practice document |
| `{"answer": V}` | Quiz: the text of the choice, a list of them, a number, or a region. Prediction: `decrease`, `increase` or `unchanged`. Blanks: `{"<blank>": "text"}` |
| `{"folder": NAME}` | The folder dialogs of Sequence and of Open in RESEARCH return this practice folder from now on |
| `{"file": NAME}` | The file dialog of Import planar cavity returns this practice file from now on |
| `{"cell": TEXT, "table": OBJECT}` | Clicks the table row whose first column reads TEXT |
| `{"agent": "attach", "project": NAME}` | A scripted agent attaches with consent; its project is this practice folder |
| `{"agent": "read", "text": TEXT}` | The agent takes the learner's next message, which must contain TEXT |
| `{"agent": "plan", "title": T, "steps": [{"text", "tool", "args"}]}` | It proposes a plan; approve it with `{"press": "agentPlanApprove"}` |
| `{"agent": "run"}` | It carries out the approved plan, one call for each step |
| `{"agent": "reply", "text": TEXT}` | It answers in the Chat tab; `{energy}` stands for the engine's energy |
| `{"until": VALUE, "text": TEXT, "seconds": N}` | Waits until a value reads TEXT, for a job in a private engine; its time is logged. `"above": N` in place of `text` waits for a number above N, as `parameters[gui_converge_steps].value` after Solve in Design |
| `{"wait": EVENT, "seconds": N}` | Waits for an event since the last operation, 30 s by default |

In console commands and menu dialog replies, `{practice}` stands for the absolute
path of this lesson's private practice folder. Use it for output files.

The walk presses the card's own buttons (Check, Next, Go to) itself. A batch route
is a function in `gui/verify_learnwalk.cpp` that passes its lesson ids to
`walkLessons`, with a row in `verificationroutes.inc` and `regression-routes.txt`.
The route's folder has `checks.txt`, with the measured values of each `try`
check, and a picture of every step. Look at the pictures before you finish.
An id written `own:ID` plays the lesson on the model that is open, as My open model does.
While you work on one lesson, set `EVOLVER_WALK_ONLY` to its id (or several, with commas) to leave
out the others; run the whole route once at the end.
