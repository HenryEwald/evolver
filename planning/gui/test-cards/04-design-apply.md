# design-apply

**Goal.** Apply a bundled template to the live model.

**Preconditions.** Start with no unsaved Design changes. Use a bundled
Spherical cap design template.

1. Open the template in Design and inspect its features and Checks.
2. Use Apply and wait for the engine to load the generated datafile.
3. Check the applied model in Evolve and return to the editable design.

**Expected.** Apply loads a real engine model from the design and the
editable design retains its features. See [Fluid Design](../../../gui/user-guide.html#fluid-design)
and [Checks](../../../gui/user-guide.html#design-checks).

**Stop.** Stop at a generation or load error, or when both workspaces agree.

**Budget.** One template and one Apply, 5 minutes.
