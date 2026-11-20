# Checkpoint E: Editor and session integration (Tasks 27-31)

Captured 2026-11-05 by `--verify-ide-session` (59 checks, all PASS, see
[../ide-task-31/route-checks.txt](../ide-task-31/route-checks.txt)) in the
real window at 1600 px wide, off the desktop, with the real engine. The route
works on a temporary copy of `fe/mound.fe`. Design Solve and Detach now run
without the Program dock (Task 30, [../ide-task-30/checks.txt](../ide-task-30/checks.txt)).

| File | Shows | Mockup region |
|---|---|---|
| `preview-face2.png` | After F5 Apply: caret on face 2, its edges highlighted in the Model preview ("synced · rev 1"), the Inspector rows (edge loop, vertices 2→3→7→6 closed, body 1, "made into 4 engine facets"), the loop chip on line 52 | preview, inspector, card D chip |
| `breakpoint-dark.png` | F9 on `gogo` (red marker, line 65), Ctrl+F5 stops at `Debug ("gogo" line 65):`; the Console tab with Continue (q), Step (n), Abort command and the disabled Where am I | legend 10, run state 5.8 |
| `session-dark.png`, `session-light.png` | After `angle` was edited to 45 and applied again: Outline `angle = 45`, body hint `session volume 1.0000000006888736 · pressure 1.25289…`, ▶ marks on the read procedures, status "mound.fe applied, rev 4" | main window, session hints |
| `detach.png` | Design Study "Detach" on template 01: the generated source open as the untitled `design.fe ●`, "Session: not applied" | plan 7.2 |

What the route checks besides the captures:

- F5 Apply reaches in sync in 28 ms. The model origin is the Editor
  document, and History records the load with origin Editor Apply.
- Before and after Apply the angle line shows `session: 90`, then
  `session: 45`, as published (never reformatted). Editing the text hides the
  hints and the status says "text differs"; the preview caption says
  "last applied · text differs".
- The binding of the applied labels completes: 12 of 12 vertices, 16 of 16
  edges, 6 of 6 faces (24 engine facets), 1 of 1 bodies. A click on a facet
  in the preview moves the caret to line 52, face 2.
- ▶ runs `gogo` in the session. The energy afterwards is
  `3.8467589036770962`, equal to a fresh `evolver.exe` run of the same bytes
  as a 17-digit string. Run selection of `g 5` gives `3.8465883556210652`,
  equal to the CLI, and History records it with origin `editor`.
- F9 publishes `breakpoint gogo 65`; Continue sends the ordinary reply `q`
  and `gogo` finishes. F9 again sends `unset breakpoints`, because the engine
  cannot unset one breakpoint (2333).
- Design Detach opens a new untitled Editor document whose text is exactly
  the design's generated datafile, and loads nothing (generation unchanged).
- Leaving the Editor gives the console back to its dock.

Task 30 gate (ProgramRunner): template 01 Design Solve gives energy
`0.90514465511741737` before and after the change; see
[../ide-task-30/checks.txt](../ide-task-30/checks.txt).

## For your review

1. After Detach the Design workspace's Study panel stays docked at the right
   of the Editor (`detach.png`), which squeezes the Editor and preview. No
   card hides it. Options: hide Design-only docks when the Editor is shown,
   or leave it as is.
2. The Model preview of an unapplied document (`detach.png`) shows the
   session's current geometry under "not applied · Apply (F5) loads this
   document". Plan 5.x says an out-of-sync document shows the last applied
   geometry; for a document that was never applied there is none, so the
   preview shows the session. Keep, or blank the preview for never-applied
   documents?
3. The route's "gogo finishes (7 ms)" is the time until `idle()` returned,
   which can be before the engine reports busy. The 17-digit CLI equality of
   the energy printed afterwards is the check that `gogo` ran. No change
   proposed; noted so the number is not read as gogo's run time.
