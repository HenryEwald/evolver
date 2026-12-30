# Learn: tutorial system overhaul

Status: built, 2026-12-30 (D-297). The mockup was approved with changes on 2026-12-27. The task cards are in the
[implementation plan](2026-12-27-learn-plan.md).

Answers that settled the design:

1. Tool tutorials and fix guides may run on the user's open model. A checkpoint is saved first.
2. The SE-FIT tour is split into small tutorials and the SE-FIT name is dropped from them.
3. Class tools (assign a topic, export results) are wanted, but later.

Mockup: [learn-mockup.html](learn-mockups/learn-mockup.html). Its last screen summarises what the plan covers.

## What changes

| Part | Today | Proposed |
|---|---|---|
| Choosing | Flat Help > Tutorials menu of 10 lessons, no levels | One Learn window: search, Tools, Problems, Topics, Fix something, My tutorials |
| Help on a control | Help card (F1, hold right mouse button, context menu) | Same card, plus a quick guide, matching tutorials and Ask agent |
| Playing | Coach card, ring and dimmed window | Kept. The needed panel is raised, known skills can be skipped, the recap names the next tutorial |
| Making | Hand-written JSON | A maker docked beside the live app, with a form for all ten step kinds |
| Agent | Can explain the current step | Can search tutorials, read them on request, and offer one made for the open model |

## Content

The catalog has 67 entries: 42 tools, 17 problem types and 8 fixes. Nine are today's lessons, 8 come from splitting the SE-FIT tour and 50 are to be written. Quick guides are separate: they are generated from the 1,668 entries of `gui/help/controls.json`, so every catalogued control has one from the first stage.

## Levels

Each tutorial shows one, two or three rising bars, in green, amber or rose, always with the word. The colours have their own theme tokens, so they are never confused with good, warning or error.

| Level | Meaning | Count |
|---|---|---|
| Basic | No earlier knowledge needed. | 27 |
| Intermediate | You can run a model and read its energy. | 26 |
| Advanced | You know the theory, or can read a datafile. | 14 |

## Lesson format

Version 3 adds optional fields only, so version 1 and 2 lessons still load: `category`, `group`, `icon`, `level`, `minutes`, `skills`, `tools`, `problems`, `prerequisites`, `skip_if`, `runs_on` (practice copy or own model), `offer_on` (the error a fix guide answers). A step may name the `skill` it practises. Targets also accept a control id from the help catalog. A shared tutorial is one `.evtutorial` file, a JSON container with the lesson and its files. Import checks paths, sizes and checksums, and names any datafile that runs system commands, before anything is written.

## Agent access

- The server instructions say only that Learn exists. No tutorial text is loaded at the start.
- `evolver://learn/index` has one line per tutorial, generated from the lesson files. `evolver://learn/<id>` has one lesson.
- `learn_search` returns the few best matches from tutorials, control help and the manual.
- `lesson_draft` checks a lesson with the same validator the maker uses. `lesson_offer` shows it in the Agent dock.
- The learner presses Start. The agent still cannot complete a step or press Check answer, and an offered tutorial is stored only if the learner saves it.

## Order of work

1. Metadata, index, Learn window, quick guides, the 9 current lessons moved in, and the SE-FIT tour split into 8.
2. First content: the Start here and Results you can trust topics, five problem types, all fix guides.
3. Maker: pick on screen, all step kinds, check, test, record, share.
4. Agent search, read, draft and offer.
5. Remaining content, written with the maker. Each lesson is run in the real window before it ships.
6. Class tools, later. Not planned in detail yet.

## Risks, and how the plan settles them

- Some catalogued controls exist only while a dialog or tab is open. The card then shows the catalog's "how to reach it" text (Task 5).
- Running on the user's own model needs a checkpoint first and a clear way back (Tasks 21 and 22).
- Recording must capture dispatched actions, not mouse positions (Task 47).
- Lessons that quote numbers must read them from the engine, not store them (Task 5).
