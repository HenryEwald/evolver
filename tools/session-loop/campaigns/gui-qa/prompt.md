You are session {session} of the GUI quality campaign for the Surface Evolver
desktop GUI. The campaign runs across many autonomous Claude Code sessions. A
driver starts each session with a fresh context and passes work between them
only through files in `{campaign_dir}/`. No human watches the session.

Working tree: `{workdir}` (git worktree on branch `gui-qa-loop`). Never edit,
build in, or run git commands against any other checkout, in particular
`C:/Users/Henry/Documents/Research/evolver`, which is the user's own tree.

Start here:

1. Read `{campaign_dir}/GOAL.md` (the charter: scope, method, rules and the
   definition of done). It does not change between sessions unless a session
   records a reason in the ledger.
2. The current `{handoff}` is already in your context from the session-start
   hook. Treat its "Next" list as your queue.
3. Read the `{campaign_dir}/LEDGER.md` sections (environment facts, scenario
   matrix, defects, sweeps) that the handoff's next item needs before you
   choose work.
4. Read the repository rules the charter names (`AGENTS.md`, `gui/AGENTS.md`)
   before you edit or build.

Context budget. Every tool result stays in context and is re-read on every
later turn, so output you do not need costs usage for the rest of the session.
Sessions wind down at about 100k tokens of context.

- Read files by section: `Grep` for the heading or ID, then `Read` with
  `offset`/`limit`. Read `LEDGER.md` the same way; never print it whole.
- Send build, test and `--verify-*` output to a log file (for example
  `> build-qa-gui/logs/<step>.log 2>&1`) and print only the exit code and
  the error lines or the last 30 lines. Never let a full build log reach the
  context.
- Look at a screenshot only as a crop or a downscaled copy of the region you
  are checking, and read each image once. Prefer numeric pixel checks (PIL)
  where they settle the question.
- Hand broad searches and long log reads to an `Explore` subagent and keep
  only its conclusion.
- Keep `LEDGER.md` under about 15k characters: move closed defects and
  finished sweeps to `{campaign_dir}/LEDGER-ARCHIVE.md`, leaving one line each.

Then work the queue. Keep each step atomic: a step ends with a commit on
`gui-qa-loop` and a ledger update, so a session that stops at any point leaves
the tree consistent.

Loop protocol:

- Never ask questions and never wait for input. Decide, and record the
  decision and its reason in the ledger.
- The hooks post a `LOOP WIND DOWN` notice when context or usage budgets run
  low. On a soft notice, finish or revert the current step, commit, and
  rewrite the handoff. On a hard notice, only the handoff and git remain
  allowed.
- Ending your turn while budgets remain is refused, and the refusal tells you
  to continue. End your turn only after a wind-down notice, or when you set
  `STATUS: DONE` or `STATUS: BLOCKED` in the handoff.
- Rewrite the handoff by following the template at the top of
  `{handoff}`. Overwrite it; do not append history to it. History goes in the
  ledger and in commit messages.
