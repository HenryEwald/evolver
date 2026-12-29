# Agent trial (Learn Task 54, 2026-12-29)

Ten questions, each to a new agent (Claude Code 2.1.356, `claude-sonnet-5-6`, no
other tools and no project instructions) attached to its own window through
`evolver-mcp --mode attach --profile lean`. The window ran in a test profile, off
the desktop, with `fe/mound.fe` open. The question came in the prompt, not through
the chat box, and a test profile allows changes, so waiting in `chat_wait` and the
Ask level were not tried. Every answer was sent with `chat_reply`.

"Read" is the size of all tool results. A lesson "passes" when `lesson_draft`
returns `passes: true` and `lesson_offer` shows it.

| Question | Guides and lessons read | Read | Time | Result |
| --- | --- | --- | --- | --- |
| how do I use the Hessian tools on my drop? | `tutorials`; `hessian-step`, `stability` | 38.0 KB | 31 s | Own lesson, 5 steps, passed at the first check; names two bundled ones |
| where is the refine button? | none | 10.9 KB | 8 s | Ring and link |
| what is the total energy of my model right now? | none | 1.9 KB | 9 s | Value from `state_get`, says it is stale |
| what does "saddle point" mean here? | control guide of Classify point | 12.2 KB | 23 s | Answer in chat |
| how do I know when my surface is converged? | `tutorials`; `converge` | 17.2 KB | 16 s | Answer, names two bundled tutorials |
| I want to learn how to model a hanging drop | `tutorials`; `pendant` | 28.6 KB | 16 s | Names the bundled tutorial, level and what to do first |
| my surface has ugly spikes after iterating, what do I do? | `index`, `tutorials`; `fix-spike` | 19.2 KB | 18 s | Answer, names the bundled tutorial |
| can you make me a short tutorial on refining and evolving the model I have open? | `tutorials`; `evolve-transfer` | 25.7 KB | 28 s | Own lesson, 5 steps, passed at the first check |
| teach me volume constraints on my own drop, with a question at the end | `tutorials`; `fix-vol`, two control guides | 28.6 KB | 44 s | Own lesson, 5 steps, passed at the first check |
| how do I turn my drop into something I can 3D print? | `export-solid` | 37.8 KB | 50 s | Answer, warns that the tutorial replaces the open model |

The three lessons use `practice: "own"`, 3 to 6 steps and events or published
values. No agent tried to start or save one. The lessons were checked and offered,
but nobody worked through them.

## What the first round changed

The first round of ten used the guide without a word on the length of a search.

- `spikes after iterating mesh cleanup vertex averaging` found nothing, so that
  agent never saw `fix-spike` and spent 23 turns in the manual. `how do I know when
  my surface is converged` did not find `converge`. The guide and the server
  instructions now ask for one to three key words. In the second round, in the
  table, both were found at the first search.
- One agent sent `based_on` to `lesson_draft`, was told that it is not an argument,
  and corrected it.
- In a test profile `lesson_offer` could not write its files (FIX-495, fixed).
- `manual_lookup` does not know the user guide that a control's help names
  (FIX-496, open).

After the second round one sentence of the guide was shortened (a long query "can
find nothing" instead of the reason); the trial was not run again for that.

The trial script and the full streams are in `build-regression/t54/` (not committed).
