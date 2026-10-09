# R6 Constraint role (Task 56) checks

Linux development container (Qt 6.8.3 conda build, Linux engine and CLI). Not the pinned Windows kit.

- Gate: Wall sessile drop vs Constraint plane with `e1 = -cos(theta)*y`: relative
  3.1e-12 / 1.6e-12 / 1.3e-11 at the three checkpoints (limit 1e-6); fresh replays 0 (limit 1e-12). See `compare.txt`.
- Same mesh counts (5505 vertices, 16256 edges, 10752 facets), volume 1.0000000000000007 (Wall run).
- `cli-smoke.txt`: film-plane and the tube fixtures (auto, levelset, boundary) load and run `g 20` with `check` clean.
- Unit: `unit-all.txt` 87 suites, 2654 passed, 0 failed; `ctest-gui-unit.txt` passed.
