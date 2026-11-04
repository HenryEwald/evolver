# Checkpoint A: Editor core (Tasks 1-9)

Captured 2026-11-04 by `--verify-ide-editor` (34 checks, all PASS, see
[../ide-task-9/checks.txt](../ide-task-9/checks.txt)) in the real window at
1600 px wide, off the desktop, on a copy of `fe/mound.fe`.

| File | Shows | Mockup region |
|---|---|---|
| `editor-dark.png`, `editor-light.png` | Whole window in the Editor workspace: Editor ribbon (File, Edit, Navigate, Insert, Run, View), activity bar, Project / Outline / Bookmarks, editor tab and breadcrumbs, bottom panel tabs, right panels, status row | main window, legend 1-5 |
| `editor-detail-dark.png`, `editor-detail-light.png` | The editor: section words, header block fold markers, element labels, edge and face references (negatives in their own colour), attributes, comments, macros; the caret on face 2's `-10` with the matching current line | main window, legend 7, 9 (colours only) |

Working now: QScintilla 2.14.1 editor; per-line datafile tokenizer from the
engine's keyword tables and the curated contexts; folding by section, header
block and `{ }`; brace matching; auto-close of `( [ { "` and `/*`; auto-indent
after `{` and declaration headers; Ctrl+/ and Shift+Alt+A comments;
multi-cursor (Alt+click, Alt+drag columns, Ctrl+Alt+Up/Down, Ctrl+D,
Ctrl+Shift+L); change bar; byte-exact open and save (encoding, per-line
newlines, trailing newline); disk-change prompt; the Editor replaces Author in
the workspace selector and in the Design ribbon menu.

Placeholders, by the card that fills them: outline, fold summaries and inlay
hints (Task 12); completion, hover, snippets (13-16); navigation and search
(18-21); Problems and format (23-25); Apply, Run, session values, preview and
inspector (27-29); minimap and split (32). Their ribbon buttons are disabled
with that card number in the tooltip.

Deviations from the cards, for approval:

- Task 2: the unit harness starts a `QGuiApplication`, which cannot hold a
  widget, so the QScintilla smoke check runs in the Task 3 route instead.
- Task 3: Scintilla's dwell timer does not fire for a window off the desktop,
  so hover timing will use the editor's own 450 ms timer. Restyling one
  keystroke in 3000 lines measured 4-5 ms (budget 8 ms).
- Task 8: ribbon buttons are local actions of the workspace for now; their
  `ActionSpec` registry entries and coverage rows move to Task 35 so the
  action inventory changes once. `ideTabs` is a `QTabBar` (with a stacked
  page area), not a `QTabWidget`, so the breadcrumb bar can sit between the
  tabs and the editor as in the mockup.
- The window keeps the main status bar under the Editor's own status row.

Revision 2026-11-04, after review: the fold markers were QScintilla's boxed
tree markers, drawn white with a black minus in both themes. They are now the
mockup's dim chevrons (down when open, right when folded) with no tree lines,
coloured `#8a93a0` in dark and `#6b7380` in light. QScintilla's marker colour
setters skip markers it did not allocate, so `FeEditor::applyTheme` colours
the fold markers through Scintilla directly. The captures above are from the
rerun (route PASS).
