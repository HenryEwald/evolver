# D-275 Phase 4 gate captures

Full-window captures of the Settings window, one per category, in light and
dark, taken by the `settings` route (`--verify-settings`) on `fe/cube.fe` at
commit "settings: Task 18 startup and automation pages".

Files: `phase4-<category>-<light|dark>.png` for the categories appearance,
numbers, workspaces, viewport, console, editor, tutorials, design, automation,
solver, topology, numerics, engineDisplay and startup.

Known at this gate:
- Some category and row icons are blank (palette, hash, cpu, monitor, shield,
  message-circle-question, ...). Task 19 adds the missing Lucide icons.
- The restart chip reads 1: the verification engine runs with `-p1` while the
  Threads row holds its default 0, so one Engine startup change waits for a
  restart. That is the chip working as designed.
- The store is in memory (verification), so every row shows its default.
