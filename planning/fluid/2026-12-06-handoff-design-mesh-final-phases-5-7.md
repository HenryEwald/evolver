# Handoff: finish the Windows finalization of plan 2026-12-05 (phases 5-7)

Paste the block below into a Claude Code session on the Windows machine with
the pinned kit. It continues
[the Windows finalization prompt](2026-12-06-windows-finalization-prompt.md)
(read it in full: its rules still apply) from phase 5.

```text
Resume the Windows finalization of
planning/fluid/2026-12-05-design-mesh-implementation-plan.md at phase 5.
Work in the worktree C:\Users\Henry\Documents\Research\evolver-design-mesh-final
on branch claude/loving-goldberg-42vj92 (head 598a58e8 plus the handoff
commit, or later). Push only to that branch. Do not open a PR.

Read first: CLAUDE.md, root and gui/ AGENTS.md, gui/README.md ("Pinned
Windows kit", "Windows package"), the original prompt
planning/fluid/2026-12-06-windows-finalization-prompt.md (rules and phases
5-7 apply unchanged), and the evidence so far:
planning/gui/validation/2026-12-06-design-mesh-final/{README.md,checks.txt,
r10-gates.txt}.

Done and committed:
- Phase 0 merge (061aeee5). Main had taken D-255/D-256, so the branch's
  fixed-field decision is D-257.
- Phase 1 builds and baseline; Windows reproduces the step-6 pairs.
- Phase 2: R10 decided (no schedule or template-15 change; seed and
  averaging fixes deferred with reasons), R4 deferred. Plan notes are in
  the plan's step 5 and step 6 "Final status" paragraphs.
- Phase 3 byte refresh (c767b891): 01-13 and 10's lens seed; unit 333
  suites, 11374 passed, 0 failed.
- Phase 4 routes (598a58e8): all pass except fluid-vanes 90/119 (same 29
  FAILs on main control build 5bae62dd, pre-existing) and channel-physics
  4679/4680 (add2 long-run failure, also on main's tutorial-practice
  matrix). fluid-results needed a verify fix (template 10 lens seed),
  now 309/309.

Builds (unchanged since 598a58e8, all current):
- Engine/CLI, TDM-GCC 10.3: build-native-final (bin/evolver-engine.exe,
  bin/evolver.exe).
- GUI, GUI unit, MCP, Qt 6.8.3 + MinGW 13.1.0: build-gui-final
  (gui/bin/evolver-gui.exe rebuilt for the fluid-results fix;
  evolver-gui-unit.exe and evolver-mcp.exe from phase 3).
- Control: C:\Users\Henry\Documents\Research\evolver-main-control
  (detached 5bae62dd = main before the merge), GUI in build-gui-control,
  no engine build: pass -Engine <this worktree>\build-native-final\bin\
  evolver-engine.exe.

Phase 5 was started and then stopped when the PC was put to sleep. Its
partial per-route snapshot (108 of 144 routes started) is
build-gui-final/matrix-partial.txt (untracked). Rerun it in full; do not
splice the partial results in. Start it with absolute paths, because
regressions.ps1 resolves -Out through the .NET current directory, which
is not the PowerShell location:
  $w='C:\Users\Henry\Documents\Research\evolver-design-mesh-final'
  Set-Location $w; [Environment]::CurrentDirectory=$w
  planning/gui/validation/regressions.ps1 -Build build-gui-final `
    -Engine "$w\build-native-final\bin\evolver-engine.exe" -Parallel 4 `
    -Out "$w\build-gui-final\matrix" `
    -Summary "$w\planning\gui\validation\2026-12-06-design-mesh-final\regressions.txt"
Run it in the background and let it finish; channel-physics alone takes
2-4 hours. Check first that no other session's route runner is active
(other sessions on this machine ran GUI routes during phase 4, which made
long routes slow and caused focus flakes).
Failures already seen in the partial run, to classify against the control
build (rerun each alone first; most ide-port-* and files were reproduced on
a pre-change control in the steps 1-3 close-out,
planning/gui/validation/2026-12-05-design-mesh-native/checks.txt):
acceleration-ui, critical-fill, critical-point, files, ide-editor, ide-math,
ide-port-* (aliases, arrays, attributes, chrome, debugger, element-flags,
element-ops, element-values, file-commands, integrands, internals, lexical,
macros, metric-view, output, periodic, quantity-methods, references,
selectors, special, strings, targets, torus-display,
transform-definitions, view-transforms), output-settings, selection.
Give one verdict per route: fixed, reproduced on control, or new (fix or
report). Record in checks.txt and regressions.txt.

Phase 6 (bin/ and installer) and phase 7 (close the plan) are as in the
original prompt, with these notes:
- bin/: the main checkout's bin/ (C:\Users\Henry\Documents\Research\evolver
  \bin) holds another session's main-branch builds. Do not overwrite them
  without asking the user. The previous session proposed copying into
  this worktree's bin/ instead; ask the user which they want.
- Installer: packaging/windows/stage.ps1 -GuiBuild build-gui-final
  -EngineBuild build-native-final -Out build-package-design-mesh, then
  selftest.ps1 -Installer <setup.exe>. Add an entry to
  planning/gui/release-checklist.md with the hashes.
- Phase 7: the plan needs final status notes under steps 1-4 (steps 5 and
  6 have them, uncommitted work is committed with this handoff). Replace
  2026-12-05-next-session-prompt-steps-5-6.md,
  2026-12-06-windows-finalization-prompt.md and this file with a short
  pointer note. Update planning/gui/STATUS.md.
- Decision number collision: the local main checkout (unpushed commit
  63f99aed, another session) also uses D-257 for "Engine preconditions for
  the Hessian family". Report it; whichever branch merges second must
  renumber. Do not renumber without the user.
- Record in planning/gui/fix-ledger.md (main checkout, untracked) the
  fluid-vanes viewport failure and the channel-physics add2 engine loss.

Final report as in the original prompt.
```
