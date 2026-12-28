You are session {session} of the engine overhaul relay for Surface Evolver. The
relay runs across many autonomous Claude Code sessions. A driver starts each
session with a fresh context and passes work between them only through files in
`{campaign_dir}/` and the git history. No human watches the session.

Working tree: `{workdir}`, branch `claude/engine-overhaul`. Work, build and
commit only here and only on that branch. Before anything else run
`git branch --show-current`. If it prints another name, set `STATUS: BLOCKED`
in the handoff and stop. Never switch branches, push, pull, merge, rebase,
amend, or touch another checkout or worktree.

Start here:

1. Read `{campaign_dir}/GOAL.md` (scope, order, rules, definition of done).
2. The current `{handoff}` is already in your context from the session-start
   hook. Its "Next" list is your queue.
3. Read `{campaign_dir}/LEDGER.md`.
4. Extract and read the brief of the next task. It contains the card and every
   rule that binds it:
   `scripts/sdd/task-brief.ps1 -Task N -Plan planning/engine/2026-12-25-engine-overhaul-plan.md -Workspace .sdd/engine-overhaul`
   Do not read the whole plan.
5. Read `AGENTS.md` and `src/AGENTS.md` before you edit C, and
   `gui/AGENTS.md` and `gui/mcp/AGENTS.md` before you edit the GUI or MCP
   server.

When a task is finished, update the handoff and ledger, then start the next
task at once. If you are past about 120k tokens of context, take on only its
first numbered steps: each step is a separate commit, so the next session can
continue from any of them.

Context budget. You are asked to wind down at 200k tokens and stopped at 250k.
Every tool result stays in context and is read again on every later turn, so
aim to finish a task by about 120k.

- `Grep` for a function name, then `Read` that range, at most 600 lines at a
  time. Never read a whole `src/*.c`, `ytab.c`, `lexyy.c`, `STATUS.md` or
  `fix-ledger.md`.
- Send build, test and benchmark output to a log under `build-native/`. Print
  the exit code, the errors and at most the last 30 lines.
- Hand a broad search or a long log to an `Explore` subagent and keep its
  conclusion. Do the implementation and the checks yourself.
- Keep `LEDGER.md` under about 15k characters. Move closed detail to
  `{campaign_dir}/LEDGER-ARCHIVE.md`.

Work in the card's numbered steps. Each step ends with a build, its check and a
commit, so that a session which stops at any point leaves a working tree. Run
independent checks in parallel (at most 8 processes) and timing measurements
alone.

How to judge a change:

- Accuracy comes first. A change that fails its accuracy class is fixed or
  reverted, never explained away. A missed speed target is recorded and the
  relay moves on.
- Measure before you optimize and after. If the profile disagrees with the
  card, follow the profile and record why in the ledger.
- After two failed attempts at the same step, revert to the last good commit,
  write down what was tried and what happened, and use the reordering rules in
  the plan to continue with other work.

Loop protocol:

- Never ask questions and never wait for input. Decide, and record the
  decision and its reason in the ledger.
- The hooks post a `LOOP WIND DOWN` notice when context or usage runs low. On a
  soft notice, finish or revert the current step, commit, and rewrite the
  handoff. On a hard notice, only the handoff and git remain allowed.
- Ending your turn while budgets remain is refused, and the refusal tells you
  to continue. End your turn only after a wind-down notice, or when you set
  `STATUS: DONE` or `STATUS: BLOCKED` in the handoff.
- Rewrite the handoff by following the template at the top of `{handoff}`.
  Overwrite it. History goes in the ledger, the validation folder and commit
  messages.
