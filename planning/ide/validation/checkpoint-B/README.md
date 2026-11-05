# Checkpoint B: writing help (Tasks 10-17)

Captured 2026-11-04 by `--verify-ide-writing` (38 checks, all PASS, see
[../ide-task-17/checks.txt](../ide-task-17/checks.txt)) in the real window at
1600 px wide, off the desktop, on a temporary copy of `fe/mound.fe`. Each
`*-side-by-side.png` puts the mockup card (left, cropped from
`planning/ide/mockup-v1.png`) beside the Editor capture (right).

| File | Shows | Mockup region |
|---|---|---|
| `writing-dark.png`, `writing-light.png` | Whole window with the completion popup open after `13   9 10 co` on line 45; outline, breadcrumbs and status row filled | main window |
| `card-A-side-by-side.png` | Context completion in an edge row: `constraint` first, its manual excerpt and link | card A |
| `card-B-side-by-side.png` | Method catalog after `method fac` with element types and ∇/H marks; `facet_2form_sq_integral` has no H | card B |
| `card-C-side-by-side.png` | Structure help for `boundary 2 parameters 1`, checklist `✓x1 ✓x2 ○x3` after `x2:` | card C |
| `hover-side-by-side.png` | Hover on face 2's `-10`: edge 10, its use in face 2, its other use, attributes, footer actions | main window hover |
| `card-I-side-by-side.png` | Hover on `hessian`: manual text from `doc/commands.htm#hessian` and the warning that quantity `wet` has no Hessian | card I |
| `card-L-side-by-side.png` | The contact-angle wall snippet after its tab walk, with the stops still outlined | card L |

What the route checks besides the captures: Enter and Tab accept; accepting
with two carets completes both; Esc closes; the checklist changes as `x1:`,
`x2:`, `x3:` are typed; the hover opens after 450 ms (not at 250 ms) and closes
after the pointer leaves; F1 opens `doc/commands.htm#hessian`; the snippet tab
walk visits `2 | wall | x | 0 | -cos(angle*pi/180)*z | 0`, the last Tab ends
it, and the whole text matches the expected text byte for byte.

Measured: completion popup open 2 ms after the second typed character on
`mound.fe` (budget 50 ms, plan 5.4).

Fixed during this card:

- The route's crops ignored the 1.5 device-pixel ratio, so the side-by-side
  images showed the wrong part of the editor. They now crop in device pixels.
- The structure help opened on top of the completion popup (card B) and over
  a snippet being walked (card L), where it also listed `formula` as missing
  because the caret was still on the header line. The structure help now
  steps aside while the completion popup is open or a snippet walk is
  active, and comes back when the popup closes.

Deviations from the mockup, for approval:

- Completion documentation pane (cards A, B): it shows the first sentences of
  the manual topic, not the mockup's one-line summary with the file's own
  values ("Here: 1 table top (x3 = 0)"). The constraint number list after
  `constraint ` does show the formula.
- Card A lists `constraints` (an accepted datafile synonym) and has no
  `user` row because `mound.fe` declares no extra attributes.
- Card B badges read `method`, with the element type in the detail column;
  the mockup puts the element type in the badge.
- On the selected popup row, the grey detail text is hard to read against
  the selection colour.
- Hover card: no reference-count badge and no session row (the text is not
  applied, so it is out of sync; the session row is unit-tested with
  `inSync=true`). Shortcuts sit inline after each footer action rather than
  under it.
- Card C signature line is plain, without the bold current component.
- Card L: no "Tab next · Shift+Tab back · Esc done" hint line.
- When the caret is in the lower part of the view the popup opens above the
  line (card A capture), as Scintilla's own lists do.
- The status row reads `CRLF` because the working-tree `fe/mound.fe` is
  checked out with CRLF (`git ls-files --eol`: `i/lf w/crlf`).
