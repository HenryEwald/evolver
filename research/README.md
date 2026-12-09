# Research projects

Each folder under `research/` is one research project. Shared MATLAB code
lives in `research/lib/matlab/` from the checkout root; development tools live in `tools/`.

For a hands-on introduction, the [AAE 518 Project 5 laboratory](aae518-project5/README.md)
walks through five elliptic-tube datafiles in the desktop Editor and Evolve workspaces.

```text
<project>/
  research.json             manifest, targets, assumptions and discrepancies
  README.md                 citation and run instructions
  designs/                  .fe Design documents with embedded design JSON
  runs/ledger.csv           committed run index
  runs/<run-id>/            model.fe, run.cmd, transcript.txt, results.json,
                           status.json (local evidence, ignored)
  data/inputs/<T>.json       MATLAB inputs
  data/results/<T>.result.json
  data/tables/              CSV exports with JSON sidecars
  matlab/<T>.m              MATLAB target scripts
  figures/<T>/              traces, calibration, overlays and replication plots
  reports/                  replication.md or replication.html
  source/                   local thesis PDF (ignored)
```

Never commit source PDFs or cropped published figures. Keep PDFs in
`<project>/source/`, crops in `figures/<T>/published.png` and page renders in
`figures/<T>/page-*.png`. Commit citations, calibration, traces and approvals.
The files are the research record; numerical results must carry engine-run
or MATLAB-script provenance. A scaffold contains published references, not
replication results.

The Qt research library reads `research.json` format 1 without reordering
loaded keys or losing unknown fields. An unchanged save preserves bytes;
concurrent manifest edits require a reload. Targets may have an `additional`
gate list and per-metric tolerance objects; every required gate and coefficient
variant must be evaluated.

Machine result evidence uses `metrics.<name> = {value, reference, unit,
reference_unit}` for numeric gates. A numeric `published.value` and
`published.unit`, when present, supply the reference instead. Values may be
finite decimal strings. `abs` compares absolute error; `rel` divides by the
reference magnitude (a nonzero error against zero fails). Scalar tolerances
apply to every metric; tolerance objects name the required metrics. A missing
numeric tolerance returns `needs_review` with "tolerance not fixed yet".
`interval_overlap` compares a result `interval: [low, high]` with published
`low`/`high`; `topology_class` compares result `topology_class` with published
`class`. Prose references require recorded machine-readable evidence before
these gates can pass. `overlay_approved` requires `trace.approved_by`; `review`
always requires a person. Result `variants` maps every required variant name
to its evidence object. Failed, partial, mismatched or incomplete evidence
cannot establish a match. Evaluation never treats a supplied pass flag as proof.
