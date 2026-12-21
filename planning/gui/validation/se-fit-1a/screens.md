# SE-FIT screens 01-03 · comparison record (session 34)

Build: `claude/admiring-dirac-vdqef6` checkpoint 18b76bd8 merged with main
59aeed97 plus session 34 panel edits. Qt 6.8.3, MinGW 13.1, RTX 4080 SUPER,
off desktop, retry 0. Canonical DPR 1 uses `QT_SCALE_FACTOR=0.6666666667` on
the 150% desktop; `QT_ENABLE_HIGHDPI_SCALING=0` fails the compact-size checks
on this host even without the session 34 edits (base100 79/95, as in session
11), so it is not a valid DPR 1 setting here. Captures stay untracked under
`build-gui/fit34/`. This is an agent review, not the user's visual approval.

Landmarks at 1440 x 900 DPR 1 (reference: content top 165, dock x 1046,
status top 872). Session 41 logs them from widget geometry in every capture
(fit41/default100b, all of 01-03): content top 165 (0), dock x 1110 (+64),
status top 868 (-4). The s34 +23 px was the old three-line 03 report heading,
now one title row. The +64 px dock is the shared Design dock default (330 px
against the reference 394), kept per the gate rule that the native shell owns
unchanged chrome and sizes are not hard-coded to chase the picture; explained,
for the user's visual review.

| Screen | Capture | Functional | Visual | Open differences |
|---|---|---|---|---|
| 01 Set up | fit34/k100 01-dark, 01-light | PASS 33/33 DPR 1 | Partial | Run is now primary and Stop has an explanatory tooltip. No Copy as JSON action; retry is a 0/1 combo, not a check box; Measure/Frame rows are Axis/Extreme; layout offsets above; FIX-182 and FIX-183 in light/dark previews. |
| 02 Retry | fit37/focus2 02-dark, 02-light (DPR 1) | PASS 50/50 | Partial | s36: heading, event subtitle and live interval graphic added; dock now has labelled Search in progress and Selected probe rows; s37: labels now beside values; Open folder and Copy as JSON header actions; generic Study controls hidden during the search. Still open: worker log is the raw verified transcript rather than an event timeline, no per-probe attempt sub-table. |
| 03 Bracket | fit34/h100 and h150 03-dark, 03-light, plus 1280 and 1000 sizes | PASS 237/237 DPR 1 and 237/237 DPR 1.5 | Partial | Subtitle now reads 0.413 ± 0.001 L0 (exact definition on hover), approved Event / Energy test / Hessian / Run columns, interpretation callout. s40: dock Facts groups (endpoint, Retained files, Solver evidence). s41: one-line title with Open folder / Export CSV header actions. Still open: dock keeps Report/Sweep tabs and Search history above the endpoint rows; family actions belong to step 2. |

Next visual work: structured dock evidence for 02 and 03, a 02 heading and
interval graphic shared with 03, then review the top and dock offsets with the
shared Design layout owner.
