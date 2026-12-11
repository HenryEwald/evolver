# critical-fill

**Goal.** Launch a bounded critical-fill search and inspect its result.

**Preconditions.** Use a bundled tank template with a gas feature and choose an
event supported by its geometry. Save the working copy in the test workspace.

1. Open Study and select Critical fill.
2. Select the gas feature and event. Enter two strictly interior fill values.
3. Run a small search. Read the bracket status and the retained probe rows.

**Expected.** The status explains a completed bracket, equal endpoint
events or another documented stop. Probe output remains inspectable.
See [Critical fill and topology](../../../gui/user-guide.html#critical-fill).

**Stop.** Stop after the first completed round or documented refusal.

**Budget.** Two endpoints, at most four additional probes, 10 minutes.
