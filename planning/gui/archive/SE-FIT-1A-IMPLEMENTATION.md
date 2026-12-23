# SE-FIT 1a implementation handoff

Branch `claude/admiring-dirac-vdqef6`, from `plan/se-fit` at `d65a59b`.
The card is **not complete**. The cloud session delivered the engine-side search,
the measurement path and the MCP job. It also measured a bracket through the
real engine. It could not do the Windows, real-window and UI work. Evidence:
[se-fit-1a/checks.txt](../validation/se-fit-1a/checks.txt).

## Delivered

| Item | Where | State |
|---|---|---|
| Signed search core (domain, polarity, one midpoint per round, explicit event band, unresolved reasons, attempt ledger) | `gui/fluid/limitsearch.{h,cpp}` | unit + portable harness |
| B1 stage-aware watch, B2 one verified retry | same, used in `gui/mcp/tools_limitsearch.cpp` | unit + real kill / deadline faults |
| A1 model-frame body extent from engine element pages | `gui/fluid/bodyextent.{h,cpp}` | unit |
| A2 signed-load adapter (dimensionless Bond, exact applied-value check) | `gui/fluid/limitadapter.{h,cpp}` | unit + real engine |
| `limit_search_find` job (jobs toolset, destructive, consent ask) | `gui/mcp/tools_limitsearch.cpp`, guide `limit-search` | unit + real headless job |

Measured: Bo in [0.375, 0.4375] for plane z = 0.413 L0 ± 1e-3 (G-2). The
linked runs are named in the evidence. The 0.413 plane was chosen from pilot
data. It does not come from the mockups.

## Windows continuation

The separate Windows checkout uses the same branch at `aee310ed` plus the UI
changes. Study > Limit search and its Results report share the private job
with MCP. The typed Shell dispatch freezes the current design. There are no
new live engine commands or protocol fields. Use the [guide](../../../gui/user-guide.html#limit-search)
and [checks](../validation/se-fit-1a/checks.txt) for the current workflow, native
measurements, provenance, visual verdicts and regression failures.

The original cloud checklist below is retained for provenance. The pinned
build, unit suite, signed-Bond form, results, native test registration,
G-2 CLI replay, mesh sensitivity study and SDK checks have now been exercised.
Keep this card open for remaining visual and regression gates and scientific
review. The combined acceleration field is essential to the interior-bubble
fixture. Volume and general runtime adapters remain separate.

## Original cloud checklist (historical)

1. Run a pinned Qt 6.8.3 / MinGW 13.1 build of `evolver-gui` and
   `evolver-gui-unit`, then run `ctest -R gui-unit`. The cloud used Qt 6.4 with
   scratch-only shims. Rebuild `evolver-engine.exe`, because the job's
   expected engine build changes. Copy all three into `bin/` and check each
   with `cmp`.
2. Run `tools/regression/check.ps1 -Plan` with the changed files:
   `gui/fluid/limitsearch.cpp`, `bodyextent.cpp`, `limitadapter.cpp`,
   `gui/mcp/tools_limitsearch.cpp`, `hosttools.cpp`, `version.cpp`,
   `toolregistry.cpp`, `tools_catalog.cpp` and `gui/automation.cpp`. Then run
   these routes: critical-fill, fluid-sweep, ui-sweep, fluid-results,
   fluid-core, design-workspace, checkpoints, session, files, agent and
   agent-attach.
3. Build the Study → Limit search panel and its Results view (geometric event,
   convergence and Hessian shown separately). Add a `--verify-limit-search`
   route and register it in `main`, CMake, the regression routes and the
   inventory. Add a `gui/help/controls.json` entry, a coverage CSV row, and
   updates to the user guide and README. None of this exists yet.
4. Check in a real window that a camera orbit leaves the measured extent
   unchanged (A1 never reads camera fields; only the unit test covers that
   now).
5. Compare screens 01, 02 and 03 in dark and light themes through
   `se-fit-mockups/compare.html` using actual captures, with a verdict for each
   screen.
6. Replay the two G-2 linked runs in the CLI to a relative energy of 1e-12.
   Run a finer-mesh study before claiming mesh resolution (one refinement
   moved zmax by about −1.1e-3 but kept the bracket).
7. Run `gui/mcp/python/test_mcp.py` plus `--verify-mcp-equivalence` and
   `--verify-mcp-attach`.
8. Get a scientific review of the restoring assumption. The bubble stays
   interior only because of the generator's existing rotation/gravity-gradient
   field, with acceleration model "both". The "gradient" model alone zeroes
   the uniform Bond load, so the adapter refuses it.
9. Tracked separately: the volume and general runtime A2 adapters, and the
   1b screen-02 retry UI. D-228 recovery is untouched.
