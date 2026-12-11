# results-export

**Goal.** Export inspectable numerical evidence from Results.

**Preconditions.** Apply a small bundled fluid template and produce a current result.

1. Open Results and inspect the body rows and their units.
2. Export a CSV report under the test workspace.
3. Open the saved file and compare its headings and one row to the report.

**Expected.** The report has provenance headers, consistent units and the
published body values at export precision. See [Fluid Results](../../../gui/user-guide.html#fluid-results).

**Stop.** Stop after verifying one row or recording an export failure.

**Budget.** One CSV, one sampled row, 5 minutes.
