---
name: evolver-research
description: Run or assess reproducible Surface Evolver research targets with engine and MATLAB provenance, fixed gates and research project records.
---

Read `evolver://guide/research` and `evolver://guide/fluid-statics` through the
connected Evolver MCP server. Checkout copies are
[research.md](../../../doc/agent/research.md) and
[fluid-statics.md](../../../doc/agent/fluid-statics.md).
Read the selected project's README and `target_get` before constructing a model.

Use explicit sessions and project paths. Keep work within the configured budget
and authorized roots. Preserve source facts separately from assumptions; append
discrepancies with evidence. Missing thesis pages or an unsupported tool response
need the exact missing interface or source, not invented model details.

Tie every numerical result to an engine run with a passing fresh CLI replay at
`1e-12` relative energy, or to a project MATLAB result file stamped with the actual
producer script hash and release. Fix tolerances at first run and retain failures.
For the Veal campaign, report both coefficient variants and D-01. Use the
[MATLAB contract](../../../doc/agent/matlab-contract.md) for handoff; keep model
equations in MATLAB and run campaign scripts through its MCP Core Server.

Call `target_evaluate` after writing evidence. Leave review and trace approval to
the person responsible; registration, a completed solve and a generated report
do not supply that approval. Report missing checks as NOT RUN. Never commit the
source PDF or cropped published figures.

When a tool, control or feature fails or cannot be used, call `issue_record`
right away, then continue or stop; do not repair the application mid-study.
Before you finish, call `session_summary` with what was done. It lists the
entries recorded this session under "Recorded for fixing"
([fix ledger](../../../planning/gui/fix-ledger.md)).
