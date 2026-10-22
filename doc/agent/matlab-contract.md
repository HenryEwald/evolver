# MATLAB research file contract v1

MATLAB is a separate research tool. Evolver does not embed MATLAB or duplicate
the Jaekle models in Python. The project folder carries the evidence.

For target `R3.1`, use `matlab/R3_1.m`: replace dots in the target ID with
underscores and retain its `R` prefix. Add `research/lib/matlab` to MATLAB's
path, then use the following calls inside that script:

```matlab
root = ev_project_root(mfilename('fullpath'));
inputs = ev_read_inputs('R3.1', root);
% Compute metrics from inputs; do not type replication results by hand.
% metrics.height = struct('value', computedHeight, 'reference', referenceHeight, ...
%     'unit', 'm', 'reference_unit', 'm');
% ev_write_result('R3.1', struct('metrics', metrics), 'matlab/R3_1.m', root);
```

`ev_read_inputs` reads `data/inputs/<target>.json`. `ev_write_result` writes
`data/results/<target>.result.json` with `kind: evolver-research-result`,
`format_version: 1`, the target, metrics, figures, inputs, UTC creation time,
and status (`ok` by default). Its producer records `tool: matlab`, the actual
project-relative script, its UTF-8 text SHA-256 from `fileread` and Java
`MessageDigest`, and `version('-release')`. A supplied producer cannot override
that provenance. Input files, when present, also carry their text SHA-256.

Numeric metrics use `{value, reference, unit, reference_unit}`. A target's
machine-readable published value/unit takes precedence as the reference.
Coefficient variants use a `variants` object containing each variant's evidence;
all required gates and variants must pass. The Qt research evaluator decides
`matched`/`discrepancy`; MATLAB does not approve review gates or trace overlays.

`ev_write_table(T, 'data/tables/example.csv', root)` writes UTF-8 CSV at 17
significant digits and a `.csv.json` sidecar with columns, units, row count and
CSV SHA-256. Set `T.Properties.VariableUnits` before writing. Missing units are
labelled `unspecified`. `ev_read_table(relative, root)` returns a table plus the
sidecar; it reads `name [unit]` headers, restores names and VariableUnits, and
rejects conflicting header/sidecar units. These files have no separate units
row, so `VariableUnitsLine` is zero, as distinguished in MathWorks'
[readtable documentation](https://www.mathworks.com/help/matlab/ref/readtable.html).
Nonfinite output cells require explicit missing-data handling.

All public data paths are project-relative and cannot escape the project,
including through existing filesystem links. Writes refuse an existing file
unless the final `overwrite` argument is true. For tables it is the fourth
argument; for results it is the fifth. JSON files are prepared beside the
destination and moved with explicit replacement semantics. CSV and its sidecar
are two files; a failed write must be retried explicitly, never assumed complete.

Run scripts through MathWorks' MATLAB MCP Core Server `run_matlab_file`, and
tests through `run_matlab_test_file`. The agent coordinates that server and
Evolver through this folder; it does not copy model implementations between
them. The local equivalent library check is:

```text
matlab -batch "addpath('research/lib/matlab'); results = runtests('research/lib/matlab/tests'); assert(all([results.Passed]))"
```
