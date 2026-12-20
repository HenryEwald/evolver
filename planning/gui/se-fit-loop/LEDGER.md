# SE-FIT relay ledger

Keep under about 15k characters. Move closed items to LEDGER-ARCHIVE.md.

## Environment
- Main checkout, branch `claude/admiring-dirac-vdqef6`.
- GUI: `build-gui` (Qt 6.8.3, MinGW-w64 13.1.0). Engine: `build-native`
  (TDM-GCC 10.3). Executables copied to `bin/` after every build.
- Session 33-34 engine SHA-256 B902069F685A8B48AA5544C6C731E914D1CF1AD315942912D3EE9493AF4BB78A.
- Session 35 engine 781923E8... (rebuilt from unchanged src, not bit-identical).
- MCP host: `build-mcp-gui` (EVOLVER_BUILD_MCP=ON, this checkout).

## Card status
| Card | State | Evidence |
|---|---|---|
| A1 | delivered, screen verdicts partial | se-fit-1a/checks.txt |
| A2 signed Bo | delivered; volume and runtime adapters not started | se-fit-1a/checks.txt |
| B1 | delivered (limit search and grid) | sessions 13-19 |
| B2 | limit search qualified with replacement; fixture R script added s35, not run | sessions 20-35 |
| A3-A5, B3-B5 | not started | |
| C1-C5 | not started | |
| D1-D4 | not started | |
| E1-E5 | not started | |

## Screens
| Screen | Functional | Agent visual | User approval |
|---|---|---|---|
| 01 | PASS 33/33 | Partial | pending |
| 02 | PASS 39/39 | Fail | pending |
| 03 | PASS 237/237 | Partial | pending |
| 04-13 | not started | | |

## Decisions
- 2026-12-20: relay seeded in the main checkout (not a worktree) because
  `bin/` holds the Qt and MinGW runtime and is ignored by git.

## Decisions (relay)
- s35: build-gui cache named a moved checkout; reconfigured in place (deleted
  only CMakeCache.txt and CMakeFiles) rather than a new tree, as GOAL names build-gui.
- s35: fixture R as a separate script (check-fixture-r.py) instead of more
  lanes in check-grid.py, to keep the five-case assertions readable.

## Sessions
- 35: merged tree rebuilt; 5 sweep/limit routes PASS; bin/ evolver-engine,
  evolver, evolver-gui, evolver-gui-unit updated (cmp ok).
- 35+: see STATUS.md and checks.txt.
