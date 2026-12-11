# mound-refine

**Goal.** Refine a model and check the next evolution step.

**Preconditions.** Open the distributed `fe/mound.fe` in Evolve in a fresh test profile.

1. Run five iterations and write down the reported energy and facet count.
2. Press Refine, wait for completion and read the new count.
3. Run five more iterations and check the final energy and History.

**Expected.** Refinement increases the facet count. Each Run leaves a visible
History record and updates the published energy. See [Open, evolve, refine and save](../../../gui/user-guide.html#start).

**Stop.** Stop at a failed operation or after the second Run.

**Budget.** One refinement, ten iterations, 4 minutes.
