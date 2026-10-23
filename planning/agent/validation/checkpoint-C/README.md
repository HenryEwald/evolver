# Checkpoint C: MCP and research UI

**Validation PASS; user approval PENDING.** Task43's isolation finding is resolved
in explicitly authorized revision round6. A traced reproduction identified the
GUI's independent two-minute Autosave dump as request3/revision3. Its verification
fixture now suspends that background writer and restores it on exit; production
autosave is unchanged and the separate checkpoints regression passes. Exact
PID/generation/revision/full-state preservation remains required; zero outgoing
user-engine control requests is an additional assertion.

Task43 passes16/16 at each actualDPR1/1.5/2 with eight converged probes per run,
bracket width0.0222222222222222 <= fixed0.05, and eight fresh CLI replays with
identical decimal energies (relativeerror0 vs fixed1e-12). Earlier five-round
failure and the new traced reproduction remain in the Task43 evidence/build tree.

Fresh Agent, Acceleration and Research UI routes also pass at all three scales.
The Research route includes the scoreboard, Figures and Connect controls, using
synthetic evidence in disposable project copies; no thesis trace was approved.
These captures replace older missing raw artifacts on this checkout. Their SHA256
hashes are in captures.txt; raster files remain untracked.

Native/Qt builds, CLI smoke,198unit suites/7663checks, officialSDK10groups,
affected regressions,194package hashes and portable22checks pass.
SELF-REVIEW specPASS/qualityAPPROVED; independent review PENDING.
No campaign/release approval is inferred; checkpointD/source-dependent work remains
incomplete. No installer was executed and nothing was published.

| Route | Actual DPR | Capture | Pixels |
| --- | --- | --- | --- |
| critical-fill | 1 | [panel.png](../../../../build-mcp-gui/task-43-r6-fixed-critical-fill-dpr1/panel.png) | 283x1708 |
| critical-fill | 1 | [results.png](../../../../build-mcp-gui/task-43-r6-fixed-critical-fill-dpr1/results.png) | 1200x720 |
| critical-fill | 1 | [window.png](../../../../build-mcp-gui/task-43-r6-fixed-critical-fill-dpr1/window.png) | 1200x720 |
| critical-fill | 1.5 | [panel.png](../../../../build-mcp-gui/task-43-r6-fixed-critical-fill-dpr15/panel.png) | 425x2598 |
| critical-fill | 1.5 | [results.png](../../../../build-mcp-gui/task-43-r6-fixed-critical-fill-dpr15/results.png) | 1800x1080 |
| critical-fill | 1.5 | [window.png](../../../../build-mcp-gui/task-43-r6-fixed-critical-fill-dpr15/window.png) | 1800x1080 |
| critical-fill | 2 | [panel.png](../../../../build-mcp-gui/task-43-r6-fixed-critical-fill-dpr2/panel.png) | 566x3464 |
| critical-fill | 2 | [results.png](../../../../build-mcp-gui/task-43-r6-fixed-critical-fill-dpr2/results.png) | 2400x1440 |
| critical-fill | 2 | [window.png](../../../../build-mcp-gui/task-43-r6-fixed-critical-fill-dpr2/window.png) | 2400x1440 |
| agent | 1 | [agent-dock.png](../../../../build-mcp-gui/task-43-r6-fixed-agent-dpr1/agent-dock.png) | 438x324 |
| agent | 1.5 | [agent-dock.png](../../../../build-mcp-gui/task-43-r6-fixed-agent-dpr15/agent-dock.png) | 657x486 |
| agent | 2 | [agent-dock.png](../../../../build-mcp-gui/task-43-r6-fixed-agent-dpr2/agent-dock.png) | 876x648 |
| acceleration-ui | 1 | [acceleration-panel.png](../../../../build-mcp-gui/task-43-r6-fixed-acceleration-ui-dpr1/acceleration-panel.png) | 283x3261 |
| acceleration-ui | 1 | [window.png](../../../../build-mcp-gui/task-43-r6-fixed-acceleration-ui-dpr1/window.png) | 1200x720 |
| acceleration-ui | 1.5 | [acceleration-panel.png](../../../../build-mcp-gui/task-43-r6-fixed-acceleration-ui-dpr15/acceleration-panel.png) | 425x4892 |
| acceleration-ui | 1.5 | [window.png](../../../../build-mcp-gui/task-43-r6-fixed-acceleration-ui-dpr15/window.png) | 1800x1080 |
| acceleration-ui | 2 | [acceleration-panel.png](../../../../build-mcp-gui/task-43-r6-fixed-acceleration-ui-dpr2/acceleration-panel.png) | 566x6522 |
| acceleration-ui | 2 | [window.png](../../../../build-mcp-gui/task-43-r6-fixed-acceleration-ui-dpr2/window.png) | 2400x1440 |
| research-ui | 1 | [scoreboard.png](../../../../build-mcp-gui/task-43-r6-fixed-research-ui-dpr1/scoreboard.png) | 629x879 |
| research-ui | 1 | [window.png](../../../../build-mcp-gui/task-43-r6-fixed-research-ui-dpr1/window.png) | 1400x900 |
| research-ui | 1 | [figures.png](../../../../build-mcp-gui/task-43-r6-fixed-research-ui-dpr1/figures.png) | 1100x760 |
| research-ui | 1 | [connect.png](../../../../build-mcp-gui/task-43-r6-fixed-research-ui-dpr1/connect.png) | 680x636 |
| research-ui | 1.5 | [scoreboard.png](../../../../build-mcp-gui/task-43-r6-fixed-research-ui-dpr15/scoreboard.png) | 944x1319 |
| research-ui | 1.5 | [window.png](../../../../build-mcp-gui/task-43-r6-fixed-research-ui-dpr15/window.png) | 2100x1350 |
| research-ui | 1.5 | [figures.png](../../../../build-mcp-gui/task-43-r6-fixed-research-ui-dpr15/figures.png) | 1650x1140 |
| research-ui | 1.5 | [connect.png](../../../../build-mcp-gui/task-43-r6-fixed-research-ui-dpr15/connect.png) | 1020x954 |
| research-ui | 2 | [scoreboard.png](../../../../build-mcp-gui/task-43-r6-fixed-research-ui-dpr2/scoreboard.png) | 1258x1758 |
| research-ui | 2 | [window.png](../../../../build-mcp-gui/task-43-r6-fixed-research-ui-dpr2/window.png) | 2564x1570 |
| research-ui | 2 | [figures.png](../../../../build-mcp-gui/task-43-r6-fixed-research-ui-dpr2/figures.png) | 2200x1520 |
| research-ui | 2 | [connect.png](../../../../build-mcp-gui/task-43-r6-fixed-research-ui-dpr2/connect.png) | 1360x1272 |

See [Task43 checks](../mcp-task-43/checks.txt), [Task44](../mcp-task-44/checks.txt)
and [Task45](../mcp-task-45/checks.txt). User approval is the remaining checkpoint
decision; independent review remains pending.
