# Capillary channels: controller prompt with Purdue hand-off

Prepared 2026-10-30. Extends the controller prompt in
[capillary-channels-prompts.md](capillary-channels-prompts.md). The execution
contract, implementer prompt, reviewer prompt and progress form there still
apply. This file only adds a cheap worker, the Purdue GenAI Studio model, for
small pieces of a task.

## What the Purdue worker is

- Model `qwen3.8:27b` (Purdue's own pick for coding and agentic work; 3 s on a
  small test). Fallback `gpt-oss:120b` (fast, no reasoning overhead). Do not use
  `qwen3-coder:latest` (24 s on the same test).
- Text in, text out. **It has no repository access and no tools.** The
  controller pastes in every line it needs and applies, builds and tests
  every reply. The worker never runs a command.
- Deployed context is 65,536 tokens for every model. The script refuses a
  prompt above about 24,000 tokens (estimate) so reasoning and the reply fit.
- Limit: 20 requests per minute per user, about 10 concurrent calls. Over the
  limit the API can return JSON `null` instead of an error; the script exits 3.
  Send calls one at a time. Never retry in a tight loop; wait 60 s.
- The service is a shared Purdue pilot; the user confirmed this is coursework
  use. Never send the API key, the user's e-mail or other personal data.
  Source code, task text, logs and excerpts of the research sources under
  `research/jaron-2008/source/` are fine as context (the user approved). The
  script reads text files only: for a PDF, extract the needed pages to text
  first and paste excerpts, not the whole file.

Setup: the key is stored as the user-level environment variable
`PURDUE_GENAI_KEY` (outside the repository; never write it to a repo file).
A new shell picks it up. Check:

```powershell
scripts/sdd/purdue-delegate.ps1 -ListModels
```

Call:

```powershell
scripts/sdd/purdue-delegate.ps1 -Prompt .sdd/purdue/t12-prompt.md -Out .sdd/purdue/t12-reply.md `
    -Context gui/fluid/foo.h:1-120,gui/fluid/foo.cpp:40-200
```

## What to hand off, and what not

Hand off only a piece that meets all of these:

1. Output is at most about 150 lines of new text, in one or two files.
2. The prompt, with all context pasted in, is under about 12,000 tokens.
3. A check the controller runs (build, unit suite, `git diff --check`, a
   script) decides pass or fail. No check, no hand-off.
4. No judgment on physics, signs, units, ownership or threading.

Good candidates: Tier A cards (the brief already holds the exact interface and
code), unit-test bodies from a stated table of cases, JSON/CSV rows,
`coverage.csv` rows, doc paragraphs, a mechanical rename list, boilerplate
Qt/JSON (de)serialization for a stated struct, a summary of a build log's
errors, a first-draft of the report's "commands run" table from real logs.

Never hand off: Tier C cards, anything touching `src/*.c` control flow
(`kb_error` longjmp, memory macros), physics gates and tolerances, the
engine-authority and `applyDesignEdit` rules, review verdicts, rulings,
checkpoint packets, commits, anything that needs to read more than the pasted
context. The reviewer prompt is never run by the Purdue model.

## Controller prompt

```text
Continue the capillary channels implementation using
planning/fluid/2026-10-23-capillary-channels-plan.md (read sections 0, 3
and 8 only), planning/fluid/capillary-channels-prompts.md (execution
contract, implementer and reviewer prompts) and this file. Follow the
controller prompt in capillary-channels-prompts.md for setup, tasks, review,
fix rounds, rulings and checkpoints. This file adds the Purdue hand-off. No
subagents unless the user asks.

Cost goal: you (the expensive model) plan, integrate, build, test, judge and
commit. The Purdue worker drafts small pieces. Aim to send it every piece that
qualifies; do not force a piece that does not.

Setup addition: run purdue-delegate.ps1 -ListModels once. The script finds
the key itself (process variable, user variable, then .sdd/purdue/key.txt);
do not check or print the key yourself, and do not conclude it is missing
from an empty $env:PURDUE_GENAI_KEY alone. Only if the script itself fails,
record the script's error line in progress.md as "Purdue unavailable", tell
the user, and continue the task yourself; never block on it.

For each task, after extracting the brief:
1. Split the work into pieces. Mark each piece KEEP (you do it) or SEND
   (Purdue drafts it) using the rules in "What to hand off". Write the split
   to .sdd/capillary-channels/purdue-log.md (one line per piece).
2. For each SEND piece write .sdd/purdue/<task>-<piece>-prompt.md with:
   the goal in two sentences; the exact interface (copy declarations);
   the rules that apply (naming, REAL not double, no printf, units); the
   output format ("Reply with one fenced block per file, the first line of
   each block a comment 'FILE: <path>'. No prose."); and the check that will
   run. Paste context with -Context file:first-last, at most 600 lines per
   file. Do not say "see the plan".
3. Run purdue-delegate.ps1. One call at a time. Exit 2: shrink or split the
   piece. Exit 3: wait 60 s, retry once, then KEEP the piece. Exit 4/5:
   retry once, then KEEP.
4. Read the whole reply before using it. Apply it yourself with Edit/Write.
   Reject a reply that adds files or APIs not in the prompt, invents
   symbols (check with rg -n), or changes behaviour outside the piece.
   NEEDS_CONTEXT in a reply: supply the exact lines once; if it fails
   again, KEEP the piece.
5. Run the piece's check. On failure give the worker the real error text
   once (one fix call). If it still fails, KEEP and do it yourself. Never
   more than two Purdue calls per piece.
6. Record in purdue-log.md: piece, calls, prompt/completion tokens (the
   script prints them), outcome (used as is | edited | rejected), and your
   edit size in lines. After each task, if rejected+edited pieces are more
   than half of the SEND pieces, stop sending that kind of piece and note it.
7. Review and commit as before. The commit and review are yours. The
   implementer report lists which pieces came from Purdue (model, calls) so
   the reviewer can look at them first. A Purdue-drafted piece gets no
   lower review standard.

Context discipline for you: keep each prompt to what the piece needs; read
replies once; do not paste a reply back into your own context twice; keep
build logs in files. Work until the next checkpoint (Tasks 34, 40, 44, 51 and
the existence review after Task 49), then stop for the user as before.

Never put the key in a file, a command line, a log, a report or a commit.
```

## Log form (`.sdd/capillary-channels/purdue-log.md`)

```text
Task N piece <name>: SEND | KEEP (<reason>)
  calls <n>  tokens <prompt>/<completion>  outcome <used | edited (<lines>) | rejected (<why>)>  check <command> <PASS|FAIL>
Task N summary: sent <n>, used <n>, edited <n>, rejected <n>
```

## Open points for the user

- The key is personal to the user's Purdue account. Rotate it if it was
  pasted anywhere shared.
