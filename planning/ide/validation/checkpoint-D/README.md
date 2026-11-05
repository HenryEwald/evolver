# Checkpoint D: diagnostics and format (Tasks 23-26)

Captured 2026-11-05 by `--verify-ide-diagnostics` (54 checks, all PASS, see
[../ide-task-26/checks.txt](../ide-task-26/checks.txt)) in the real window at
1600 px wide, off the desktop, with the real engine. The route works on a
temporary copy of `fe/mound.fe`. Each `*-side-by-side.png` puts the mockup
card (left) beside the Editor capture (right).

| File | Shows | Mockup region |
|---|---|---|
| `diagnostics-dark.png`, `diagnostics-light.png` | Whole window with `no_refne` typed on line 46 and face 2 listing `6` for `-6`: squiggles, gutter marks, "loop breaks at vertex 7", Problems with 8 rows, status `✖ 4 ⚠ 2 ⓘ 2` and `Preview: rejected line 52` | main window, legend 9 and 12 |
| `card-D-side-by-side.png` | Ctrl+. on face 2: the problem text, then "Change 6 to −6" and "Reverse the whole loop" | card D |
| `card-D-dark.png`, `card-D-light.png` | The same, in each theme | card D |
| `card-F-side-by-side.png` | Edges 13-16 before and after Ctrl+K Ctrl+F on the edges section | card F |
| `problems-dark.png`, `problems-light.png` | The Problems tab: filter row, severity, place, message, lightbulb fix, source | legend 12 |
| `engine-output-dark.png`, `engine-output-light.png` | Engine output: the preview engine's stdout, then its stderr in red, verbatim | legend 12 |

What the route checks besides the captures:

- On open, the preview engine accepts mound.fe (1.3 s after open, 0.1 s of
  engine time). Problems lists two infos: face labels skip 6, and the open
  body.
- Typing `no_refne` gives the local warning in 277 ms, with the mockup's text
  "Unknown edge attribute no_refne. Closest datafile keyword: no_refine."
- The preview answers 1.4 s after the keystroke. Its verdict matches a fresh
  `evolver.exe -x` run of the same bytes (exit code), and Engine output holds
  the CLI's first diagnostic line verbatim.
- Breaking face 2 gives the loop error in 283 ms, with card D's two fixes in
  order. The preview rejects at line 52 (1.3 s). The CLI also rejects the
  same bytes, with exit 2112 and
  `DATAFILE ERROR 2112: Inconsistency in face 2, edge 6 tail vertex disagrees with previous head.`
  Engine output holds that line verbatim.
- Ctrl+. "Replace with no_refine" restores line 46 byte for byte. The
  Problems lightbulb "Change 6 to −6" restores the whole file byte for byte.
  The preview then accepts again.
- Ctrl+K Ctrl+F on the edges changes only those rows, and the token stream is
  unchanged. Edges 13-16 match card F. One Undo restores the bytes.
  Shift+Alt+F formats the whole file with the same tokens, and one Undo
  restores it.
- `#define X 1` after `read` is a warning within 1 s. Undo restores the file.
  The file on disk is never written.

Evidence from the cards:

- Task 23 ([../ide-task-23/checks.txt](../ide-task-23/checks.txt)): every
  error rule was run against `evolver.exe -x`.
- Task 25 ([../ide-task-25/checks.txt](../ide-task-25/checks.txt)): the 30
  samples the formatter changes give the same 17-digit energy after `g 2`.

Fixed during this phase:

- `blockShape` (structure help, Task 14) asked a string model for one
  constraint integrand component per dimension. `doc/constrnt.htm` says the
  string model has a single component, and `fe/slidestr.fe` has only `c1`.
- Ctrl+K Ctrl+F reached the workspace's Ctrl+F (Find) before the chord. The
  second key of a Ctrl+K chord is now handled first, and a bare Ctrl press
  keeps the chord open.
- Engine rows name a line, not a token, so they now mark only the gutter. A
  red squiggle over the whole of line 52 hid the one under the `6`.

Rulings and deviations, for approval:

- **R-1 (Task 26): `no_refne` is an engine warning, not a refusal.** Card 26
  expects the preview engine to reject `no_refne` at line 46. The engine
  (and `evolver.exe -x`, exit 0) prints only
  `WARNING 2110: Unexpected token: no_refne` and loads the file. The preview
  reports that warning at line 46, and the status says
  `Preview: accepted 0.1 s · 1 warning`. The rejection path is checked with
  card D's broken face, which both the preview and the CLI refuse. The mockup's
  second Problems row ("Preview engine rejected the file at line 45") appears
  for that case at line 52.
- **Ctrl+. is a menu, not a hover card.** Card D shows the quick fixes as a
  popup under the row. Ctrl+. opens a menu with the problem text above its
  fixes, at the caret.
  - "Show loop in preview" is missing; it needs the preview (Task 29).
- **The Problems filter row is inside the tab.** The mockup puts it on the
  right of the bottom tab bar. It is the first row of the Problems tab, so it
  does not show over the other tabs.
- **Import diagnostics are listed as well** ("local · importer"), as card 24
  requires. For card D's break, the importer adds two rows: the face loop and
  body 1's edge 6. So Problems shows 8 rows, not the mockup's 3.

Changes after the checkpoint D review (2026-11-05):

- **The three local rules the engine only warns about are warnings.** An
  unknown word in an element row (IDE-L01, engine `WARNING 2110`), an
  undefined `quantity` in a row (IDE-L02, `WARNING 2115`) and `#define`
  after `read` (IDE-L11, `WARNING 2853`) are now local warnings, matching
  `evolver.exe -x`, which loads all three. An unknown header keyword, an
  undefined constraint or boundary and the other error rules stay errors,
  because the engine refuses them (Task 23 cross-check). With both edits in
  place the status reads `✖ 4 ⚠ 2 ⓘ 2`.
- **Inline hints sit on their own chip.** "loop breaks at vertex 7" is red on
  a dark red chip (mockup `#f3a19d` on `#3b2526`), and every hint has a 1 px
  rim, so none blends into the current-line band (`#262d36`), which the old
  hint background (`#2b313a`) almost matched.
- **Every popup has a light frame.** Hover card, completion, structure help,
  Go to anything and all menus (Ctrl+. quick fixes, Insert, breadcrumbs,
  Problems) use one frame colour (`#6b7686` dark, `#9aa4b2` light) from
  `popupstyle.h`. Menus also take the mockup's `.pop` background and
  selection colours. Evidence: `popup-hover-side-by-side.png`,
  `popup-completion-side-by-side.png`, `popup-goto-side-by-side.png` and the
  refreshed card D captures.
- **The closed-loop hint `⟳ 1→2→6→5` moves to Task 29** (card text updated).
- Routes `ide-diagnostics` (54/54), `ide-writing` (35/35),
  `ide-navigation` (58/58) and `ide-editor` (44/44) pass; `gui-unit` passes.
