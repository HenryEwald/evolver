# Research tools

`audit_r31_convergence.py` reads existing Veal primary-probe transcripts and
engine state files without starting Evolver. Run it with the existing venv
interpreter, `--project research/veal-2026 --out <fresh-output.json>`.
It reports final energy-window ranges with printed-precision bounds and
counts large dip/rebound patterns. These are diagnostic statistics, not a new
convergence gate or equilibrium certificate. Output replacement is refused.

`pdf_figure.py` uses the development dependency PyMuPDF. Run with the existing
Python launcher: `py -3 -I research/tools/pdf_figure.py --help`. Crop a region
with `--pdf source.pdf --page 1 --bbox 0,0,100,100 --dpi 300 --out published.png`,
or use `--whole`. Pages are one based; coordinates are PyMuPDF's top-left page
coordinates in points (72 per inch). `--list-images PAGE` lists embedded image
boxes, not vector plot bounds. Existing PNGs require explicit `--overwrite`.
Keep source PDFs and published crops in the ignored project locations.

MATLAB `digitize_curve(image, calibration, options)` returns an x/y table and
writes `trace.csv`, its JSON sidecar, `calibration.json` and `overlay.png`.
Supply `options.root`, `outDir` (project-relative), `color` (RGB in [0,1] or
[0,255]), `tolerance` (Euclidean RGB distance in 8-bit units), `xRange` (data
coordinates), and `columnStep` (pixels). Only color is mandatory; writes default
to `figures/trace` and refuse replacement unless `overwrite` is true.

For each axis, calibration has `pixels: [x1 y1; x2 y2]`, `values: [v1 v2]`,
`scale: linear | log`, and optional `unit`. Coordinates are one-based pixel
centers. Axes must be horizontal/vertical; deskew an image first if needed.
The tracer masks the color, takes a median row per sampled column inside the
calibrated bounds and maps to data units. Metadata retains the normalized RGB
pixel SHA-256, image dimensions and mask options. An optional `text_reference` with x,
y and citation records the interpolated error against that reference. Without
one, the metadata explicitly says `not_provided`.

Tracing is advisory. Its metadata says approval is pending; the program never
sets `approved_by`. A person reviews the overlay in RESEARCH Figures before a
trace can satisfy an approval gate. The synthetic MATLAB plot test fixes the
maximum error at 0.5% of its calibrated y range; no published image is needed.
