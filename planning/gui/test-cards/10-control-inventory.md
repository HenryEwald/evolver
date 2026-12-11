# control-inventory

**Goal.** Check help catalog coverage for every exposed control in each workspace.

**Preconditions.** Open a loaded model in a test profile. Note the current
workspace and the visible docks.

1. Inspect the controls in Evolve and compare them with the help catalog.
2. Switch to Editor and Design. Repeat the inventory in each workspace.
3. Include visible menus, tabs and dock controls. Preserve any rows that
   continue in a linked inventory file.

**Expected.** Each user-facing interactive control has help describing its
purpose and what activates it. Record visible uncatalogued controls once by
object path. See [MCP and agent automation](../../../gui/mcp/AGENTS.md)
and the [desktop testing guide](../../../doc/agent/testing.md).

**Stop.** Stop after all three workspaces, or when a focus or prerequisite
block prevents safe progress.

**Budget.** Three workspace inventories, 10 minutes.
