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

## Session 42 agent verdicts (GATES record)

```text
A1 A2 B1 B2 / 01, 02, 03 / dark and light / limit search; family actions (step 2) deferred
Commit 10bcdb8d / evolver-gui 4fc159ad..., evolver-engine 781923e8... / Qt 6.8.3 / 150% desktop, QT_SCALE_FACTOR 0.6667 (DPR 1) / 1440x900 / hardware GL
Route limit-search default (fit42/order), cold fixture, retry 0
Approved 01-dark E9FF3C12 / 01-light BBAF0AF8 / 02-dark 864DC06D / 02-light 9DD44D78 / 03-dark A2D40031 / 03-light 95166012
Captures 01-dark 85cc8e71 / 01-light df03f587 / 02-dark 55cc220e / 02-light c2e2c01a / 03-dark 1cf0711d / 03-light 7e20fcfc
Content top 165 (0) / dock x 1110 (+64, shared 330 px Design dock, explained) / status top 868 (-4)
Compact: 03 at 1280x800 and 1000x768 pass details-fit and keyboard checks; 150% covered by s34 h150
Visual verdict: Partial (01, 02, 03) / functional PASS 510/510 / numerical n/a (no physics change) / agent / 2026-12-21
```

Side-by-side review (fit42/p01-dark, p02-dark, p03-dark, p03-light; both
themes match each other in structure).

- 03: matches title row with header actions, event subtitle, interval
  graphic with endpoint markers, Endpoints table columns, separate selected
  evidence, dock order endpoint / Solver evidence / Retained files, no
  duplicated outcome in the dock. Open: (a) extreme and distance values print
  17 significant digits (centre markers, Extreme column, dock) where the
  reference shows the event-tolerance precision with units; (b) the
  reference's centre Search history summary (accepted probes, worker exits,
  retries, link to the retried probe) is a dock combo here; (c) the dock keeps
  Report/Sweep tabs, history combo, endpoint buttons and Return to viewport
  above the facts; (d) interpretation callout is neutral, not the success
  tone; (e) Worker log is a dock button, not a centre tab; (f) family
  actions (Set up family, Compare angles) are step 2.
- 01: Copy as JSON / Run search pinned at the dock foot (s46). The reference
  also shows Sweep mode, Parameter, Frame and Orientation rows,
  check boxes for convergence and retry, and the tank outline in the
  viewport (FIX-183 area).
- 02: the default route captures the early waiting state only; the retry
  state is captured by the retry route (s41 fit41/retry1, 60/60). Header,
  subtitle, attempt table, worker log and dock "Search in progress" /
  "Selected probe" groups match in order; the waiting interval axis now
  labels the bracket ends and places the interval at its values (s46).
- 03 gap (a) closed in s42 (commit 9cac0cd6): lengths at event-tolerance
  precision, recorded value on hover (checks.txt).
- 03 gaps (b) and (d) closed in s43: centre Search history line with the
  retried-probe link, success-tone interpretation (checks.txt). Still open:
  (c) dock clutter above facts, (e) Worker log as a centre tab, (f) step 2.
- 03 gap (e) closed in s44: centre tabs Endpoints | All probes | Attempts |
  Worker log (verified log of the selected attempt). Still open: (c), (f).
- 03 gap (c) part 1 in s44: dock endpoint buttons hidden with the report open;
  history combo, Return to viewport and Report/Sweep tabs remain.
- 03 gap (c) closed in s45: Return to viewport and (with several searches)
  the Search history chooser sit in the centre report header; the dock
  starts at Report/Sweep tabs (kept as shared Results chrome) and the
  facts. Agent verdict 03: structure matches the reference except step 2
  family actions (f) and the shared dock tabs; still Partial until step 2.
- s47 agent note (fit46/axisafter2 01-dark foot crop, 02-dark): the pinned
  row Copy as JSON | Stop | Run search fits the 330 px dock without truncation;
  the reference shows no Stop before a search (ours is disabled). 02 early
  waiting state labels the bracket ends -1 / 1; the reference Below/Above
  labels and Width / target readout appear once an interval exists (retry state).
