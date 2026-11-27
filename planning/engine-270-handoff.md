# Handoff: Surface Evolver 2.70a engine merge (branch `engine-2.70`)

Written 2026-11-25 for a Codex session that will finish this work. Read the
root `AGENTS.md`, `gui/AGENTS.md` and `src/AGENTS.md` before you edit those
directories.

## Goal

The user asked for three things:

1. Merge upstream Surface Evolver 2.70a into this fork, which was on 2.30c.
2. Update the Qt GUI so that it works with the 2.70a engine.
3. Use the 2.70a CLI for future pure terminal tests.

They also asked for the result to be committed, and for a smoke check of both
the terminal CLI and the GUI.

## Current state

The work is on branch `engine-2.70`. The latest commit is `ad8af94f`,
"engine: merge Surface Evolver 2.70a into the fork". It contains every `src/`
change, plus the protocol-test updates for constraint numbering and
`view_matrix`.

### Uncommitted GUI and docs changes (finish, verify, commit)

| File | Change |
|---|---|
| `src/bridge.c` | Each `texts` row publishes an optional `size` (`text_chunks[i].vsize`). The build string is now "Surface Evolver 2.70a real bridge". The PERMLOAD comment is updated. |
| `gui/actions.cpp` | The `display.text_add` template is now `{name} := display_text({x},{y},{size},{text})`. It has a new `size` parameter (default 0.04). The `hidden_surface`/`H` entry is removed from `displayKeys`. |
| `gui/display.cpp` | Parses the optional `size` (NaN when absent). Removes the `hidden_surface` flipKeys entry. |
| `gui/scenerenderer.h` | `Text` gains `double size`. |
| `gui/viewport.cpp` | Text pixel height is `size*height()`, clamped to 4..512, with a line step of `1.3*size`, as in `glutgraph.c`. Without `size` it falls back to the legacy 18 px. A change in `size` triggers a repaint. |
| `gui/verify_displaytext.cpp` | Uses 4-argument `display_text` and passes `size` 0.04 to the form. |
| `gui/verify_visualstyles.cpp` | Removes the engine `hidden_surface` toggle checks, which can no longer be reached. |
| `gui/commands/coverage.csv` | The `display.hidden_surface` row is now `excluded_reviewed`, with a reason. |
| `gui/protocol/schema.json`, `planning/gui/protocol.md` | Document the optional, additive `size` field. Protocol v1 stays frozen and the field is optional. |
| `gui/protocol/test_real_engine.py` | Uses 4-argument `display_text`, with size 0.0625 because it is binary-exact. Expects `'size':'0.0625'`. |
| `gui/console/assist.cpp`, `gui/user-guide.html`, `AGENTS.md`, `CLAUDE.md` | The version text now says 2.70a. |

Do not commit `tools/session-loop/`. It is untracked, it was created by the
user or by another session, and it is not part of this work.

## Build trees (one toolchain each, never mixed)

| Tree | Toolchain | Contents |
|---|---|---|
| `build-native-270/` | TDM-GCC 10.3 | 2.70a `bin/evolver.exe` (terminal CLI) and `bin/evolver-engine.exe`. Configured with `EVOLVER_OUTPUT_DIRECTORY=build-native-270/bin`. |
| `build-gui-270/` | Qt 6.8.3 with MinGW 13.1.0 | `gui/bin/evolver-gui.exe` and `evolver-gui-unit.exe`. Configured with `EVOLVER_OUTPUT_DIRECTORY` set to `build-gui-270/bin`. |
| root `bin/evolver.exe`, `build-native/` | TDM-GCC 10.3 | Still the 2.30c baseline, kept for comparisons. |

Every build tree must set `EVOLVER_OUTPUT_DIRECTORY`. Without it the build
writes to repo `bin/`, and a failed link there once deleted the 2.30c CLI.
The existing `build-gui/` writes to a different path
(`C:/Users/Henry/Documents/evolver/bin`), so leave it alone.

### Rebuild commands (PowerShell, repo root)

```powershell
$env:PATH = "C:/TDM-GCC-64/bin;" + $env:PATH
cmake --build build-native-270 --parallel 4

# new shell, so the GUI kit's runtime DLLs are not mixed with TDM-GCC's
$env:PATH = "C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;" + $env:PATH
cmake --build build-gui-270 --parallel 8
```

The engine was rebuilt after the `bridge.c` edits. The GUI was last built
before the `hidden_surface` removal and the `verify_visualstyles.cpp` edit,
so rebuild it. Windows locks the exe while a GUI process runs.

## Verification so far

- **Terminal smoke: PASS.** Command:
  `cmake "-DEVOLVER_EXECUTABLE=build-native-270/bin/evolver.exe" -P scripts/smoke.cmake`
  (`Smoke energy: 6 -> 4.90465376266204`).
- **Real-engine protocol suite: PASS, rc=0, all groups, including the new `size`.**
  Command: `py -3 gui/protocol/test_real_engine.py build-native-270/bin/evolver-engine.exe`
- **GUI unit tests: PASS.** Command:
  `ctest --test-dir build-gui-270 -R gui-unit --output-on-failure`.
  This build predates the `hidden_surface` edits, so rerun after the rebuild.
- **GUI real-window regressions: not finished.** The command was:
  ```powershell
  planning/gui/validation/regressions.ps1 -Build build-gui-270 `
    -Engine build-native-270/bin/evolver-engine.exe -Out build-gui-270/regressions -Parallel 4
  ```
  Output goes to `build-gui-270/regressions-run.txt`, which is written only at
  the end. 101 of 127 routes had started. The `channel-physics` route was
  still running after more than 90 minutes in its `circle-solve-t20-add1`
  solve.
  - This is not a 2.70a regression. A CLI replay of the same solve took
    61m48s in 2.30c, which ended at energy -0.783668481354512 with 38951
    vertices. 2.70a runs at the same pace.
  - The two versions' meshes differ slightly (about 10126 vs 10146 vertices
    at the same point). Expect small numeric differences in the fluid routes.
  - The route has no timeout, so it is simply slow.
  - **Open, check first:** both 2.70a runs of this solve died without
    printing an error, at about the same time (02:39–02:40):
    - The CLI replay exited after 72m58s during the final converge loop. It
      never reached its `print total_energy`. Its output is in the previous
      session's scratchpad `cp/out270.txt`, and it ended at energy about
      -0.7836668488.
    - The GUI route's process exited with no further lines in `checks.txt`.

    A new `tools/session-loop/` appeared at 02:36, so an outside kill is
    possible. A 2.70a crash late in a long solve is also possible; one
    candidate is memory growth from weeding or refining.
  - To check, rerun the replay alone and record the exit code. Code 3 means
    `abort()`; `0xC0000374` means heap corruption.
    1. Copy the generated datafile
       `build-gui-270/regressions/channel-physics/circle-solve-t20-add1.generated.fe`.
    2. Rebuild `solve.cmd` from the `fluid_solve := { ... }` block in
       `circle-solve-t20-add1.solve-progress.txt`.
    3. Append `fluid_solve`, `print total_energy`, `print vertex_count`, `q`
       and `q`.
    4. Run `build-native-270/bin/evolver.exe -f solve.cmd c.fe`.
    5. Compare with 2.30c `bin/evolver.exe`, which finished normally.
  - If processes from that run are still alive (`evolver-gui` started
    01:03:57, `evolver` started 01:26:53), kill them before rebuilding.

### First full-suite attempt: partial, mostly invalid comparisons

- **The runner died with exit 255 and wrote no summary.** That was about
  02:40, the same time as the deaths above.
- **107 route folders exist in `build-gui-270/regressions/<route>/checks.txt`.**
  About 45 routes have FAIL lines.
- **Most failures are not real.** They are "exact fresh CLI parity" checks:
  about 58 `gui/verify_*.cpp` routes hard-code the reference CLI as repo
  `bin/evolver.exe`, which is still 2.30c. Five more use
  `build-native/bin/evolver.exe`, also 2.30c. Comparing a 2.70a engine to a
  2.30c CLI is invalid, so these fail by design.
  - About 21 routes already use the `evolver.exe` next to the engine
    (`QFileInfo(engine.executablePath()).dir().filePath("evolver.exe")`).
    That is the right pattern.
  - Fix: replace the hard-coded paths with that pattern, or add one helper,
    so `-Engine build-native-270/bin/evolver-engine.exe` pairs with
    `build-native-270/bin/evolver.exe`. Then rerun.
- **Failures that are probably real 2.70a differences.** Triage each after the
  CLI fix:
  - **`ide-port-*` source catalogs:** routes that parse
    `src/datafile.lex`, `src/command.yac`, `src/quantity.c` and `src/lexinit.c`
    (internals, quantities, quantity-methods, references, special, strings,
    torus-display, element-ops, metric-view, view-transforms, aliases). Their
    expected counts are 2.30c's: 2.70a has 127 `basic_gen_methods`, 114
    internal variables and new tokens. Update the catalogs and expectations
    to the 2.70a sources.
  - **`display-entry`:** "viewport GPU triangle buffer omits the engine's
    hidden facets" may relate to the removed `hide_flag` or a changed facet
    `UNSHOWN` handling.
  - **`selection`:** periodic copy picking fails ("0 copies cover the picked
    pixel"). 2.70a changed `display.c`/`graphgen.c` torus handling, including
    the new detorus `'D'`.
  - **`fluid-gg`:** "GG1-sphere-open real engine load" fails, so a generated
    fluid datafile does not load in 2.70a. Look at the route's stderr for the
    parse error.
  - **`quantity-tools`:** the `everything_quantities` keyword model does not
    load with 1.
  - **`session-files`:** permanent-defined `permload` and `addload`.
  - **`ide-port-periodic`:** a vertex `axial_point` does not load.
  - **`agent-attach`, `mcp-capture`, `research-ui`, `agent`, `automation`:**
    probably environment issues (MCP relay or settings paths), not the
    engine. The `evolver` MCP server also failed to connect in this session.
- **Routes that never started:** about 20, including `channel-physics`,
  which never finished. They need a rerun.

## Remaining tasks, in order

1. Kill any leftover `evolver-gui` and `evolver` processes from the earlier
   run, then rebuild `build-native-270` and `build-gui-270`.
2. Rerun the GUI unit tests.
3. Point every route's reference CLI at the `evolver.exe` next to the engine
   (see "First full-suite attempt" above). Without this, the parity results
   are meaningless.
4. Run the routes most affected by this change first:
   `-Routes displaytext,visualstyles,display,actions,bridge,state`. Check the
   exact route names in `planning/gui/validation/regression-routes.txt`.
   Then run the full suite. Skip `channel-physics` with `-Routes`, or let it
   run for over an hour.
5. Triage each FAIL route.
   - First compare with 2.30c by running the same route with
     `-Engine build-native/bin/evolver-engine.exe` and the same GUI. Note
     whether `build-native` is configured with `EVOLVER_BUILD_ENGINE=ON`.
   - Classify each failure as one of:
     - (a) a GUI dependence on 2.30c behavior: fix the GUI or the test.
     - (b) a merge bug: fix `src/`.
     - (c) an accepted upstream numeric change: update the expectation, and
       name the cause in a comment.
6. Commit the GUI and doc changes as a separate commit. End the message with
   `Co-Authored-By:` per repo practice. Commit or push only what the user
   asked for: they asked for commits on this branch, not for a push or a
   merge to `main`.
7. Run the smoke check on the GUI build again, for example
   `--verify-displaytext` in a real window. Never use an offscreen or
   headless Qt platform.
8. Update the memory note and docs if you change behavior.

## Known 2.70a behavior differences (not merge bugs)

- **`display_text`:** takes 4 arguments, `(x,y,height,string)`. The height is
  in window units; 0.04 is typical (`doc/commands.htm` in 2.70).
- **Constraint numbering:** named constraints are numbered after numbered
  ones. In 2.30c the first named constraint got 0. Tests must look numbers up
  by name; generated fluid datafiles use numeric constraints and are
  unaffected.
- **`view_matrix`:** an assignment redisplays by itself.
- **`H` key:** the `H` graphics key and `web.hide_flag` are gone, and facets
  always fill. The bridge publishes `hidden_surface: true` as a constant.
- **`show_trans` keys:** 2.70a also accepts `(on)`/`(off)` suffixes on
  `B v w b e E T` in `grapher.c`. The GUI could use them for idempotent
  setters later. This is optional, not required.
- **`hessian_normal`:** uses the rewritten `new_calc_vertex_normal`, so
  `catbody` after `hessian` gives a different result (7.94446 vs 7.97992).
  With `hessian_normal off` the Hessian is identical.
- **Threaded runs:** `-p2` on `fe/column.fe` drifts about 3e-9 from serial.
  The drift is deterministic and depends on the thread count; the cause is
  not found. It is not caused by the new TH_CALC_FACET_VOLUME or
  TH_CALC_EDGE_CON_VOLUME tasks. Open, low priority.

## Upstream bugs already fixed in commit `ad8af94f` (do not revert)

- **`src/quantity.c`, threaded Hessian:** `m_quanrowstart` is set for
  THREADS. This is D-175 and is still unfixed upstream.
- **`src/quantity.c`, `m_hess_hash_search`:** the `(col,row,...)` parameter
  order is restored. The 2.70 ANSI rewrite swapped it, which gave error 3362
  under `-p`.
- **`src/method1.c`:** the `circ_debug` parameter order is restored.
- **`src/evalmore.c`, `PRINTFHEAD`/`ERRPRINTFHEAD`:** a string with no
  arguments is copied into a `temp_calloc` buffer, with `%%` collapsed. The
  old `sprintf(msg,s)` overflowed the heap.
- **`src/tmain.c`:** calls `bridge_model_reset()` where 2.70 dropped
  `reset_web()`. Without it the first model stays at generation 0 and the
  engine aborts.
- Fork features re-applied on 2.70:
  - bridge hooks
  - sandbox checks (5902, 5903)
  - `bridge_system`
  - `HeapWalk` memory
  - thread fixes (`thread_element_band`, `waitproc`, InterlockedDecrement)
  - MinGW `_setjmp` define
  - psapi link

## Not done; ask the user before starting

- **`doc/` and `fe/`:** neither has been merged from 2.70. The fork edited 9
  upstream doc pages; the in-program `help` reads `doc/`. The extracted 2.70
  tarball was in the previous session's scratchpad, which may be gone.
  Download it again from
  `facstaff.susqu.edu/brakke/evolver/downloads/evolver-2.70.tar.gz` into its
  own empty directory.
- **Packaging:** `packaging/windows/stage.ps1`, `evolver.iss`,
  `selftest.ps1` and `NOTICES.txt` still say 2.30c. Any executable change
  invalidates the recorded installer hashes. This is a release decision.
- **Engine paths:** `gui/README.md` still points to the
  `build-native/bin/evolver-engine.exe` path and the 2.30c installer name.

## Windows shell gotchas

- Bash heredocs drop backslashes. Write Python patch scripts to a file
  instead.
- Some files are CRLF. Patch them on LF-normalized text and restore the
  original line endings.
- In PowerShell, quote `"-DCMAKE_POLICY_VERSION_MINIMUM=3.5"`.
- `git commit -F -` from a here-string failed. Write the message to a file
  instead.
- An MSVCRT `abort()` exits with code 3, and `0xC0000374` means heap
  corruption.
