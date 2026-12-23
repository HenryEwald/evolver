# Planning

Plans, decisions, status and evidence. Nothing here is compiled, although some
GUI routes and tools read files under `gui/`, `gui-qa/` and `ide/`.

## Where things go

| Folder | Holds |
| --- | --- |
| `agent/` | MCP server, agent automation and research coordination |
| `development/` | [Session workflow](development/WORKFLOW.md) and remaining issues |
| `engine/` | The C engine: upstream merges and performance |
| `fluid/` | Fluid modeler, capillary channels, tanks and vanes |
| `gui/` | Desktop app. [STATUS](gui/STATUS.md) is current state, [DECISIONS](gui/DECISIONS.md) the D-nnn record, [fix-ledger](gui/fix-ledger.md) defects, [protocol](gui/protocol.md) the frozen contract, [GUI_PLAN](gui/GUI_PLAN.md) the original plan |
| `gui-qa/` | GUI quality campaign, driven by `tools/session-loop` |
| `ide/` | Editor workspace |
| `viewport/` | Viewport work (complete, evidence and archive only) |
| [ideas.md](ideas.md) | Unplanned feature ideas |

## Rules

1. Name a new document `<area>/YYYY-MM-DD-topic-kind.md`, in lower case. Kinds
   are `design`, `plan`, `tasks`, `prompts`, `handoff`, `review` and `proposal`.
   Use the date it was started. Give each plan a `Status:` line near the top.
2. Undated names are only for living documents that are kept current. Adding
   one means adding it to the list in `tools/development/layout.ps1`.
3. When the work is merged or superseded, `git mv` its documents to
   `<area>/archive/` and fix the links to them. Leave a document in place while
   source code or `research/` evidence cites its path.
4. Evidence goes in `<area>/validation/<topic>/`: a compact `checks.txt`,
   summaries and only the captures a reader needs. Raw logs, process IDs and
   route output stay in an ignored `build-*/` folder.
5. `gui/STATUS.md` holds current state. Keep about ten session entries and move
   older ones to `gui/archive/`.
6. Archived documents and evidence are historical. Paths written in evidence
   text are as recorded and may predate a move; use `git log --follow`.

`tools/development/layout.ps1` checks the names and locations. It runs with
`session-close.ps1`.
