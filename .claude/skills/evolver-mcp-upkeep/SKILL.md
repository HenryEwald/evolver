---
name: evolver-mcp-upkeep
description: Use when changing actions, the fluid design format, results, protocol state or generator energies in Surface Evolver.
---

Follow [the MCP upkeep rules](../../../gui/mcp/AGENTS.md).

- Check the relevant action catalog, design operations, compact state or
  result schema when changing their source interfaces.
- Record new energy/body-force provenance and update the fluid-statics guide.
- Apply the documented catalog and research-format versioning rules.
- Assist tools that change anything go through the consent gate and show each
  step; new controls need a help catalog entry.
- Record broken tools, controls or features in the fix ledger
  (`issue_record` or `planning/gui/fix-ledger.md`); do not fix them in passing.
- After a tool or guide change, run the `mcpDrift` unit suite.
- Before release, run the documented conformance script and MCP routes.
