# cube-evolve

**Goal.** Open a known model and evolve it from the toolbar.

**Preconditions.** Fresh test profile with a native Evolve window. Use the
distributed `fe/cube.fe`.

1. Open `cube.fe` from the sample browser or the Open dialog.
2. Read the energy and the vertex, edge and facet counts.
3. Set ten iterations and press Run. Read the new energy and inspect History.

**Expected.** The model draws, Run records one completed operation, and the
positive energy decreases. See [Open, evolve, refine and save](../../../gui/user-guide.html#start).

**Stop.** Stop on the first failed load or run, or after recording the result.

**Budget.** Ten iterations, 3 minutes, and one capture per failure.
