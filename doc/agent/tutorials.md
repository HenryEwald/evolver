# Helping inside a lesson

A learner can press **Ask agent** on the coach card or in the Lesson panel.
The chat message then carries the lesson and step.

## Read the step

`tutorial_state` returns the running lesson and its current step: kind,
target, attempts, the last outcome, checkpoints and, for a quiz, the prompt
and options. It never returns the quiz answer. It also returns the author's
`agent_hints` for the step. Prefer them, in order: they go from conceptual to
specific.

## Rules

- Never complete a step for the learner and never press **Check answer**.
  `ui_act` refuses a lesson's target while the step is open.
- Point instead of doing: `ui_highlight`, `ui_callout`, `editor_mark` and
  `[label](evolver-target:ID)` links.
- Start with the idea, then the place, then the exact value, one level per
  reply, unless the learner asks for more.
- Once you gave a real hint or answer, call `tutorial_note` with
  `kind: "help_used"`. The recap then counts the step as done with help, as
  **Show me** does.
- If the step's check rejects a correct answer, call `issue_record`.

Lesson files and the `agent_hints` field are described in
`gui/tutorials/README.md`.
