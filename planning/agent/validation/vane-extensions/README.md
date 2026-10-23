# D-225 vane extension evidence

Resume evidence: [Stop gate diagnosis and partial correction](../stop-gate-2026-10-23/checks.txt).
The final timing check passes, but a private-engine control-frame failure leaves
the required Stop route blocked. Task46 remains incomplete.

Implementation baseline: `2241bbf21b6c96f3d9dd94a257c19e15f8556767`.
Branch: `mcp-research`. User authorized product features, then requested stopping
after this task. No campaign card after this prerequisite was started.

The implementation adds finite polygon blades, chorded openings and distinct
coaxial profiles, closed-Gas gravity-gradient energy, atomic MCP sketch authoring
and material updates. The numerical engine remains authoritative. See the
[bounded plan](../../2026-10-23-vane-extensions.md) and
[decision D-225](../../../gui/DECISIONS.md).

Acceptance remains **BLOCKED** by the existing legacy Stop responsiveness gate.
The pre-feature packaged GUI reproduces it:128ms against the fixed100ms limit.
No timing or physics tolerance was widened. This is not a completed checkpoint
or permission to start the next research task. SELF-REVIEW; independent review
pending. Detailed commands, actual results and raw artifact locations are in
[checks.txt](checks.txt).

Implementation commits: `fbf65e55` MCP authoring; `dc81868e` polygon geometry,
generation and unit fixtures. The following validation commit supplies the real
window route, manuals and this evidence. No installer was executed.
