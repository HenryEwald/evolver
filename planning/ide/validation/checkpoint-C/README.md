# Checkpoint C: navigation and search (Tasks 18-22)

Captured 2026-11-04 by `--verify-ide-navigation` (61 checks, all PASS, see
[../ide-task-22/checks.txt](../ide-task-22/checks.txt)) in the real window at
1600 px wide, off the desktop. The route works in a temporary project folder
holding a copy of `fe/mound.fe` and a small `mound_sweep.cmd` that uses
`angle`. Each `*-side-by-side.png` puts the mockup card (left) beside the
Editor capture (right).

| File | Shows | Mockup region |
|---|---|---|
| `navigation-dark.png`, `navigation-light.png` | Whole window: References for vertex 6 in the bottom panel and the Alt+F12 peek of edge 10 under face 2 | main window |
| `card-K-side-by-side.png` | Shift+F12 on vertex 6: edge ends 5, 6, 10; face loops 1, 2, 5 through edges; no read commands | card K |
| `card-H-side-by-side.png` | Ctrl+P `face 7`: face 7, then edge 7 and vertex 7 with their rows | card H |
| `card-G-side-by-side.png` | Project search for `angle` with comments off and `theta` typed: 6 matches in mound.fe and 2 in the script, each shown old → new | card G |
| `peek.png` | The peek alone: a read-only editor, 8 lines high, on line 42 | plan 5.2 Alt+F12 |
| `goto-dark.png`, `goto-light.png` | Go to anything with `face 7`, in each theme | card H |
| `search-dark.png`, `search-light.png` | The project search panel with `angle` → `theta`, in each theme | card G |
| `find-dark.png`, `find-light.png` | Ctrl+F `angle`: case, word and regex chips, then in-selection and highlight | plan 5.2, card G styling |
| `rename-preview.png` | F2 on `angle`, typed `theta`: 6 edits in mound.fe (lines 5, 9, 69, 72, 75, 78) and 2 in the open script, comments untouched | card G text, IDE-7 |
| `bookmarks.png` | The Bookmarks list with edge 13's bookmark after the outside edit | plan 5.3 |

What the route checks besides the captures:

- F12 from `-10` on line 52 lands on edge 10 (line 42). Alt+Left returns and
  Alt+Right goes forward.
- Activating a References row moves the caret. Esc closes the peek.
- Ctrl+F2 sets a bookmark on line 45. An edit above moves it to line 46.
- Three lines added on disk, then a reload: the bookmark finds edge 13 on
  line 48. Restoring the file puts it back on line 45. Ctrl+F2 removes it and
  its saved entry.
- Enter in Go to anything goes to face 7 (line 56).
  - Ctrl+Shift+O `@gogo` lists the 5 procedures.
  - Ctrl+G `:45` goes to line 45.
  - Ctrl+T searches the project index (built in 25 ms for 2 files).
- F3 and Shift+F3 move between matches; Esc closes the find bar.
- Replace all asks "Replace 8 matches in 2 files?". Cancel leaves disk and
  editor unchanged.
- The rename refuses `edges`. Apply changes both open documents, and one Undo
  in each restores the bytes exactly. Nothing is written to disk.

Fixed during this phase:

- A reload from disk reset the document revision, so an index of the old
  text could pass as current. Go to anything then listed face 7 three lines
  low. The revision now keeps counting across a reload.
- Shell's "Startup options" action also owns Ctrl+Shift+O and took the key
  before the editor. The editor now claims the plan 5.2 keys while it has
  focus.
- A PowerShell edit in Task 20 re-encoded two non-ASCII lines of
  `editorworkspace.cpp`: the status row's problem counts and the unsaved-tab
  dot. They are restored. The full-window captures show `✖ 0 ⚠ 0 ⓘ 0`.

Deviations from the cards and the mockup, for approval:

- Back and Forward (Task 18): an explicit navigation command (F12, Shift+F12
  rows, Go to anything, search results, bookmarks) always records the place it
  left. The "more than 10 lines" rule would not record F12 from face 2's `-10`
  to edge 10, which is exactly 10 lines, so Alt+Left would do nothing (Task
  22).
- Bookmarks are stored under `ide/bookmarks/<percent-encoded path>`, so each
  path stays one QSettings key instead of a group per folder.
- Rename (Task 21) also edits `.cmd` scripts in the project that use the
  name without declaring it, because a script's `angle := 60` sets the
  datafile's parameter in the session. The preview lists those edits per
  file. `RenamePlan::files[i]` names the file of `edits[i]`.
- Go to anything detail lists every attribute word of the row as written. For
  face 7 that is `no_refine density fixed`; the mockup shows only `fixed`.
  Line numbers follow the real file (face 7 is line 56). The mockup omits
  `mound.fe` line 3, so its numbers are one lower.
- Card K: the heading has no vertex coordinates. Rows show the arrow chain
  without bolding the vertex.
- Card G: the files filter defaults to `*.fe *.cmd` across the project folder
  (`fe/*.fe` means that folder). Opening the project search grows the bottom
  panel to 320 px so its results have room; the plan's default is 196 px.
- The `>` command list has the Editor's own commands and every registry
  action. A registry action opens its form, which sends through
  `Shell::dispatch`.

Revision 2026-11-04, after review: the project search, the find bar and Go to
anything now follow the mockup's styling (`gui/ide/popupstyle.h`).

- Inputs use the `.inp` class: monospace 12.5 px on `#1b1f24` with a
  `#46505d` border that turns accent blue on focus.
- Options and scopes are `.tog` chips: monospace 11 px. A chip that is on
  has an accent border on `#24405f`.
- Card G results:
  - file rows read "▾ mound.fe 6" in bold with a faint count, and fold on click;
  - match rows show a dim line number, then the line;
  - while a replacement is typed, the old text is struck through on red and
    the new text is on green.
- Go to anything is the mockup's `.pop` box with a shadow and an `.inp` field.
  - Each row has a coloured `.tag` chip (face, edge, vertex, body), the label,
    and the detail right-aligned and faint.
  - The selected row is `#2f4f78`.
  - The footer lists the prefixes in code type above a divider.
- The find bar uses the same chips. Its arrows and close button are plain
  glyphs.
- Light theme uses the same roles with light colours (`*-light.png`).
