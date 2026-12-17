# Starting context map (B3 step 5, 16 December 2026)

Operation, owner, evidence, decisions, closest routes. Source paths start at
`gui/`. Read the owner first; add a new owner only for a concrete exception.

| Operation | Owner | Evidence | Decisions | Closest routes |
|---|---|---|---|---|
| Accepted command, its ID, group and settlement | `commandhistory.h` `CommandHistory::Journal`; `workflow.cpp` recordHistory | [B1](../architecture-b1/checks.txt), [S1](../architecture-s1/checks.txt) | D-269 | evolution, model-history, console |
| History drawer, replay eligibility, exported script | `historyscript.h`, `modelhistory.cpp`, `files.cpp` exportHistoryScript | [H3/H4](../architecture-h1/checks.txt) | D-208 | model-history, evolve-history, files |
| Checkpoints, autosave, recovery, cleanup | `checkpoints.cpp` (removePair, ownership, scanForRecovery) | [H1](../architecture-h1/checks.txt), [I4](../architecture-i4/checks.txt) | - | checkpoints, session |
| Engine replacement and restart | `Shell::replaceEngine` (`shell.cpp`), Startup options | [H2](../architecture-h2/checks.txt) | D-003 | model-history, startup, startup-failure |
| Editor run and save | `ide/editorworkspace.cpp`, `ide/programrunner.cpp`, `ideshell.cpp` | [I2](../architecture-i2/checks.txt), [F3](../architecture-f3/checks.txt) | D-238 | ide-editor, ide-session |
| Project files and edit previews | `files.cpp`, project edit preview | [F1](../architecture-f1/checks.txt), [F2](../architecture-f2/checks.txt) | - | files, project |
| Engine reads and geometry transactions | `engine.cpp` read slot, geometry clock | [T1](../architecture-t1/checks.txt), [T2](../architecture-t2/checks.txt) | - | inspector, mesh |
| Viewport picks | picture generation check in the viewport | [T4](../architecture-t4/checks.txt) | - | selection, pointer |
| Results provenance and replay | results ledger, replay cache | [N1](../architecture-n1/checks.txt), [N5](../architecture-n5/checks.txt) | - | fluid-results |
| Fluid physics numbers | generator, Bond and tension reference | [N2](../architecture-n2/checks.txt), [N3](../architecture-n3/checks.txt), [N4](../architecture-n4/checks.txt) | D-270 | fluid-walls, constraint-surfaces |
| Agent consent and attached control | `assist/consentgate.cpp`, `automation.cpp`, `Mcp::effect` | [U2](../architecture-u2/checks.txt) | D-258, D-263 | agent-attach, agent-overlay |
| Studies (regime map, critical fill) | `Mcp::StudyHost`, typed first answers | [S4](../architecture-s4/checks.txt) | - | regime-map, critical-fill, research-ui |
| Settings and preferences | settings source (D-275) | [S5](../architecture-s5/checks.txt), [S3](../architecture-s3/checks.txt) | D-275 | settings, startup |
| Verification routes and runner | `verificationroutes.inc`, `verificationroutes.cpp`, `planning/gui/validation/regressions.ps1` | [B2](../architecture-b2/checks.txt), [R1](../architecture-r1/checks.txt) | D-273 | any; inventory: route-inventory.ps1 |
| Test output isolation | `testwritepolicy.h`, runner Out reservation | [R0](../architecture-r0/checks.txt) | - | all routes |

A missing link means that card has no checks file of that name; search
`planning/gui/validation/architecture-*` for the card letter.
