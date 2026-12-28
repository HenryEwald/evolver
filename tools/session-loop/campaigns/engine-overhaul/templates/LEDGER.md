# Engine overhaul relay ledger

Keep under about 15k characters. Move closed detail to LEDGER-ARCHIVE.md.

## Environment
- Worktree `../evolver-engine-overhaul`, branch `claude/engine-overhaul`.
- Base commit: (Task 1)
- Baseline engine: `build-baseline/evolver.exe`, SHA-256 (Task 1)
- Baseline engine: `build-baseline/evolver-engine.exe`, SHA-256 (Task 1)
- `bin/` was copied from the main checkout. Its GUI executables are old until
  Task 23 rebuilds them.

## Task status
States: todo, doing, done, partial (list the open steps), dropped (say why).

| Task | State | Commit | Note |
|---|---|---|---|
| 1 Branch and baseline | todo | | |
| 2 Phase timer | todo | | |
| 3 Benchmarks | todo | | |
| 4 Accuracy gate | todo | | |
| 5 Link-time optimization | todo | | |
| 6 Topology cache | todo | | |
| 7 Linear film loops | todo | | |
| 8 Other models | todo | | |
| 9 Formula values | todo | | |
| 10 First derivatives | todo | | |
| 11 Second derivatives | todo | | |
| 12 Engine hookup | todo | | |
| 13 Vector integrals | todo | | |
| 14 Constraints and gap | todo | | |
| 15 Phase D check | todo | | |
| 16 Reuse results | todo | | |
| 17 Combined passes | todo | | |
| 18 Gap second derivative | todo | | |
| 19 `solve` command | todo | | |
| 20 Newton driver | todo | | |
| 21 Fallback, stability | todo | | |
| 22 Known answers | todo | | |
| 23 New fluid designs | todo | | |
| 24 GUI and MCP action | todo | | |
| 25 Block assembly | todo | | |
| 26 Pattern reuse | todo | | |
| 27 Thread pool | todo | | |
| 28 Bands and sums | todo | | |
| 29 Gradients | todo | | |
| 30 Threaded Hessian | todo | | |
| 31 Other loops | todo | | |
| 32 Thread phase check | todo | | |
| 33 Documentation | todo | | |
| 34 Independent review | todo | | |

## Speed against the frozen baseline
| Phase | plug | sleeve | enddrop | cube7 | plugr Newton step |
|---|---|---|---|---|---|
| A | 1.00 | 1.00 | 1.00 | 1.00 | 1.00 |

## Known failures at the baseline
(Task 1)

## Decisions
| Session | Decision | Reason |
|---|---|---|

## Tried and dropped
| Session | What | Result |
|---|---|---|
