# Design workspace

A design is a fluid document: sketches, features (tanks, walls, vanes,
tubes, fluids, gases), parameters, acceleration and a study. The generator
turns it into a datafile that the engine loads.

## Documents

- `design_new` takes a template file stem (for example `15-zero-vane-tank`),
  or no template for an empty, dimensionless document. The empty document uses
  the Newton solver (`study.solver`, `evolver://guide/study`); templates keep the gradient one.
- `design_open` reads the design embedded in an allowed `.fe` file.
- `design_import` brings in STEP or IGES geometry (`evolver://guide/cad-import`).
- `design_get` returns an authoring outline and generator diagnostics.
  `checks_get` lists what blocks generation.
- `design_save` writes the generated `.fe` with the embedded document;
  replacing a file requires `overwrite: true`.

## Editing

`design_edit` applies an atomic `ops` list through the workspace, with the
same Undo and conflict rules as the user's own edits. An invalid operation
rolls back the whole batch. Sketch operations are in
`evolver://guide/sketch-operations`; acceleration fields in
`evolver://guide/physics`. Edits follow the consent level
(`evolver://guide/ui-assist`); at `ask`, put each `design_edit` in the plan.

## Generate and Apply

`design_generate` writes a generated file and returns input scales and Bond
numbers. `design_apply` first validates in a sandboxed disposable engine
within the engine budget, then loads the same bytes into the session.

Apply accepts an idle live engine or the startup file-name prompt, and loads
through the normal Open path, so History records it (D-256). Apply checks that
the engine is free before validation and again before writing the datafile.
A busy engine, or a prompt that wants another kind of answer, needs a new
attempt after the current operation finishes. A failed Apply names the failing
step; the study uses generator repair hints and the disposable engine's source
diagnostics. A failed file write names the destination and the reason.

## Results

`results_get` runs `fluid_report()` explicitly, using the GUI parser and
converter. It refuses a changed design or model generation. Results include
units and source and build hashes, with full-precision CSV and a state sidecar.
Request `precision: "full"` for decimal strings. `moments_get` reports volumes,
first moments and centroids (`evolver://guide/moments`).

Three numbers are called Bond (catalog 1.54). `design_generate`'s `bond` is
the emitted `bond_<body>` coefficient; `results_get`'s `bond` is the signed
density-adjusted Bo, that coefficient over the body tension. Both tools add
`bond_detail` with `coefficient`, `tension` and `signed` per body (null when
unavailable); `design_generate` adds `bond_requested`, the typed
dimensionless Bo. Signed Bo is negative for a body lighter than the ambient
and need not equal the typed value.

Solving, convergence and replay are in `evolver://guide/fluid-statics` and
`evolver://guide/jobs`.
