# The combined tour's checks and where they are now

D-297 Task 27 removed `gui/tutorials/se-fit/` and the route `tutorial-se-fit`.
Each row is a check of that route. A name alone is a walk of the route
`learn-walk-split` (`gui/tests/data/learn-walks/<name>.json`).

| Old check | Now covered by |
| --- | --- |
| Engine and player ready, the lesson opens, Start begins it | every walk |
| Every card is shown at its target, and Next moves on | every walk |
| The window has the lesson's action | suite `learnIndex` (every file is in the index); route `control-ledger` (catalog entries) |
| Nine sample files copied | suite `tutorialBundled` (the file lists); walks `sequences` and `cavity` open the copies |
| The practice design is open beside them | every walk |
| Apply and open Evolve completes the card | `mesh-target`, `export-solid` |
| Target 0.1 on the coarse mesh is Incomplete | `mesh-target` |
| Refine completes the card | `mesh-target` |
| The old check is out of date after Refine | `mesh-target` |
| The second check is Complete | `mesh-target` |
| A cap below the facet count is Incomplete | `mesh-target` |
| Read surface enables Save STL | `export-solid` |
| Selections include Body 1 | `export-solid` |
| Precisions include 17 digits | route `stl-export` |
| Limit search: a crossing in a bracket no wider than asked | `limit` |
| The probe table opens in the centre | `limit` |
| Verify and reload is available | `limit` |
| Study family shows its fields and preview | `study-family` |
| Run family ends with bracketed and unresolved rows | `study-family` |
| Four rows, with the reverse trace | route `limit-search` (Compare traces, opposite rows); suite `mcpLimitSearch`. The old count of two bracketed rows failed (FIX-476) and is not kept |
| Compare traces and Preview CSV are offered | `study-family` |
| Four frames listed, frame 105 missing | `sequences` |
| Play pauses at the gap | `sequences` |
| The Play row is below the frame list | moved to route `sequence` |
| The bubble folder is read, frame 2 missing | `sequences` |
| The workshop design opens, without features | `tank-form`, `cavity` (their practice design) |
| Check my result refuses the empty design | every walk with a `try` step: `tank-form`, `cavity` |
| The view shows the design, not the last saved frame | moved to route `sequence` |
| The card leaves the tank form free | `tank-form` (`clear:` in its walk) |
| Opening radius 30 is refused | `tank-form` |
| Apply makes the tank, the baffle and the bubble | `tank-form` |
| One Undo removes the tank | route `tank-family` (one Undo entry for three features) |
| box.stl: size, capacity 24000, shape | `cavity` |
| Create cavity makes floor, lid and bubble | `cavity` |
| leak.stl: 3 open edges, Create is off | `cavity` |
| Cancel leaves the design unchanged | `cavity` (Cancel closes the form); route `planar-cavity` (the design is byte-identical) |
| Turning on spin completes the card | `spin` |
| Speed 2, Preview only | `spin` |
| Spin is off again | `spin` |
| Study has the Case queue mode | route `limit-search` |
| The last card is the recap | every walk |
