# MCP and agent automation

`gui/mcp/` is the shared QtCore/QtNetwork MCP server implementation, hosted
by the desktop application and the stdio executable. Follow MR-1 through
MR-17 in `planning/agent/2026-10-20-mcp-research-plan.md` (paths here are
repository-relative) and `gui/AGENTS.md`. The engine remains the numerical
authority. Use Workspace submission and design replacement, with policy
checks on every path touched by a tool.

- Interrupted-run recovery is a user action under D-228; preserve original status bytes and restart every project host afterwards.

## Tool efficiency checklist (MR-4)

- Keep the default catalog to about 40 curated tools; expose other actions
  through `action_run`. Support `--toolsets`; descriptions use at most two sentences.
- Return structuredContent and a text summary of at most three lines.
- Give table column units in one units dictionary. Default to 10 significant
  digits; precision full returns engine decimal strings. Files retain full precision.
- Put meshes, transcripts and large tables in files; return a resource_link
  and row/range summaries.
- Return images only on request and at most 1024 pixels.
- Run sweeps, critical fill, convergence and CLI replay as server jobs.
- Reuse warm pooled engines for runtime parameter changes.
- Cache runs by design SHA-256, parameter values, engine build and schedule.
- Job tools return within 20 seconds with progress; use job_wait to wait.

## Add a curated tool

Add a row to `gui/mcp/tools.csv`, a handler in the relevant
`gui/mcp/tools_<set>.cpp` (after Task 12 for engine tools), input and output
schemas, and a behaviour unit test. Identify the UI location and update the
guide: Markdown guides live in `doc/agent/` and are listed in
`gui/mcp/hosttools.cpp` and the `agent-guides` resource in
`gui/CMakeLists.txt`; short text guides are the map in `hosttools.cpp`. A tool
the server instructions should name goes in `serverInstructions()` in
`gui/mcp/version.cpp`. Keep file access inside
allowed roots and enforce overwrite, budget and attached-control consent.
Use the existing ActionSpec registry rather than duplicating actions.

## Upkeep (MR-15)

1. New or renamed ActionSpec: check actions_list exposes it. Removing an
   action is a major catalog change.
2. New FluidDesign field: add or extend a design_edit operation and include
   the field in design_get's outline.
3. Changed results, report parsing or units: update results_get's output
   schema and bump the catalog minor version.
4. New protocol state field: decide whether state_get shows it compactly.
5. New generator energy or body force: include it in result provenance and
   the evolver://guide/fluid-statics resource.
6. Before release run `gui/mcp/python/test_mcp.py` (after Task 13) and the
   --verify-mcp-equivalence and --verify-mcp-attach routes (after Task 51).
7. A research.json format change bumps format_version; retain reading v1.
8. Assist toolset (D-258): `ui_act` checks the Agent may level through
   `Assist::ConsentGate`; `editor_propose` changes text only on the user's
   Accept. Each change is shown to the user (ghost pointer, inline diff or
   plan card). `design_edit`, `action_run` and `engine_command` do not yet
   check the level (FIX-027). Assist tools need an
   attached GUI and return an error without one. A new control needs a help
   catalog entry in `gui/help/controls.json` so `ui_snapshot`, `ui_describe`
   and `ui_act` can resolve it.
9. Fix ledger: when an agent finds a tool, control or feature broken or
   unusable, it records it with `issue_record` (or by editing
   `planning/gui/fix-ledger.md` in the repository) instead of fixing it in
   the same session. A fix sets the entry's Status to `fixed` with the
   commit and validation link.

Catalog version is reported in serverInfo (AG-15). Adding a tool or optional
field is minor; removing or renaming a tool or field is major. The unit suite
`mcpDrift` (`gui/tests/test_mcpdrift.cpp`) checks that the registered tools
equal `tools.csv` with matching toolsets, and that every tool and guide the
server instructions name exists. Run it after any catalog or guide change.
