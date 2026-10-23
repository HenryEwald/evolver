# Checkpoint C: MCP and research UI

**BLOCKED / NOT APPROVED.** Task 43 still fails the required user-engine isolation gate after five fix rounds. Its final DPR 1.5 and 2 captures are NOT RUN. No required gate or tolerance is dropped. The user directed continued independent work and deferred the Task 43 fix to the next session. Capture engine History/control requests across the isolation baseline and identify the owner of revision 3 before another fix.

Tasks 44 and 45 UI features are implemented and reviewed as SELF-REVIEW; independent review remains pending. No actual thesis trace has been approved: the figure controls below use synthetic evidence in disposable project copies. Task 45 card completion remains pending this checkpoint.

Latest validation: native/Qt builds and CLI smoke pass; 195 unit suites / 7,650 checks pass. Research UI 27/27 each actual DPR 1/1.5/2, Agent 40/40 each, Acceleration 26/26 each, Actions 70/70, portable package 22/22. Exact raw checks and earlier failed attempts remain in the build tree.

Raw captures stay untracked. Paths below are repository-relative; dimensions are PNG pixels. DPR is taken from each real-window check log, not inferred from requested scale.

| Task | Scale | Result | Capture | Pixels |
| --- | --- | --- | --- | --- |
| 41 | 1 | PASS 40/40 | [agent-dock.png](../../../../build-mcp-gui/task-45-final-agent-dpr1/agent-dock.png) | 438x324 |
| 42 | 1 | PASS 26/26 | [acceleration-panel.png](../../../../build-mcp-gui/task-45-diag-acceleration-ui-dpr1/acceleration-panel.png) | 283x3261 |
| 42 | 1 | PASS 26/26 | [window.png](../../../../build-mcp-gui/task-45-diag-acceleration-ui-dpr1/window.png) | 1200x720 |
| 44 | 1 | PASS 14/14 | [scoreboard.png](../../../../build-mcp-gui/task-44-fix2-research-ui-dpr1/scoreboard.png) | 629x879 |
| 44 | 1 | PASS 14/14 | [window.png](../../../../build-mcp-gui/task-44-fix2-research-ui-dpr1/window.png) | 1400x900 |
| 45 | 1 | PASS 27/27 | [figures.png](../../../../build-mcp-gui/task-45-final-research-ui-dpr1/figures.png) | 1100x760 |
| 45 | 1 | PASS 27/27 | [connect.png](../../../../build-mcp-gui/task-45-final-research-ui-dpr1/connect.png) | 680x620 |
| 41 | 1.5 | PASS 40/40 | [agent-dock.png](../../../../build-mcp-gui/task-45-final-agent-dpr15/agent-dock.png) | 657x486 |
| 42 | 1.5 | PASS 26/26 | [acceleration-panel.png](../../../../build-mcp-gui/task-45-diag-acceleration-ui-dpr15/acceleration-panel.png) | 425x4892 |
| 42 | 1.5 | PASS 26/26 | [window.png](../../../../build-mcp-gui/task-45-diag-acceleration-ui-dpr15/window.png) | 1800x1080 |
| 44 | 1.5 | PASS 14/14 | [scoreboard.png](../../../../build-mcp-gui/task-44-fix2-research-ui-dpr15/scoreboard.png) | 944x1319 |
| 44 | 1.5 | PASS 14/14 | [window.png](../../../../build-mcp-gui/task-44-fix2-research-ui-dpr15/window.png) | 2100x1350 |
| 45 | 1.5 | PASS 27/27 | [figures.png](../../../../build-mcp-gui/task-45-final-research-ui-dpr15/figures.png) | 1650x1140 |
| 45 | 1.5 | PASS 27/27 | [connect.png](../../../../build-mcp-gui/task-45-final-research-ui-dpr15/connect.png) | 1020x930 |
| 41 | 2 | PASS 40/40 | [agent-dock.png](../../../../build-mcp-gui/task-45-final-agent-dpr2/agent-dock.png) | 876x648 |
| 42 | 2 | PASS 26/26 | [acceleration-panel.png](../../../../build-mcp-gui/task-45-diag-acceleration-ui-dpr2/acceleration-panel.png) | 566x6522 |
| 42 | 2 | PASS 26/26 | [window.png](../../../../build-mcp-gui/task-45-diag-acceleration-ui-dpr2/window.png) | 2400x1440 |
| 44 | 2 | PASS 14/14 | [scoreboard.png](../../../../build-mcp-gui/task-44-fix2-research-ui-dpr2/scoreboard.png) | 1258x1758 |
| 44 | 2 | PASS 14/14 | [window.png](../../../../build-mcp-gui/task-44-fix2-research-ui-dpr2/window.png) | 2800x1800 |
| 45 | 2 | PASS 27/27 | [figures.png](../../../../build-mcp-gui/task-45-final-research-ui-dpr2/figures.png) | 2200x1520 |
| 45 | 2 | PASS 27/27 | [connect.png](../../../../build-mcp-gui/task-45-final-research-ui-dpr2/connect.png) | 1360x1240 |
| 43 | 1 | FAIL isolation 14/15, historical retained | [panel.png](../../../../build-mcp-gui/task-43-final-dpr1/panel.png) | 283x1708 |
| 43 | 1 | FAIL isolation 14/15, historical retained | [results.png](../../../../build-mcp-gui/task-43-final-dpr1/results.png) | 1200x720 |
| 43 | 1 | FAIL isolation 14/15, historical retained | [window.png](../../../../build-mcp-gui/task-43-final-dpr1/window.png) | 1200x720 |

## Missing required evidence

- Task 43 final DPR 1.5 and 2: NOT RUN.
- Task 43 isolation: FAIL (PID/generation preserved, revision 2 -> 3 and element_page/values_stale changed).
- Independent reviews: PENDING.
- User checkpoint approval: PENDING; this packet is not a passing checkpoint.
- Task 53 complete MCP packaging and Task 51 equivalence/attach routes: future required gates, not established by this UI packet.

See [Task 43](../mcp-task-43/checks.txt), [Task 44](../mcp-task-44/checks.txt), and [Task 45](../mcp-task-45/checks.txt).
