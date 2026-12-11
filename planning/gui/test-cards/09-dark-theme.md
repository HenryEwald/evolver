# dark-theme

**Goal.** Check readability and layout in dark and light themes.

**Preconditions.** Use the distributed `cube.fe` in a test profile at its
current display scale. Record which theme is active.

1. In Evolve, capture the window in the light and dark themes at the same size.
2. Inspect the labels, button text and tab captions. Compare any low-contrast,
   clipped or overlapping entries with the corresponding control descriptions.
3. Check that the displayed theme and model state are unchanged by the captures.

**Expected.** Both captures show the same controls and model. Labels remain
readable in both themes and the original theme is restored. See
[Workspaces](../../../gui/user-guide.html#workspaces) and the
[desktop testing guide](../../../doc/agent/testing.md).

**Stop.** Stop after reviewing both captures and recording any findings.

**Budget.** Two captures, up to five recorded findings, 5 minutes.
