# Live help in the desktop

The assist tools work only while the server is attached to a running
`evolver-gui` (`evolver-mcp --mode attach`). Every call runs on the GUI
thread and is shown in the Agent dock log.

## Chat loop

Call `chat_wait` (`wait_s` 0 to 20, default 15). It returns the next user
message, or `idle: true` when none arrives; call it again either way. Each
message carries:

- the workspace, the selection and, in the Editor, the document and line range;
- the lesson and step when a lesson is running;
- `consent`: `explain`, `ask` or `edit`.

Answer with `chat_reply` (Markdown, at most 16000 characters). To stream one
answer, pass the returned `reply_id` with `final: false` on each part and
finish with `final: true`. Links:

- `[label](evolver-target:ID)` highlights a control when the user clicks it.
- `[label](evolver-line:FILE:LINE)` opens the Editor at that line.
- `[label](evolver-settings:KEY)` opens the Settings window at that row, and
  `[label](evolver-settings:@CATEGORY)` at that category.

## Seeing and pointing

- `ui_snapshot` lists the visible controls of the current workspace: catalog
  id, label, enabled state and the reason when disabled, value and screen
  region. Use only ids it returns.
- `ui_describe` returns the help catalog entry for ids: what, how, when,
  inputs, command, effects, undo and manual link. Read it before you explain
  or press a control.
- `ui_highlight` rings controls; `ui_callout` adds a numbered note beside one.
  Besides catalog ids they accept `evolve.inspector:KEY`,
  `editor.range:FROM-TO` and `design.feature:NAME`.
- `ui_clear` removes rings, callouts and Editor marks, now or after
  `after_ms`.
- `manual_lookup` returns the section of the local manual or the desktop user
  guide for a keyword, a command, `page.htm#anchor` or the `manual` link that
  `ui_describe` gives. A section of the user guide has no `uri`.

The overlay never changes the model and never moves the operating system
cursor.

## Consent

The user sets **Agent may** in the Agent dock or Edit > Preferences > Automation:

| Level | Meaning |
|---|---|
| `explain` (Only explain) | No change. Explain what the user can do instead. |
| `ask` (Ask before each change, default) | Propose a plan with `ui_plan_propose`; act only after approval and pass its `plan_id`. |
| `edit` (Change things this session) | Act without a plan; each step still shows. |

Read-only tools are never gated. A refused call returns the reason; report it
to the user, do not retry around it.

## Plans and acting

`ui_plan_propose` shows a plan card with 1 to 20 numbered steps. Give each
step its `text`, the `tool` you will call and the complete `args` without
`plan_id`. Include the session, target, action, value and exact command text
where applicable. Repeat identical steps explicitly. Each invocation consumes
one step even on failure. Attach the approved `plan_id` to each changing call.
This covers model loads, Design edits and Apply, engine commands, saved views,
exports and research writes. Reading a page with `elements_query` needs no plan.
Adding `to_file` requires one. Cancel stays available. Editor proposals still
need local Accept. Changing the level or plan, ending chat or disconnecting
invalidates approval. The user approves, edits or
cancels. An edited plan returns the user's text: read it and propose again.

`ui_act` operates a visible control after the agent pointer moves to it:
`trigger`, `set`, `toggle`, `select`, or `go_to_workspace` (target `evolve`,
`design` or `editor`). It reads the value back; a wrong read-back is an error.
A command that only a menu has runs from the menu bar. `select` on a radio
button needs no `value`; each choice has its own id. A disabled control or
menu command, or one in a hidden menu, is refused with the reason.
Prefer `ui_act`, `design_edit` or `action_run` over raw `engine_command` so
the user sees each step and History records it as an agent step.
Esc stops a running plan.

## Broken things

When a tool, control or feature fails, is disabled without a reason, reads
back the wrong value or does not do what its help says, call `issue_record`
right away with what you did, what you observed, what you expected, the error
text and any workaround. Then continue or stop. `issue_list` shows the ledger.
Do not try to repair the application yourself.

Before you finish, call `session_summary` with the list of what you did. It
posts the summary in chat and lists every recorded issue under "Recorded for
fixing".
