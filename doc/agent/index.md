# Surface Evolver agent guide index

The desktop has three workspaces. **Evolve** drives a live engine session:
the model, the viewport, the Inspector and History. **Design** edits a fluid
design document and generates a datafile from it. **Editor** edits `.fe`
datafiles and command scripts. The engine is the numerical authority. Quote
values from `state_get`, `results_get`, `moments_get` and `checks_get`, never
from a screenshot or the viewport.

## First steps

1. Call `session_open`. Use explicit sessions throughout.
2. Read the guide for the task in front of you (table below). If your tool
   list holds only core tools (lean profile), call `tool_describe` with the
   names of the tools the task needs before you use them.
3. For live help, loop on `chat_wait` and answer with `chat_reply`
   (`evolver://guide/ui-assist`).
4. Before you finish, call `session_summary`.

## Guides

| Guide | Read it for |
|---|---|
| `ui-assist` | Chat, the overlay, consent levels, plans, `ui_act` and the fix ledger |
| `tutorials` | "How do I ...": finding, offering and making a tutorial, and helping inside one without doing the step |
| `editor` | Reading, marking and proposing changes to an open datafile |
| `design` | Creating, editing, generating and applying a fluid design |
| `sketch-operations` | Polygon sketches in `design_edit` |
| `cad-import` | STEP/IGES import into Design |
| `fluid-statics` | Intake, units, acceleration fields, channels, solve and verify |
| `physics` | Analytic references: `acceleration_compute`, `scales_compute`, `oracle_solve` |
| `study` | Study schedule options and their limits |
| `critical-fill` | `critical_fill_find` events, brackets and convergence |
| `limit-search` | `limit_search_find` signed Bond, gas volume or runtime parameter crossing of a body extreme (SE-FIT 1a, A2); `limit_family_find` the same limit over gravity orientation angles (SE-FIT A5); `cold_branch_start` reruns a gap cold (B3) |
| `mesh-target` | `mesh_target_check` one resolution rule and a facet budget, measured after relaxation (SE-FIT C1); `mesh_cleanup` checkpointed collapse and swap trials (SE-FIT C2); `mesh_loop` relax, measure, clean or refine and relax again within limits (SE-FIT C3); `point_classify` minimum, saddle or marginal for a converged state, on a saved copy, and `saddle_escape_start`, its separate opt-in (SE-FIT C4); `mesh_distribution` free-edge lengths or free-facet areas in fixed bins, with outliers (SE-FIT C5) |
| `topology` | `topology_get` voxel topology (advisory) |
| `moments` | `moments_get` volumes, first moments and centroids |
| `jobs` | Jobs, sweeps, saved case queues (`case_queue_create`, `case_queue_check`, `case_queue_run`), exports and `replay_cli` |
| `research` | Research projects, targets, gates and provenance |
| `matlab-contract` | Input and result files for MATLAB scripts |

## Toolsets

- **core**: sessions, engine commands, state, elements, history, `issue_record`,
  `issue_list`, `session_summary`, `ui_ask`.
- **assist**: chat, overlay, Editor help, tutorial state, plans and `ui_act`.
  These need an attached GUI; a headless server returns an error.
- **design**, **jobs**, **physics**: fluid design, budgeted jobs and analytic
  references.
- **research**: projects, targets, evidence and reports.
- **advanced**: `actions_list` and `action_run` for registry actions.

## Rules that apply everywhere

- Respect the user's consent level and the project budget. Only the user can
  raise a budget or approve a human review.
- When a tool, control or feature fails or cannot be used, call `issue_record`
  right away (`evolver://guide/ui-assist`, "Broken things").
- A finished command, job or iteration count is not a convergence claim.
