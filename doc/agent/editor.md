# Editor help

The Editor workspace edits `.fe` datafiles and command scripts. The tools
below act on documents open in it; the user's caret and focus stay where they
were.

## Reading

- `editor_get` returns the text of an open document, whole or lines
  `from`..`to`, with its path, unsaved flag, selection, caret and the list of
  open documents. Long text stops at a line end; continue from `next_from`.
- `editor_outline` returns the Outline panel: declarations, element sections
  with counts and errors, then `read` and its procedures, each with a line
  range. `depth` is 1 to 4 (default 2).
- `manual_lookup` returns the manual section for a keyword or command. Check
  syntax there, not from memory.

## Pointing

- `editor_mark` tags line ranges with numbered marks 1 to 9; the label shows
  on hover. It replaces the document's earlier marks. An empty list clears
  them. It changes no text.
- `editor_reveal` shows the Editor and scrolls a line into view with a ring,
  opening the file if needed.
- In chat, `[label](evolver-line:FILE:LINE)` opens the line.

## Changing text

`editor_propose` shows an inline diff replacing lines `from`..`to` with Accept
and Reject. The text changes only when the user accepts, as one undo step,
followed by Check. It waits up to `wait_s` for the choice; poll a pending
proposal with `proposal_id` alone. It follows the consent level
(`evolver://guide/ui-assist`).

Keep proposals small and complete: one declaration, one element block or one
procedure. Datafile syntax errors surface in the Outline and in Check; quote
them, then explain the fix.

The user's **Explain selection** and **Explain error** commands send the
selected text or the error with its line range to chat.
