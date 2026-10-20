# Research projects

Each folder under `research/` is one research project. Shared MATLAB code
lives in `lib/matlab/`; development tools live in `tools/`.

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
