# Session loop

Runs a long campaign as a chain of headless Claude Code sessions. Each session
starts with a fresh context, reads a handoff file, works, rewrites the handoff
and exits; the driver then starts the next one. Sessions wind down before the
context fills or the usage limits run out, and the driver waits for the usage
windows to reset before it starts another.

## Parts

| File | Role |
|---|---|
| `loop.py` | Driver. Starts `claude -p --output-format stream-json`, reads the stream, publishes budgets to `state/<name>/live.json`, kills a session that ignores a hard wind-down, waits for usage resets between sessions, keeps the PC awake while it runs. |
| `loop_hook.py` | Hooks, passed with `--settings` so interactive sessions never load them. SessionStart injects the handoff; PostToolUse posts a soft or hard WIND DOWN notice; PreToolUse limits a hard wind-down to reads, campaign edits and git; Stop keeps the session working while budgets remain and requires an updated handoff and a clean index before it ends. |
| `campaigns/<name>/config.json` | Workdir, model, permission mode and every threshold. |
| `campaigns/<name>/prompt.md` | The first user message of each session. `{session}`, `{workdir}`, `{campaign_dir}`, `{handoff}` are filled in. |
| `campaigns/<name>/templates/` | Charter, handoff and ledger copied into the workdir by the setup script. |
| `state/<name>/` | Untracked: `driver.log`, `state.json` (history, last limits), raw session streams in `runs/`, `STOP`. |

## Budgets

- **Context.** The driver computes it from each main-thread assistant message
  (`input + cache_read + cache_creation` tokens) and divides it by
  `context_window_tokens`. Soft at `context_soft`, hard at `context_hard`.
- **Usage limits.** The stream carries `rate_limit_event` messages with the
  utilization and reset time of the `five_hour` and `seven_day` windows. Soft
  and hard thresholds apply during a session. `start_below_*` decides whether
  a new session may start; if not, the driver sleeps until that window's reset
  time. Between sessions it refreshes stale data with a tiny Haiku call.
  `start_below_seven_day` (0.82) leaves weekly room for your own use.
- **Time.** `session_max_minutes`: soft at 85 %, hard at 100 %.
- **Hard grace.** A session still running `hard_grace_minutes` after a hard
  notice is killed (process tree), and the next session resumes from the last
  handoff and commits.

## Lean start

Each turn re-reads the whole context, so the context a session starts with is
paid on every turn. The driver starts sessions lean by default:

- `mcp_config` `null`: `--strict-mcp-config` with an empty server list, so
  no MCP servers or claude.ai connectors load. Give a list of JSON files to
  load only those, or `"inherit"` for the normal set.
- `setting_sources` `project,local`: user settings, user plugins and user
  hooks do not load. The loop hooks come through `--settings` and still apply.
  Set `effort` in the config, because the user's effort setting no longer
  applies.
- `disable_slash_commands`: no skills or commands listing.
- `tools`: only the named built-in tools.
- `drop_env`: environment variables removed from the session.

For the GUI campaign this cut the starting context from about 39k to about
22k tokens. The driver logs each session's starting context and stores it as
`first_context` in the history. The context thresholds are low (soft at about
100k tokens, hard at about 135k) because a fresh lean session costs less than
the late turns of a long one. The prompt also tells sessions to keep build
logs, whole files and full screenshots out of the context.

## GUI quality campaign

```powershell
tools/session-loop/setup-gui-qa.ps1          # worktree ../evolver-gui-qa, branch gui-qa-loop, seeded planning/gui-qa/
tools/session-loop/run-gui-qa.ps1 -DryRun    # show the command and prompt
tools/session-loop/run-gui-qa.ps1 -Window    # run in its own console window
tools/session-loop/run-gui-qa.ps1 -Status    # history and latest limits
tools/session-loop/run-gui-qa.ps1 -Stop      # wind down and end after the current session
```

The loop ends when the handoff says `STATUS: DONE` or `STATUS: BLOCKED`, on
`STOP`, after `max_sessions` (0 = no limit), or after
`max_consecutive_failures` failed sessions. Read `planning/gui-qa/LEDGER.md`
and `git log gui-qa-loop` in the worktree for progress.

Sessions run with `permission_mode` `auto`: the auto-mode classifier approves
or refuses each action, and a refused action fails without a prompt. Use
`bypassPermissions` only on a machine you are willing to let the agent change
freely.

## Engine overhaul campaign

[The engine overhaul plan](../../planning/engine/2026-12-25-engine-overhaul-plan.md)
runs as the `evolver-2` relay, in the worktree `../evolver-evolver-2` on branch
`relay/evolver-2`. That relay has its own driver, so `loop.py` has no campaign
folder or run script for it here. The handoff is `.relay/evolver-2/HANDOFF.md`
(ignored by Git). Read
[the ledger](../../planning/engine/engine-overhaul-loop/LEDGER.md) for task states,
baseline hashes, speed and decisions. `build-baseline/` holds the frozen engine
that every task is compared against; never rebuild or replace it.
