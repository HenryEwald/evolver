# SE-FIT step 2 screen records

## Session 54 agent verdict, screen 04 (GATES record)

```text
A3 A4 A5 / 04 Set up a family / dark and light / Limit search panel, Search: Study family; family results view deferred
Commit eef1c992 + capture route change / evolver-gui 505a420d... / Qt 6.8.3 / 150% desktop, QT_SCALE_FACTOR 0.6667 (DPR 1) / 1440x900 / hardware GL
Route limit-search EVOLVER_VERIFY_LIMIT_RETRY=1 (fit54/cap1), state: angles 0..90 step 15, traces both, predict on, relative 10 %, floor 0.1, total 60 min
Approved 04-dark 5c968a9c / 04-light 9d0568ee
Captures 04-dark fe2a94bf / 04-light 5a629ee7 / 04-dark-1280 4e705531 / 04-dark-1000 c654e215 / 04-light-1280 a2bbb68e / 04-light-1000 3f6031a6
Content top 165 (0) / dock x 1110 (+64, shared 330 px Design dock, as 01-03) / status top 868 (-4)
Compact: 1280x800 and 1000x768 keep the preview callout visible and Copy as JSON / Stop / Run family pinned
Visual verdict: Partial / functional PASS 80/80 (=1) / numerical n/a / agent / 2026-12-21
```

Side-by-side dock crops: build-gui/fit54/side-dark.png, side-light.png.
Matches: Study family heading, Geometry, Orientation (deg), Trace "Forward
and reverse", Predict check + recheck note, "Flag changes in Z span" with
absolute / relative / floor and the failed-solve note, limits group, 14
searches / 2 cold starts callout, Copy as JSON beside Run at the dock foot.
Open differences:
- (a) Extra Search combo instead of Sweep mode + "Signed Bo - Max Z"
  (decision s53: family lives in the Limit search panel).
- (b) "Family limits" with Private engines read-only from the budget; the
  reference says "Worker limits" with an editable engine count.
- (c) Closed in session 57. See the inline unit comparison below.
- (d) Closed s55: the preview callout uses the accent bar (route check
  "04 preview callout uses the accent bar").
- (e) Single-search fields (bracket, event) follow the family section in the
  scroll; Stop is shown disabled. Geometry reads "Current design", not a name.

## Session 57 agent review of screen 04 gap (c)

GUI 500439ac, retry mode 82/82, same family setup and scale as session 54.
Compared dock crops against both approved references above. Captures under
`build-gui/fit57/after/limit-search/` have these SHA256 prefixes.

| Theme | 1440x900 | 1280x800 | 1000x768 |
| --- | --- | --- | --- |
| Dark | 94bb6fe0 | a3ef55d8 | f3125ec0 |
| Light | 8066fc68 | aaff5e41 | 5fd03fd2 |

All six show plain row labels and right-aligned units inside the fields.
Absolute change shows Off with L0, relative change 10 with %, scale floor
0.1 with L0 and total time 60 with min. Units remain legible and clear of
the values. The reference places units beside the number and uses mm.
The accent preview remains visible above the compact action bar.
Gap (c) closed. Overall agent verdict **Partial** for (a), (b) and (e).

## Screen 05 - session 58
Table model tested with two traces, a gap and span flags. No panel wiring or visual comparison yet.

## Screen 05 - session 59
Read-only Study family table and selection passed on cancellation. Partial functional coverage.
No visual verdict. Two-trace disagreement, plot, keyboard linkage, evidence and CSV remain open.

## Screen 05 - session 60
Partial. The selected case appears as read-only JSON below the table. Switching
traces and clearing selection passed on a cancelled family. No visual verdict.
Disagreement, flagged spans, plot, keyboard linkage and CSV still need coverage.

## Screen 05 - session 61
Partial. Plot data only. No widget or visual verdict yet.

## Screen 05 - session 65
Partial. Synthetic presentation fixture only. Forward plot crop shows two
separate traces and a selection ring at 30 degrees. Dashes hard to distinguish
at reduced size. Review full layout, flag visibility and fallback evidence
in both themes and required sizes before a visual verdict.

## Screen 05 - session 66
Agent verdict partial. Raw clients in build-gui/fit66/{final,native}/limit-search/
05-fixture-{forward,reverse}-{dark,light}-{1440,1280,1000}.png. Default Tank
Design camera after cancellation. Only display rows are synthetic. No solver claim.
Compared approved dark/light reductions and Qt crops with numeric probes.
At 100% both traces and themes share these logical boundaries (top, Study
dock after 6 px splitter, status start): 1440x900 (165,1110,868),
1280x800 (165,950,768), 1000x768 (165,670,736). Native chrome accounts
for the 4 px status difference. The retained 330 px Design dock shifts
the boundary 64 px right. At 150% canonical client is 2160x1350 physical.
The 3D view still dominates where Results should show comparison. The
Study dock stacks plot, table and raw JSON. Circle and square legend,
selection ring and selected 30 degree rows distinguish forward 12-13
and reverse 16-17. Upper bound and run IDs require horizontal scroll.
JSON lacks the reference's prominent disagreement and prediction summary.
No clear flagged-pair callout, fallback inspection or comparison toolbar.
Full gate pending these changes, gap and accessibility checks and interactive
wipe review. FIX-185 did not reproduce in these runs.

### Session 67 - Screen 05 partial
Agent spot review of fit67/test forward light 1000 and fit67/native reverse dark 1440.
Both show distinct traces, a ring on the selected 30 degree interval, both run IDs
beside bounds, and JSON in Study. The fixture replaces cancelled rows for painting
only. The cancellation summary belongs to the real job. No visual sign-off.
Disagreement warning, flagged pair inspection, fallback and CSV controls pending.

### Session 68 - Screen 05 partial
The compact dark forward 1000 crop in fit68/after shows the full disagreement warning above the legend. The synthetic coincident reset hides it. Flagged pair inspection, fallback and CSV controls remain pending.

### Session 69 - Screen 05 partial
Agent review of fit69/crop.png from the dark 1000x768 forward fixture shows the absolute change, both 15 and 30 degree intervals and four run IDs below the plot. Reverse selection and gaps hide the pair. Fallback and CSV controls pending.

Session 70. Screen 05 functional fixture shows the recorded cold window [-1, 7]
and reason on an unresolved forward case after prediction. Selecting the next
row hides the message and retains the gap. No new visual verdict. CSV controls pending.

Session 71. Screen 05 partial. Preview CSV displays the recorded schedule including gaps. Export CSV uses the same bytes. Setup verified preview and selection on 22 cancelled-family positions. Visual review pending.

### Session 72 - Screen 05 CSV layout, partial agent review

Compared approved 05 dark and light with downscaled client regions from
build-gui/fit72/{cap,native}/limit-search/05-fixture-{forward,reverse}-{dark,light}-{1440,1280,1000}.png.
See checks.txt for runs and hashes. Both scales use the session 66 logical
landmarks as guides (content top, Study left, status top), without a fresh
pixel measurement of each divider. At 1440x900 use 165/1110/868, at
1280x800 use 165/950/768 and at 1000x768 use 165/670/736. The native
330 px Study dock accounts for +64 px at canonical width and the 32 px
status bar starts 4 px higher than the reference.

Across all 24 clients Preview CSV and Export CSV appear disabled together
at the bottom right of the centre pane, clear of the table and Study actions.
The reference puts export above the plot. The synthetic rows have no CSV.
The route separately verified preview on the real cancelled family.
The native save dialog was not opened.

Both themes retain the disagreement warning, legend, separate marker
shapes and selection ring matching the highlighted 30 degree row.
Forward selection shows the flagged pair below the chart. Reverse hides it.
Bounds and run columns remain visible at compact width. The grey reverse
trace differs from reference amber. Study shows scrollable JSON alongside
solver settings instead of the grouped Results evidence. The synthetic
plot has no forward 60 degree break. This review does not close the gap,
run links, accessible traversal or user approval.

Session 73 | Screen 05 partial. The 12 additional 05-gap clients select
60 degrees in both directions. Dark 1440x900 crop at 100% shows the
circled cross below the continuous reverse trace. Forward stops at 45
and resumes at 75 degrees. Synthetic display only. Screen 06 probe
failures and restart behavior remain unverified.

## Session 74 | Screen 05 gap review (partial)

Compared downscaled approved 05 dark and light with 24 client crops from
build-gui/{fit73/cap,fit74/native}/limit-search/05-gap-{forward,reverse}-{dark,light}-{1440,1280,1000}.png.
Measured all dimensions at 1x and 1.5x. Logical sizes match session 72.
Use its chrome landmarks as estimates. No browser wipe or fresh divider measurements.

At all sizes the blue forward line ends at 45 and resumes at 75 degrees.
The cross sits below the continuous reverse line at 60. Selecting reverse
moves the ring from the cross to the square and the highlight from the
failed row with blank bounds to the populated reverse row. Both themes
retain the warning and legend. The unselected cross is small and lacks
the reference's adjacent Gap label. Reverse stays grey. The fixture selects
60 to inspect the break, unlike the reference's 30 degree selection.

At 1440 and 1280 the failure reason fits. At 1000 the right edge clips
the reason in both themes and scales. Study retains the selected JSON.
Full keyboard access to the reason needs verification. Synthetic display
only. Screen 06 recovery and user approval remain open.

### Session 75 compact gap access

At 1000x768 in both themes and scales the Tab-focusable plot handled Right
from the preceding row for each 60 degree selection. Study JSON matched
the selected trace. Qt exposed "Upper probe failed twice" in the forward
Reason cell with either trace selected. No live screen reader tested.
Sampling every tenth pixel on both axes matched s73 cap and s74 native
in all eight gap captures. Visible clipping remains. Screen 05 partial.

### Session 76 compact gap visibility

At 1000x768 in dark and light at 96 and 144 DPI, the full forward Reason
cell fits the viewport with room for "Upper probe failed twice" when either
60 degree row is centered. Failed families use shorter rows and place
Reason beside Trace. Later columns may require horizontal scrolling.
Compared fit76/final against fit75/final at eight-pixel intervals on both
axes. All eight qualified clients matched. All eight gap clients changed
only in the table at sampled points. Synthetic fixture only. Screen 05
remains partial pending the gap label and other visual differences.

### Session 77 selected angle gap label

Both 60 degree selections show Forward gap at 60 deg below the plot.
The footer keeps text clear of reverse intervals. Other angles retain
their crosses without individual captions. Both themes at all three sizes
and both scales passed label visibility and placement checks for gaps
and hiding checks for qualified fixtures. Against fit76/final, compact
dark captures for both selections differed only within pixel rows
368-378 at 1x and 552-568 at 1.5x on a 4 by 2 sampling grid.
Synthetic fixture only. Screen 05 remains partial, including reverse colour.

### Session 78 reverse colour

The reverse squares, connecting lines and Reverse legend now use theme amber
as in the reference, darkened in Light for readability. Both 30 degree
selections in the synthetic 1440 fixture passed rendered pixel checks in
both themes at 100% and 150%. At least 10 amber legend pixels reached
4.5:1 and 50 plot pixels reached 3:1 against the chart background.
Screen 05 remains partial. This check does not cover evidence grouping,
run links or final visual approval.

### Session 81 - Screen 05 agent review, partial

Compared crops from the session 80 limit-search run against approved/05-dark.png
and 05-light.png. All 24 clients cover both themes, forward and reverse selection,
30 degree fixture and 60 degree gap. At 100% the same shell landmarks apply
(top / Study / status) per size as recorded above, 1440x900 165/1110/868,
1280x800 165/950/768 and 1000x768 165/670/736. Native status and the shared
330 px dock account for canonical offsets of -4 and +64 px.

Amber reverse and gap labelling pass this subset. The upper-left legend
pairs amber squares with Reverse and blue circles with Forward. The ring
moves between distinct traces at 30 degrees. All twelve gap views break
only the blue line. Selecting Reverse at 60 moves the ring from the cross
to the intact amber square. "Forward gap at 60 deg" stays legible below
the plot in either selection, clear of the range and table even at 1000.
The reference puts Gap beside the cross and uses Unresolved in its legend.

The range alone cannot locate intermediate orientations like the reference
ticks. The reference also groups linked runs and bounds in Results where
Study still exposes JSON. Full comparison remains partial. Synthetic display
only. No new DPI run, live solver verdict or user approval.

### Session 82 - Screen 05 orientation ticks, partial

Agent review of fit82/cap compact forward gap crops at 100% in both themes
shows 0 through 90 in 15 degree steps. Labels are about 92 px apart.
The selected cross sits above 60 and the gap wording has its own row.
The two directions share tick positions. Dense schedules may omit labels.
Final setup checks sample ink under all seven positions at 1000, 1280 and
1440 in both themes and both directions with and without the synthetic gap.
Grouped evidence in Study remains open. No user approval.
### Session 83 - Screen 05 selected bounds, partial

Synthetic selection verified forward 12 to 13 and reverse 16 to 17 at
30 degrees with matching run IDs. Failed forward 15 degrees replaced
both pairs with gap status. Dock visibility in captures awaits review.

### Session 84 - Screen 05 Study review, partial

Agent review of 48 saved clients against both approved 05 dock crops.
Dark and light agree at 100% and 150%. JSON starts in view throughout.
At 1440 x 900 the 30 degree forward 12-13 and reverse 16-17 Bo pairs
show both run IDs. At 60 degrees forward shows Gap (failed) and the
JSON reason Upper probe failed twice. Reverse retains 18-19. At 1280 x 800
the pairs fit but their heading touches the top clip edge. At 1000 x 768
only the upper line remains at that edge for qualified rows. The single
forward gap line also sits against the edge. No horizontal loss apparent.

The route scrolls Study to the JSON origin. The outer scrollbar has upward
travel to recover the preceding summary in every compact view. The editor
has independent scrolling for longer rows. Keyboard traversal and reaching
the last JSON field remain unverified. Capture positioning alone does not
establish a production defect. The approved Results dock groups linked runs,
disagreement, prediction and flagged span actions. Study shows plain IDs
and raw JSON alongside solver controls. No user approval.

### Session 85 - Screen 05 Study capture correction, partial

Agent review of 16 fresh 1000 x 768 Study crops in both themes at 100%
and 150% confirms full headings, lower and upper run IDs and JSON start.
At 30 degrees forward shows 12-13 and reverse 16-17. At 60 degrees forward
shows Gap (failed) while reverse retains 18-19. The route scrolls back to
the summary after reaching the JSON end. Production behavior unchanged.
Flagged pair visibility and keyboard traversal remain unverified. No user approval.

### Session 86 - Screen 05 flagged pair (partial)

Agent review of fit85 forward fixture crops at 1000, 1280 and 1440 in both
themes and scales shows the absolute change of 1 below the plot.
The centre panel lists 15 deg [11, 12] and 30 deg [12, 13] with all four
run IDs. Scrolling Study affects the selected bounds and JSON independently.
The setup check measures both labels at the saved position, without assuming
that production selection automatically scrolls Study. Synthetic display
only. Keyboard traversal and user approval remain open.

### Session 87 (2026-12-21) ? Screen 05 compact keyboard evidence

At 1000x768 in both themes and scales, the read-only JSON accepts Tab
focus by policy. Widget-local Down and Up reveal the last and first
cursor rectangles in both qualified traces and the reverse gap. The
forward gap fits entirely. The original bounds and JSON capture position
still passes. Study was positioned by the harness. Actual Tab traversal
and Ctrl+Home/End remain unverified. Screen partial.

### Session 88 (2026-12-21) Screen 05 compact JSON, partial

At 1000x768 in both themes and scales, the read-only editor ignored
Ctrl+End and Ctrl+Home. Study stayed in place. Only the forward gap
already showed both endpoints. Use Down and Up for longer records.
These widget-local probes do not establish system keyboard behavior.

### Session 89 (2026-12-21) Screen 05 compact keyboard review, partial

At 1000x768 both themes, scales, traces and gap states have visible,
enabled Tab stops outside the read-only JSON editor. The chain permits
Shift+Tab to limitCompareTraces and Tab to designStudy_detach. Read-only
mode prevents Tab insertion even with tabChangesFocus off. No focus
transfer or global input was exercised.

### Session 90 (2026-12-21) Screen 05 compact fallback, partial

Agent review of four 1000x768 clients, dark and light at both scales.
The selected forward 15 degree gap matches the failed row. The full cold
fallback interval [-1, 7] and reason Endpoint side unavailable fit between
plot and table. Study shows the failed gap and start of the decisions JSON.
The full history requires scrolling. Synthetic display evidence only.

### Session 91 (2026-12-21) Screen 05 compact keyboard selection, partial

At 1000x768 in both themes and scales, Right on the plot selected forward
30 degrees and hid the fallback note. Left restored forward 15 degrees
and the original note. Study JSON matched the entire synthetic row after
each key. Direct widget events only. No foreground focus or visual approval.

### Session 92 (2026-12-21) Screen 05 reverse fallback, partial

At 1000x768 in both themes and scales, the full fallback note was visible
for synthetic reverse 15 degrees. Left selected reverse 30 and hid the note.
Right restored the original note. Study JSON matched each complete row.
Direct plot events only. Visual approval remains open.

### Session 93 (2026-12-21) Screen 05 direction change, partial

At 1000x768 in both themes and scales, direct plot Right and Left events
selected rows 6 -> 7 -> 6 at 90 degrees. Forward bounds [16,17] and reverse
bounds [20,21] retained their respective fixture-6 and fixture-7 low and high
run IDs. Parsed Study JSON matched each full synthetic row. Functional check
only. Visual approval remains open.

### Session 94 (2026-12-21) Screen 05 gate audit

Agent review of recorded evidence through s93. Functional and visual verdicts
remain partial. No new captures, numerical verdict or user approval.

- Selection and plot. Sessions 65-69 and 81-86 show separate 30 degree
  intervals [12,13] and [16,17] Bo, distinct markers, ring, table and warning.
  Coincidence clears the warning. The forward 15 to 30 degree span change
  exposes both intervals and four IDs. Sessions 90-93 cover fallback and
  keyboard movement across the turn. Direct events and Tab order (s87-89)
  leave visible focus and actual traversal unverified.
- Records. Sessions 63-64 and 71 cover CSV reconstruction, cancelled job
  reload and preview. Historical family selection remains unproven. Verify
  associated run links beyond displayed IDs and exported contents beyond
  preview. Keep the native save dialog out of unattended routes.
- Visual gaps. Sessions 72, 81 and 84-86 cover both themes and three sizes
  across scales. The 30 degree comparison and 60 degree break were reviewed
  separately. Still need one 30 degree selection with the forward break,
  intact reverse, flagged pair and enabled CSV together. Compare Study
  bounds and JSON with grouped Results, CSV placement and gap legend with
  the approved references. Record per-state hashes and shell deltas per
  GATES.md. Check long paths, negative values, missing capability and empty
  results for clipping, accessible text and stale evidence.
- Synthetic rows establish presentation only. Keep the real A4 cold versus
  predicted comparison separate (FIX-184). B3 recovery belongs to 06-07.

### Session 95. Screen 05 partial

Family history switched between two cancelled results with overlapping angles.
Preview closed on switch and reopened with the selected CSV. Functional check
only. Qualified run IDs and visual comparison remain open.

### Session 96. Screen 05 partial

At forward 30 degrees, selecting fixture A showed [12, 13] with history-a-lo
and history-a-hi. B showed [26, 27] with history-b-lo and history-b-hi.
Each selection reset Preview CSV and restored the matching JSON and CSV.
Synthetic presentation records only. Visual comparison remains open.

### Session 97 (2026-12-22). Screen 05 partial

Agent verdict for Family history only. Pass for A and B in dark and light
at all three sizes and both scales. Compared cropped clients with approved
05-dark and 05-light. Capture paths and SHA-256 are in checks.txt.

- The chooser below the table shows the complete timestamp and suffix
  (-1 A, -2 B). Preview and Export sit beside it, below the table instead
  of the reference header. At 1000 wide the CSV header extends beyond the
  viewport with a horizontal scrollbar. The fixture data line fits.
- Forward 30 deg shows A [12,13] history-a-lo / history-a-hi or B [26,27]
  history-b-lo / history-b-hi. Both IDs fit above the sticky action bar.
  Preview follows each switch without stale values. At 768 high, scroll
  Study for JSON. The reference groups evidence in Results.
- Shared native shell landmarks in logical px (content, dock, status)
  are 165/1110/868 at 1440x900, 165/950/768 at 1280x800 and 165/670/736
  at 1000x768. The canonical +64 dock boundary shift follows the existing
  330 px Study dock versus 394 px approved. Native status is 4 px taller.
- Single synthetic interval only. No solver verdict, two-trace comparison,
  focus test or user approval. Session 94 remaining layout and edge cases stand.

Session 98. Screen 05 empty family cleared selection, bounds, JSON and CSV and hid table and plot in both themes. Setup 300/300. Screen partial. Synthetic zero-row history entry after B with Preview CSV open at 1440x900. Preview and export disabled. History also hides with comparison. Programmatic reset only, no claim of user recovery or pixel review.

### Session 99. Screen 05 signed values (partial)

Agent review of 24 synthetic forward 30 deg clients, dark and light,
1000x768, 1280x800 and 1440x900 at 100% and 150%. See checks.txt for hashes.
Plot ticks show -12 above -13 or 1 above -1. Both table columns keep
the signs without clipping. Compact Study shows both endpoints and run IDs
above the action bar. CSV values fit even at 1000 wide. Scroll for JSON.
The route checks full bounds visibility and line fit, compares JSON with
the selected row and parses both endpoints from the CSV preview in each
state. No file dialog, solver qualification or full screen approval.

### Session 100 (2026-12-22) Screen 05 long paths

Screen 05 long JSON paths passed at 1000 x 768 in both themes and scales. Setup 316/316 each. Screen partial.
Synthetic qualified A and B share a long directory prefix. After each switch
the route checks the full JSON value, excludes the other path and checks
each character's cursor rectangle against the visible viewport while sending
local Down key events. No clipboard, file access through the URL or global
focus test. Missing capability remains pending.

### Session 101 (2026-12-22) Screen 05 unavailable engine, partial

Compare traces and Family history have no published capability key.
In gui/fluid/limitsearchpanel.cpp the comparison needs idle family rows
and the exposed Study panel. History swaps the local familyResult.
Run and Shell::dispatch(LimitFamilyJob) require an engine.

At 1000 x 768 in dark and light, switching B to A without that pointer
kept the chooser and selected JSON visible. Run disabled and the status
label contained Engine unavailable. B restored after reconnecting the
pointer. Synchronous widget check only. Warning visibility and clipping,
worker loss and foreground focus remain unverified.

### Session 102 (2026-12-22). Screen 05 partial

Agent review of 12 downscaled clients against approved 05 dark and light.
Combined forward state passes at both scales and all three sizes. Full
1:1 and Wipe review, foreground focus and user approval remain open.

- The blue diamond ring and selected forward row agree at 30 degrees.
  Study shows Bo [12,13] and both run IDs above JSON. The amber square
  series continues through the blue 60 degree gap. The legend uses Gap
  and the chart uses an x. The reference labels the break on the plot.
- The disagreement warning sits above the chart. The 15 to 30 degree
  flagged pair sits above the table. History and enabled CSV controls
  sit below it. The reference groups evidence in Results and CSV in
  the header. At 1000 wide the trailing columns need horizontal scrolling.
- Shared content, dock and status boundaries in logical px follow s97
  for both themes and scales. At 1440x900 these are 165/1110/868, at
  1280x800 165/950/768 and at 1000x768 165/670/736. Native Study width
  accounts for the canonical +64 px dock shift and status starts 4 px
  higher. No save dialog, reverse switch on this record or physics verdict.

## Session 103 - Screen 05 direction switch (partial)

Agent crop review of 05-fixture-reverse and 05-return-forward at 1000x768,
1280x800 and 1440x900 in dark and light at 100% and 150%. At 30 degrees
the ring surrounds only the amber square on reverse and only the blue
diamond on return. Both traces remain visible. Checks confirm Bo [16,17]
with no flagged pair, then [12,13] with the 15 to 30 degree pair restored,
matching run IDs and selected JSON. Full Wipe and user approval remain open.

## Session 104 - Screen 05 keyboard gap selection (partial)

Automated widget checks at 1000x768, 1280x800 and 1440x900 in dark and
light at both scales. Seven Right presses from forward 30 traverse rows
3 through 9. Forward 60 shows Gap (failed), reverse 60 shows Bo [18,19]
with fixture-9-lo and fixture-9-hi. Both retain the forward gap label,
exact selected JSON and unchanged CSV. No new visual approval or Wipe.

## Session 105 - Screen 05 history return (partial)

Automated checks in both themes at 1000x768, 1280x800 and 1440x900.
Preview opens on reverse 60 without moving selection. Switching to the
cancelled family closes it. Returning selects forward 0, Bo [10,11],
fixture-0-lo and fixture-0-hi. The gap label hides, JSON matches row 0
and the closed preview contains the original CSV. Visual review pending.

### Session 106 (2026-12-22) Screen 05 combined forward 30 deg

Agent pass for simultaneous trace, gap, selection and CSV visibility only.
Compared cropped contact sheets against both approved 05 images. No browser
Wipe, live focus check, solver qualification or user approval. Screen partial.

- Dark and light at both scales show the disagreement above the plot.
  The upper-left legend uses diamonds for forward, open squares for reverse
  and X for Gap. Approved uses a top-right Unresolved key and labels the
  break. Forward stops at 45 and resumes at 75 around the 60 degree X.
  Reverse continues across 60. The selected point has a ring instead of
  the reference vertical guide. The dashed 15 to 30 span and text below
  the plot identify the flagged pair [11,12] to [12,13].
- Row 3 highlights forward 30. Study shows dimensionless Bo [12,13],
  fixture-2-lo and fixture-2-hi above scrollable JSON. The failed 60 row
  has a reason and blank bounds. Rows follow schedule order, so reverse
  30 is farther down than in the interleaved reference. At 1000 wide
  scroll horizontally for trailing columns. The bounds and IDs still fit.
- Preview CSV and Export CSV appear beside history below the table at
  every size. Approved puts export in the header. Study mixes evidence
  with solver settings and emphasizes Run family. Grouped Results,
  prediction summary, run links and Inspect bracket parity remain open.
- Logical content / Study / status layout from s97 applies to both themes
  and scales. 1440x900 165/1110/868, 1280x800 165/950/768, 1000x768
  165/670/736. Canonical deltas 0/+64/-4 px reflect native 330 vs 394 px
  dock and 32 vs 28 px status area. Pixel probes confirm content and dock.
  At x = width - 155 the painted tab edge ends 29 px above bottom at
  100% and 28 at 150%, distinct from the nominal status layout boundary.

### Session 107. Screen 05 run links (partial)

Source audit for the session 94 records gap. Sessions 104-105 establish selection and history display. They do not establish artifact access.

- In gui/fluid/limitsearchpanel.cpp, limitFamilyHistory selects a stored family by family_id. Refresh replaces changed rows and selects row zero. Selection and model reset call showCase, which displays lower_run and upper_run as label text and the row as plain JSON. A failed row shows Gap and its JSON. No action follows those IDs.
- Review in Results depends on c->result and switches panels. Open run follows the selected single-search attempt. Results previews and Run folder use the single-search probe table. Open folder targets the shared project. None identifies the selected family endpoint, even when both histories exist.
- gui/mcp/tools_limitsearch.cpp emits endpoint IDs only for done rows. gui/fluid/limitsearch.cpp records search/attempt references. For failure inspection, match an available search's limit-search.json probes by attempt_id to obtain run_id. The attempts summary alone lacks run_id. Handle missing records and unstarted cases explicitly. The synthetic forward 60 degree failure in gui/verify_limitsearch.cpp has only a reason and no attempt references.
- Next verify read-only lower and upper inspection against private RunStore artifacts, including history changes and clearing on gaps. Keep failure links for Screen 06 separate. No visual verdict or folder launch.

### Session 108. Screen 05 endpoint inspection (partial)

Lower log and Upper log follow the selected qualified case below its JSON.
The route uses synthetic private search records and distinct worker transcripts.
It checks both previews, a failed row retaining IDs, deselection and history
switch to a missing record. No folder launch, visual verdict or solver claim.

### Session 109. Screen 05 compact endpoint logs (partial)

Agent review of build-gui/fit109/fixed/{base,scaled}/limit-search/05-endpoint-*.png.
Eight Study viewport grabs at 1000 x 768, dark and light, 100% and 150%.
Synthetic forward 30 degree case. Bounds 12 and 13 with run IDs remain
above JSON. Equal-width Lower log and Upper log buttons fit below JSON.
Each preview shows the corresponding ID, SHA-256 verification and distinct
low or high transcript without clipping. Local Space and scrollbar Down
events plus tab-chain inspection only. No foreground focus or focus-ring
verdict. This covers the evidence dock subset, not full Screen 05 approval.

### Session 110 | Screen 05 partial
Compact Study 1000 x 768, dark and light at both scales. Synthetic
lower and upper logs matched the selected run header and exact last
65,536 ASCII bytes. Switching reset scroll and cursor to the start.
Local Page Down events brought the end marker into view for each.
Functional checks only. No foreground focus or new visual verdict.

### Session 111 | Screen 05 partial
Compact light theme after both endpoint checks at 1000 x 768. Local Space
on Lower replaced Upper with only the lower ID and verification error.
Upper reopened with its exact verified tail. Functional evidence only.

### Session 112 | Screen 05 partial
At 1000 x 768 in light theme, local Space on Lower cleared the previous
Upper tail and showed only the lower ID and Worker log unavailable.
Upper reopened with its exact verified tail. Functional checks only.

### Session 113 | Screen 05 partial
Agent pass for compact endpoint access only. Compared the eight session 112
widget grabs with the Results area of approved/05-dark.png and 05-light.png.
At 1000 x 768, both themes and scales show forward 30 deg, dimensionless Bo,
Lower 12 and Upper 13 with distinct run IDs. The reference uses inline links.
Here two equal-width buttons below scrollable JSON have a visible gap and
complete labels. Each opens a separate view of the chosen log in the same
pane. Its ID matches the corresponding bound. SHA-256 verified (last 64 KiB)
fits on one line clear of the scrollbar. The first tail line is a fragment
("t" or "r output") at the byte cutoff. Subsequent low/high lines are intact.
No verdict on the full dock, prediction, warning, focus or canonical layout.

## Screen 05 Prediction audit (s114, partial)

Approved 05-dark.png Results crop, forward 30 degrees. Sessions 90-93
checked the compact fallback note, trace navigation and turn. Session 94
left prediction open. In gui/fluid/limitsearchpanel.cpp selection reads
Qt::UserRole, exposes row JSON and shows the first fallback bounds and
reason. The setup fixture in gui/verify_limitsearch.cpp explicitly lacks
an endpoint side. It cannot substantiate the illustrated "Both below".

| Approved field | Evidence and limits |
| --- | --- |
| Previous angle (15 degrees) | gui/fluid/limitsearch.cpp schedules from the last done interval on that trace. planWindow checks branch and puts the case key only in predicted.reason. A gap can separate rows and fallback can change the final branch. Persist the source key with the prediction and resolve angle by case within this family and trace. Leave legacy evidence unknown if unlinked. This identifies a window source, never a warm start. |
| Endpoint check (Both below) | widened.reason can name a side, but a widening limit can trigger fallback without recording it. Final lower_run and upper_run describe the accepted bracket. For the initial prediction, attempts link search/attempt IDs to limit-search.json probes. Check search_id and spec.json family identity, case, trace, search ordinal and window before matching both successful endpoint samples to the predicted bounds. Missing, failed or ambiguous evidence cannot establish a side. A later widening needs its own result. |
| Fallback (Independent cold search) | decisions[].step = fallback records the cold window and reason. cold alone is an initial search. An unaffordable restart records unresolved without fallback. Distinguish a planned restart from execution and qualification using the corresponding cold search evidence and terminal status. |

gui/mcp/tools_limitsearch.cpp writes family.json with ordered decisions
(step, lower, upper, reason), counts and attempt references. It writes
limit-search.json before trimming inline probes. Family rows alone lack
structured per-window endpoint outcomes. Failed-row links remain Screen 06.

### Session 117 | Screen 05 compact prediction through fallback

Agent review passed for the two labels only. At 1000 x 768 in light and
dark, both scales, synthetic qualified 30 deg rows kept their distinct
bounds and source lines (forward 15 deg, reverse 45 deg). The centre
showed Cold fallback [-1, 7] and Endpoint side unavailable without
clipping. See build-gui/fit117/{final,native}/limit-search/*-1000-{prediction,reason}.png.
Separate widget crops verify text fit. Screen 05 remains partial pending
endpoint evidence and the remaining layout work.

## Screen 05 initial prediction through fallback (s118, partial)

Saved fit52 fixture|forward|10 proves fallback alone cannot establish
"Both below". Search 1 (predicted, cold-0) had accepted, converged
p00.a1 at 0.3125 below and p01.a1 at 0.5 above. Their runs were
20261221-130651-2 and 20261221-130651-3. The midpoint p02.a1 at
0.40625 was indeterminate inside the tolerance band. Both endpoint
sides survived in limit-search.json despite the indeterminate search.

Search 2 (cold, cold-1) restarted on [-1, 1]. Even 0.5 recurs as
p03.a1. The row's lower_run and upper_run belong to cold p05.a1
and p06.a1 at 0.375 and 0.4375. Neither identifies a predicted probe.
The row alone lacks sides. This older record also lacks source_case.
No widening or same-side pair was exercised here.

For initial sides, require the first predicted search and a unique
accepted, successful probe at each original bound within that search.
Keep missing, inconsistent, ambiguous or indeterminate evidence unknown.
Do not match the initial branch against the final branch or infer
endpoint failure from a later probe. See s118 checks for identity fields.

## Screen 05 compact prediction sides (s121, partial)

Agent pass for 1000 px Study labels in dark and light at scales 1 and
0.6666666667. Reviewed 16 widget crops under build-gui/fit121/<scale>/
limit-search/*-1000-{prediction,reason}.png. At 30 deg, forward showed
15 deg source and reverse 45 deg. Both showed below/above and the full
cold fallback reason without clipping. Synthetic bounds and reason test
layout only. Full screen comparison and user approval remain open.

### s122 Screen 05 qualified fallback audit (partial)

The compact 30 degree example cannot occur as written. In
gui/verify_limitsearch.cpp the forward source is [11,12] and reverse
source [17,18]. Neither fits the predicted [2,3]. The final [12,13]
and [16,17] both exceed the cold maximum 7. The qualified example
drops unresolved but inherits the failed row's Endpoint side unavailable.
That path requires not_bracketed and no usable endpoint side in
gui/fluid/limitsearch.cpp. The fixture supplies below/above and no p02.

The combination of known initial sides and successful fallback is real.
In fit52 the midpoint failed. The source is in predicted.reason only.
Current gui/mcp/tools_limitsearch.cpp adds source_case on prediction.
Keep the unresolved navigation test intact. Give only the qualified
compact copies their own source and selected bounds using fit52 values,
predicted, fallback and accepted decisions, cold branch, matching attempt
IDs and midpoint evidence. Keep trace-specific keys and angles. Assert
the full longer reason independently of noteText and recheck wrapping.
The s121 verdict covers only the shorter synthetic label.

### s123 Screen 05 qualified compact fallback (partial)

Agent pass for 16 widget crops in build-gui/fit123/review.png at scales
0.6666666667 and 1, dark and light. At 1000 px both 30 deg traces show
[0.375, 0.4375] with distinct run IDs, forward source 15 deg or reverse
45 deg, and below/above. The cold [-1, 1] explanation fits one line
through "inside the tolerance band". Synthetic display evidence only.
Surrounding Study layout and user approval remain open.

## Session 124 compact qualified comparison

Agent pass for simultaneous visibility only. Reviewed eight *-1000-study.png
client captures (checks above), 1000x768 logical at 100% and 150%, both
themes. In each synthetic 30 deg case the ring and highlighted row match
the Study trace. The full cold [-1, 1] midpoint reason fits between plot
and table. With Study scrolled to bounds, [0.375, 0.4375], both run IDs,
15 deg forward or 45 deg reverse source and below/above precede JSON.
Both log buttons and Study detach fit above solver settings.

Approved 05 groups prediction and fallback in Results. Here the warning
and fallback sit centrally, with raw evidence and solver controls in Study.
History and CSV sit below the table. Run family replaces the reference
Inspect bracket action in the dock footer. No flagged pair detail in this
state. Screen remains partial pending wider comparison and user review.

## Session 125 wider qualified comparison

Agent pass for simultaneous visibility only. Compared downscaled sheets
of 16 client grabs (*-1280-study.png and *-1440-study.png in s125 final
routes) with approved 05 dark and light. At 1280x800 and 1440x900,
100% and 150%, the ring and selected 30 deg row follow the forward
circle or reverse square. Reverse sits near the bottom at 1280.
The cold [-1, 1] midpoint reason fits above the table while Study shows
[0.375, 0.4375], run IDs, source (15 or 45 deg) and below/above over JSON.
At 1440 the Compare traces heading also fits above the bounds.

Approved Results groups fallback with prediction. Here disagreement
sits above the plot, fallback below it and logs beside Study evidence.
History and CSV remain below the table. Run family occupies the dock
footer. No flagged pair detail visible. The synthetic fixture retains
sample row 2 span_step despite changed intervals. Exclude span semantics
from this verdict. Screen 05 partial, user approval pending.

### s126 Screen 05 midpoint flag evidence (partial)

The s125 exclusion remains for those captures. The new setup check compares
the selected JSON with the midpoint row, checks both for absent span_step
and verifies the pair label stays hidden. The separate sample still tests
the flagged forward pair, reverse selection and gap. No new visual verdict.

### s129 Screen 05 compact CSV preview (partial, agent review)

Reviewed eight 1000 px client comparison panel crops under
build-gui/fit129/settled/limit-search/*1000-csv-{start,tail}.png.
Light and dark agree. Table headers through Reason and CSV headers from
geometry through reason are readable. Later CSV fields require horizontal
scrolling. Preview starts at the first record for either trace. Scrolling
to the selected record's tenth attempt reveals the final p06.a1 suffix
in all four cases. Forward 30 deg stays highlighted with cold-1 and
0.375 to 0.4375. Reverse shows rows 5 through 9 at both positions,
hiding the selected case (FIX-188). Selected context fails reverse.

### s130 Screen 05 compact CSV selection (partial, agent review)

Eight table crops from build-gui/fit130/after/limit-search/*1000-csv-*.png
show highlighted 30 deg forward row 3 or reverse row 12 with bounds
0.375 and 0.4375 at preview start and tail in both themes. FIX-188 passes.

### s131 Screen 05 wider recorded previews (partial, agent review)

Reviewed 16 start and tail captures under build-gui/fit131/cap/limit-search/
using sample.png, review.png and strips.png in fit131. At 1280 and 1440 px
in light and dark, the table highlights 30 deg forward row 3 or reverse
row 12 with bounds 0.375 and 0.4375. Preview starts at the geometry column.
Horizontal scrolling exposes the tenth attempt suffix p06.a1 in all eight cases.

### Session 132 - Screen 05 flagged span audit (partial)

Reviewed s131 assertions and capture inventory against the prior agent review.
Selecting forward 30 shows absolute change 1 and both intervals, 15 [11,12]
and 30 [12,13], with both run IDs per interval. The route checks exact text,
visible regions and label heights on selection and return. Reverse 30 [16,17]
clears the pair because only row 2 has span_step. This leaves reverse inspection
unproven. FamilyPlotView::flaggedPair requires from_run to match the previous
lower run, which for reverse row 11 would be fixture-10-lo at 45 [17,18].
Midpoint fallback has no span_step and supplies no flag evidence.

### Session 133 - Screen 05 reverse flagged pair (partial, agent review)
Reviewed comparison and Study crops of 05-reverse-flag-{dark,light}-{1000,1280,1440}.png
under build-gui/fit133/cap/limit-search. Absolute change 1, 45 deg [17,18]
to 30 deg [16,17] and fixture-10-lo/hi and fixture-11-lo/hi appear together
with reverse 30 deg bounds in Study. Exact label and visibility checks passed.
The table crop shows earlier rows. Check row 11 visibility after reset separately.
Synthetic display evidence only. No solver or user approval claim.

### Session 134 - Screen 05 selected cell (partial, agent review)
Compared fit133/cap and fit134/final reverse-flag bottom crops in table.png.
Same clipping with saved history and plot keys in both themes. At 1000, 1280,
1440 px, row index 11 occupied y=210..238 of 221, 240..268 of 253 and
330..358 of 353 respectively. Text cut off at two smaller widths and readable
at 1440. Immediate reset gave identical geometry. FIX-189 remains open.

### Session 135 - Screen 05 selected cell (partial, geometry check)
Saved reverse history, 11 Right events. Both themes at 1000, 1280 and 1440 px
kept row 11 inside the table viewport after the flagged pair appeared.
Cell y ranges were 180..208 of 221, 210..238 of 253 and 300..328 of 353.
Pair and bounds remained fully visible together. FIX-189 verified.

### Session 136 - Screen 05 reverse 30 deg audit (partial)
Compared approved/05-dark.png and 05-light.png in se-fit-mockups with
fit135/cap/limit-search/05-reverse-flag-{dark,light}-{1440,1280,1000}.png
under build-gui. Same verdict for both themes at 1440x900, 1280x800 and
1000x768. Agent review of downscaled clients only. Reference selects forward.

- Pass for trace identification. Upper-left Forward circle, Reverse square
  and Gap cross replace the upper-right key. Forward uses circles, correcting
  s106's diamond description (limitsearchpanel.cpp draws a radius 3 ellipse).
  Reverse 30 has a ring. The dashed amber segment and pair below the plot
  distinguish 45 to 30. Both traces are continuous here. Use s106 for the
  missing point, not this fixture.
- Pass for selected row and bounds after FIX-189. Highlighted reverse 30
  matches Study Bo [16,17] and fixture-11-lo/hi. Schedule order separates
  the two 30 rows at compact widths. Approved puts them together. Warning
  above plot conveys disagreement but does not show both intervals.
- Partial for evidence and actions. Study shows JSON and Lower/Upper log
  above solver settings. The pair sits above the table, CSV below it.
  Approved groups prediction and span evidence in Results with Inspect
  bracket prominent. Run family remains prominent here. Separate fallback
  and log checks do not establish that combined layout.
- s106 covers forward at both scales. This review lacks a matched reverse
  flagged comparison at the second scale, browser Wipe and focus evidence.
  Retain s106 chrome deltas for review. No user approval.

### Session 137 - Screen 05 reverse 30 deg at 150% (partial)

Agent comparison against s136 using the same filenames under fit137.
Dark and light clients measured 1500x1152, 1920x1200 and 2160x1350
for 1000x768, 1280x800 and 1440x900 logical. PNG metadata still says
96 dpi. Physical dimensions establish scale. See build-gui/fit137/grid.png
for plot and Study crops. Row containment checked separately by the route.

- All six retain the upper-left Forward circle, Reverse square and Gap
  cross key. The selected amber square has a ring at 30 degrees. The
  dashed segment leads from 45 [17,18] to 30 [16,17], absolute change 1.
- Selected row index 11 matches fit135 exactly in both themes. Logical
  y ranges in ascending width order were 180..208 of 221, 210..238 of
  253 and 300..328 of 353. Study retains reverse Bo [16,17] and
  fixture-11-lo/hi. Lower log and Upper log remain visible below JSON.
- Scale comparison passes for these landmarks. The s136 evidence grouping
  difference remains. No combined fallback verdict, Wipe, foreground focus
  test or user approval.

## Session 138 ? Screen 05 reverse 30? evidence audit

Gate 05 requires inspection of both states. A4 starts a fresh cold branch
after prediction failure. A5 keeps the two histories distinct.

- In gui/verify_limitsearch.cpp, reverseRecord saves reverseFlagged with
  the absolute flag from row 10 to 11 and no prediction decisions. The
  combined record saves interrupted with the forward flag and 60? gap.
  Neither supplies reverse 30? fallback. checkSource tests a label alone.
- The separate saved midpoint fixture already records reverse 45? on
  cold-0, a predicted window with an indeterminate midpoint, then a cold
  retry on cold-1. Study reads the fallback decision and earlier source.
  Initial sides require matching private probes (gui/fluid/limitprediction.h).
  Preview CSV checks the accepted interval and ten attempt references.
  These are synthetic records. They cannot establish real solver fallback.
- gui/fluid/limitsearch.cpp reports a new branch break. A span_step can
  describe a break without flags. gui/fluid/limitfamilyplot.h links only
  same-branch neighbors. Study derives the pair from that link. Carrying
  the original flag across the restart would misrepresent the comparison.

Missing check for Gate 05: switch histories at the same reverse angle.
In reverse midpoint setup after closing Preview CSV, recall reverseRecord,
saved, then reverseRecord again before restoring combined. Verify reset to
row 0 and use eleven plot Right keys each time. Check row 11 and exact
selected JSON. Both flagged visits must show the 45? pair and [16,17]
with no fallback, source or initial sides. The middle visit must hide the
pair, break the plot link, show [0.375,0.4375], source 45?, below/above
and the full cold reason. Preserve the existing CSV checks. No Export CSV.
Screen remains partial. No new captures or visual verdict.

### Session 139 - Screen 05 reverse 30 history selection (partial)
Both themes at widths 1000, 1280 and 1440 passed the keyboard round trip
after closing Preview CSV. Each recall reset to row 0. Eleven plot Right
events selected row 11 with exact JSON. The flagged visits linked row 10
and showed the 45 to 30 pair and [16,17] without prediction or fallback.
The cold visit broke the link and hid the pair. Bounds [0.375,0.4375],
source 45 deg, below/above and the full cold reason matched the midpoint
fixture. Functional evidence only. The s136 layout gaps remain.

### Session 140 - Screen 05 forward 30 history selection (partial)
Both themes at widths 1000, 1280 and 1440 passed combined to saved to
combined. Each reset selected row 0. Two plot Right events selected row 2
with the exact JSON for that history. Both combined visits linked row 1,
showed the flagged 15 to 30 pair and [12,13] with matching run IDs, and
hid fallback. Saved history broke the link, hid the pair and restored
the midpoint bounds and fallback text. Functional checks only. The s136
layout gaps remain open.

### Session 141 - Screen 05 selected trace comparison audit (partial)

Approved 05-dark at half size places forward 30 and reverse 30 in adjacent
rows with separate branch names and exact Bo intervals. Results identifies
the selected trace and says both intervals are retained. In s136 the compact
schedule separates those rows. No new client capture or visual verdict.

In gui/fluid/limitsearchpanel.cpp, modelReset updates limitTraceWarning
from hasDisagreement(). It reports any strict separation in the family.
Its geometry/angle map replaces earlier forward entries on duplicate keys.
An overlapping selection may still have a family warning. Keep that scope
explicit. showCase already handles selectionChanged and modelReset, reads
the selected JSON and updates the flagged pair. Add a separate plain-text
comparison above the plot there. Keep endpoint actions on the selected row.

Proposed first check in gui/tests/limitsearch_cases.h for a pure lookup
beside familyPlot in gui/fluid/limitfamilyplot.h, before UI work:

- Use only current sourceRows and selected source index. Require one row
  per direction at the same geometry and finite numeric angle (30 equals
  30.0). Reject duplicates before filtering gaps, missing branch identity
  and conflicting event, parameter or units. Branch names are local to a
  trace (limitsearch.cpp opens cold branches independently). Preserve both
  labels. Equal suffixes neither establish nor disprove a match.
- Select fixture indices 2 and 11 in turn. Expect the same ordered pair
  forward f [12,13], reverse r [16,17]. Preserve original decimal strings.
  Use familyPlot bounds validity and strict separation. Touching and
  coincident intervals retain both rows without a disagreement claim.
- Add another reverse branch at 30, change geometry, fail one row, invert
  bounds and clear selection in independent cases. Expect no pair in each.
  Keep the surviving row available. Never interpolate or reuse prior data.

Later extend verify_limitsearch.cpp setup to switch via plot keys, reset
to the 60 forward gap and deselect. Check comparison clears, reverse evidence
survives selection of reverse 60 and the global warning remains independent.
Review compact height in both themes. No CSV dialog needed.

Session 143, Screen 05 partial. Agent review of 1000x768 Study crops from
fit143/cap/limit-search/05-fixture-{forward-dark,reverse-light}-1000.png.
Both show the selected run IDs, Disagreement at 30 deg, Forward f [12, 13],
Reverse r [16, 17], JSON and both log buttons together. No full-screen verdict.

### Session 145 - Screen 05 selected comparison (partial)
Agent verdict for Study only. All ten remaining crops passed in
build-gui/fit144/cap/limit-search/05-fixture-{forward,reverse}-{dark,light}-{1000,1280,1440}.png.
Both directions and themes passed at 1280x800 and 1440x900. At 1000x768
forward light and reverse dark passed here. Session 143 covers the other two.

Each crop shows Disagreement at 30 deg, Forward f [12, 13] and Reverse r
[16, 17] without clipping. Forward shows fixture-2-lo and fixture-2-hi.
Reverse shows fixture-11-lo and fixture-11-hi. The JSON pane and both
Lower log and Upper log buttons are visible together. This review does
not cover the plot, table or control behavior.

### Session 146 - Screen 05 forward 30 deg at 1440x900 (partial)

Agent review of approved/05-{dark,light}.png under se-fit-mockups against
build-gui/fit144/cap/limit-search/05-fixture-forward-{dark,light}-1440.png.
Same findings in both themes at 52% viewing scale. Fixture values differ
from the illustration. Compared selection and relationships only.

- Forward 30 ring and highlighted row agree with Study [12,13] and
  fixture-2-lo/hi. Study now shows Reverse [16,17] alongside Forward,
  resolving the s136 interval visibility gap for this selection. The
  warning above the plot still applies to the whole family.
- Forward breaks at 60 with a cross and an empty bounds row explaining
  the failed upper probe. Reverse continues. Upper-left circle/square/gap
  key differs from the upper-right circle/diamond/unresolved key.
  Dashes identify the flagged forward 15 to 30 span here, whereas the
  reference uses dashes for reverse. The ring replaces the vertical guide.
  Plot lacks the visible signed Bo title and midpoint explanation.
- All 14 rows fit in schedule order with unused space on the right.
  The two 30 rows remain separated. Approved shows five rows with the
  pair adjacent. The flag and endpoint IDs appear above the table.
  Study shows JSON, log buttons and solver settings. Results groups
  prediction, fallback and span metrics with Inspect bracket in approved.
  Run family remains primary and Export CSV stays below the table.
  This capture does not establish combined fallback or action parity.

### Session 147. Screen 05 compact plot key, agent review only

Qt 6.8.3 limit-search setup at effective 100% (QT_SCALE_FACTOR=0.6666666667).
Reviewed plot crops from build-gui/fit147/cap/limit-search/05-fixture-forward-{dark,light}-1000.png
at 1000x768. Forward 30 selected in the synthetic two-trace fixture.
Both themes show Signed Bo: interval midpoints at upper right, clear of
the forward circle, reverse square and gap key. The selection ring at 30,
dashed 15 to 30 connection and full reverse trace remain visible. The
cross below the axis at 60 interrupts forward only. Each marker sits
halfway along its own vertical bounds bar. The right-hand caption covers
the missing quantity and midpoint explanation from s146. Grouping and
legend differences remain. Screen partial.
SHA-256 for the build based on 1cf90cd2 plus this session's changes
- GUI 7F4B1FD09010FB0A60448AD9680156B51D95FAEA9EAC989B166148C8A89BF9A3
- Engine 781923E88D8B4F9977680C00A21A47FFA0A89561111234E40FDD4702E79D4615
- Fixture source gui/verify_limitsearch.cpp D077D691F3C8FF4596068FA4A02318F760C9074492B4F237567A4FCDDBCD2DCF

### Session 148. Screen 05 signed Bo key, agent review only

Reviewed forward 30 plot crops in both themes from
build-gui/fit148/cap/limit-search/05-fixture-forward-{dark,light}-1000.png
(1000x768 at 150%, 1500x1152 physical) and the corresponding fit147
1280x800 and 1440x900 captures at 100%. All six pass for key visibility.
The upper-right signed Bo midpoint caption clears the left legend.
The ring encloses the forward 30 marker at the end of the dashed
15 to 30 span. The cross at 60 breaks only forward. Reverse squares
stay connected above the separate forward circles.

Gate 05 remains partial. The reference uses a diamond and dashes for
reverse, an unresolved key and a vertical selection guide. Here dashes
mean flagged span on either trace. Only the tooltip explains them.
The Gap key indicates absent bounds. The ring selects one interval.
The table ordering and Study grouping differences from s146 remain
outside this plot review. No CSV action or solver qualification.

### Session 149 - Screen 05 flagged span legend (partial)

Agent review of the upper plot in fit149/cap/limit-search/
05-fixture-forward-{dark,light}-1000.png at 1000x768. Both crops show
three dashes before Flagged span, clear of Gap and the signed Bo key.
Dashes still identify flagged spans on either trace. Reverse keeps its
amber squares. No change to selection or flag calculation. Compact
150% and wider visual comparison pending. No Export CSV interaction.

### Session 150 - Screen 05 flagged span comparison (partial)

Agent review passed all 12 plot crops from 05-fixture-forward and
05-reverse-flag in both themes. Compared build-gui/fit150/cap/limit-search
at 1000x768 (1500x1152 physical) with fit149/cap/limit-search at
1280x800 and 1440x900 (100%). Three dashes precede Flagged span
with space on both sides between Gap and the signed Bo caption.
Blue dashes connect 15 to 30 degrees. The reverse fixture retains
those dashes and adds amber dashes from 45 to 30 degrees. Adjacent
segments stay solid. The ring follows the selected trace at 30.
The reference vertical guide remains absent. No Export CSV interaction.

### Session 151 - Screen 05 selected angle (partial)

Both approved 05 images show a muted dashed vertical through both
30-degree points down to the angle axis. All 12 session 150 comparison
crops lack that guide. In the 700 px wide composites under build-gui/fit150,
the blue circle, amber square and 30 tick align near x = 271, 260 and
256 for compact, 1280 and 1440 respectively. These are display positions.
The neutral ring moves from the circle to the square in both themes.
Colored dashes run along the flagged segments and remain distinct from
the ring. The ring identifies direction but leaves the space between
the two intervals and the tick unmarked. The plot painter uses angleX
for both marks and ticks and draws only a row ellipse for selection.

### Session 153 - Screen 05 angle guide (partial)

Agent review passed for selection visibility in 24 plot views. Compared
approved 05 dark and light with 05-fixture-forward, 05-reverse-flag,
05-gap-forward and 05-gap-reverse in both themes under cap/limit-search
in build-gui/fit152 (1440x900 and 1280x800 at 100%) and build-gui/fit153
(1000x768 at 150%, 1500x1152 physical). Crops scaled for alignment
and visibility only.

At 30 degrees the guide crosses both markers and meets the tick.
The ring switches from blue circle to amber square. Blue 15 to 30
dashes remain visible, as do amber 45 to 30 dashes in reverse-flag.
Unlike the dashed reference guide, the solid guide leaves dashes
for flagged spans. At 60 the guide leaves 30 and aligns the forward
gap cross with the continuous reverse trace. The ring encloses only
the selected cross or square. No blue segment bridges the gap.
No Export CSV interaction. Table grouping remains open.

## Session 154 - Screen 05 table grouping (partial)

Approved 05 dark and light place Forward 30 and Reverse 30 together.
In 05-fixture-forward and 05-reverse-flag the scheduled rows are 3 and
12 (one-based). Both themes gave identical results. The selected row
was fully visible in every crop. The table below describes the other row.

| Client | Forward selected | Reverse selected |
| --- | --- | --- |
| 1000x768 at 150% (fit153) | Off screen | Off screen |
| 1280x800 at 100% (fit152) | Clipped below row 11 | Off screen |
| 1440x900 at 100% (fit152) | Fully visible | Off screen |

Only 2/12 views show both full rows. Neither groups them by angle.
These captures show separate selections, not a live switch.

In gui/fluid/limitsearchpanel.cpp plot arrows step one table row.
Markers, flagged pairs, trace comparison and prior prediction lookup
use source indices. gui/verify_limitsearch.cpp checks Right from reset
and previousRow. Sorting the underlying rows would change history.
The panel reads family.csv only for matching source rows and family ID.
gui/mcp/tools_limitsearch.cpp passes familyRows(run) to familyCsv in
gui/fluid/limitsearch.cpp, which writes input order including gaps.

Consider a two-row comparison above the scheduled table using
selectedTracePair. Keep keyboard and CSV order intact. First check
compact space and whether extending the existing Study comparison
would avoid clipping the scheduled table.

### Session 155 - Screen 05 compact layout recommendation (partial)

Compared approved/05-dark.png with downscaled fit153/cap/limit-search
05-fixture-forward-dark-1000.png and 05-reverse-flag-light-1000.png
(1000x768 logical, 150%, copies in build-gui/fit155). Approved 05
puts both 30 degree rows together and highlights Forward. In the saved
clients the table shows eight and seven complete rows respectively.
The flagged span explanation sits immediately above its header.
Two additional rows at the existing height would leave about six
and five full rows before any new header or spacing.

Keep the pair in Study. In both selections limitTraceComparison already
fits the verdict and two branch intervals in three lines above JSON,
with both log buttons visible. Mark the selected direction on its own
line within that pair, keeping Forward first and Reverse second.
Reuse the existing label and leave table, plot traversal and CSV order
unchanged. Check wrapping with long bounds before claiming compact fit.
This addresses selection context only. The other run IDs and status
still require switching rows, unlike the approved adjacent table rows.

## Session 157 - Screen 05 Study selection (partial)

Agent review passed for the short intervals in all 12 saved clients.
Reviewed the rightmost 330 px at y=244..559 in build-gui/fit156/after/limit-search
for 05-fixture-forward and 05-reverse-flag, dark and light, at widths
1000, 1280 and 1440. The three lines show disagreement at 30 deg,
Forward f [12, 13] and Reverse r [16, 17] in that order without wrapping.
Only the selected line carries >, matching the JSON branch f (fixture-2)
or r (fixture-11). Lower log and Upper log remain fully visible side by
side below JSON. Long bounds and the approved adjacent table layout
remain unresolved. No user approval implied.

### Session 158 - Screen 05 compact precision

Agent review of four Study crops in build-gui/fit158b/cap/limit-search/05-precision-*.png
at 1000x768, dark and light, rows 2 and 11. After scrolling to the
selected bounds, the marked interval wraps after the comma. The other
interval fits one line. All digits remain visible in Forward f
[12.123456789012345, 13.987654321098765] and Reverse r
[16.123456789012345, 17.987654321098765]. Forward stays first.
Lower log and Upper log fit side by side below JSON in all four views.
Synthetic display fixture only. Adjacent table layout remains partial.

### Session 159 - Screen 05 adjacent rows (partial)

Compared approved/05-dark.png (1440x900) with the saved fit156/after/limit-search
05-reverse-flag-light-1000.png (1000x768) for layout only. Downscaled copies
are in build-gui/fit159. The reference stacks both 30 degree rows, including
branch, bounds, runs and status. The compact table shows rows 6 through 12
in full. Reverse is selected on line 12 and Forward is on line 3, nine
positions away. Scrolling alone cannot fit that pair in seven lines.
Study shows both intervals together but only the selected run pair above
them. Session 158 already verified wrapped precision in both directions.

Recommend adding the opposite table line number to the existing Study
verdict, e.g. "Disagreement at 30 deg (Forward row 3)" for Reverse selected.
Use the matched model row plus one. Keep both interval lines untouched,
including the selected marker. This locates the other runs and status
without consuming another table row or reordering traversal or CSV.
Check both directions with long bounds and both log buttons visible.
This still requires navigation to inspect the opposite runs. Adjacent
table parity remains open. No new route or user approval.

### Session 161 - Screen 05 opposite row and wrapping

Agent review at 1000x768 of saved synthetic fixtures under
build-gui/fit160/after/limit-search in dark and light. Crops in
build-gui/fit161/review.png cover 05-precision-*-2.png, 05-precision-*-11.png,
05-fixture-forward-*-1000.png and 05-reverse-flag-*-1000.png.

All eight verdicts fit one line. Forward points to Reverse row 12 and
Reverse points to Forward row 3. The > follows selection. Short intervals
each fit one line. Only the marked 17-digit interval wraps after the comma,
with all digits and the closing bracket visible. Lower log and Upper log
fit side by side below JSON in every view. The scroll area cuts through
Maximum convergence iterations at the bottom, below the evidence controls.

Partial against approved/05-dark.png and 05-light.png. Study uses plain
text and raw JSON where Results highlights disagreement and groups
prediction and span details. The opposite row number still requires
navigation to see its run IDs. No user approval or live interaction.

### Session 163 (2026-12-22) compact Study opposite IDs

Agent review passed 4/4 saved 330 x 545 panels from
`build-gui/fit162/after/limit-search/05-precision-{dark,light}-{2,11}.png`.
At 30 degrees, Forward row 3 shows Other lower fixture-11-lo and Other
upper fixture-11-hi. Reverse row 12 shows fixture-2-lo and fixture-2-hi.
Each pair matches the selected endpoints in the reciprocal capture.
In both themes only the > marked interval wraps after the comma. All
17 digits of each bound and both closing brackets fit. Lower log and
Upper log have complete labels and borders below the scrolling JSON.

Screen 05 remains partial. The forward span flag is buried in JSON.
This review covers fixture IDs and visibility only. User approval pending.

## Session 165 (2026-12-22) Screen 05 compact span flag

Agent review passed 4/4 saved 330 x 545 Study panels from
`build-gui/fit164/after/limit-search/05-precision-{dark,light}-{2,11}.png`.
At 30 degrees in both themes, Forward row 3 shows "Flagged span change
(absolute): 1" above JSON. Reverse row 12 clears the line. Both exact
17-digit intervals retain their closing brackets. Only the selected
interval wraps. The selected and opposite lower and upper IDs swap
between fixture-2 and fixture-11 with their lo and hi suffixes intact.
Lower log and Upper log retain full labels and borders in every panel.

Screen 05 remains partial. These captures do not establish fallback
behavior. Export CSV stayed closed. User approval pending.

### s166 Screen 05 fallback audit (partial)

Static review against gate 05 and A4/A5. In gui/verify_limitsearch.cpp
the unresolved 15 degree case checks the cold window [-1, 7] and reason.
Plot keys clear and restore the note and JSON in both directions.
The separate qualified 30 degree fixture scripts an indeterminate
midpoint and cold restart in [-1, 1]. It checks the prediction source,
initial sides, recovered bounds [0.375, 0.4375] and visible reason.
Recalling flagged, cold and flagged records checks the selected JSON,
plot break on cold-1, bounds, fallback note and flagged pair visibility.
Synthetic records cannot prove a solver discontinuity triggers fallback.

Study also renders a span summary in traceComparison in
gui/fluid/limitsearchpanel.cpp. The recall loop checks pair but misses
this second label. Extend that loop to check visible comparison text on
each visit. Expect the selected cold-1 interval with no flagged span
line on cold recall, the original flag on return, and the correct
opposite interval and endpoint IDs throughout. Cover both directions.
No GUI run or Export CSV interaction this session.

## Session 171 - Screen 05 consolidated agent verdict (partial)

Review of recorded gate 05 evidence through s170. Each column covers dark
and light. Visual results combine revisions. Compact plot and table reviews
used 150% scaling, larger clients 100%. No fresh capture or user approval.

| Synthetic two-trace fixture | 1440x900 | 1280x800 | 1000x768 |
| --- | --- | --- | --- |
| Signed Bo midpoint key, circle/square, flagged span legend (s147-150) | Pass | Pass | Pass |
| 30 deg selection ring, flagged segment, 60 deg gap and intact reverse trace (s153) | Pass | Pass | Pass |
| Selected table row visible (s154) | Both selections | Both selections | Both selections |
| Opposite row fully visible (s154) | Forward selected only | Neither | Neither |
| Study disagreement, separate f [12,13] and r [16,17], selected marker, JSON and log controls (s157) | Pass | Pass | Pass |
| Flagged to cold to flagged recall, comparison and CSV preview (checks.txt s167-170) | Both directions | Both directions | Both directions |

Study keeps bounds separate without averaging. Compact precision reviews
(s158, s161, s163, s165) cover wrapped bounds, opposite row and IDs,
selected span warning and both log buttons. They do not establish a fresh
full-client comparison of the latest dock at every size. Plot keys track
selection across gaps (checks.txt s104, s156). The s166 fallback review
covers scripted unresolved and recovered cases. Setup passed 1087/1087
in s170 including 36 recall visits. CSV reconstruction including gaps has
separate unit evidence (s63). Export dialog stayed closed.

First gap is simultaneous status inspection. Only 2/12 table views show
both complete rows and none group by angle. Study now supplies opposite
IDs but limitsearchpanel.cpp traceComparison still omits opposite status.
Check a paired status display in Study before reconsidering table grouping.
Keep source order for keyboard navigation, prediction and CSV. Record the
layout difference for user review even if that display fits.

Solver evidence is separate. The s50 engine smoke in checks.txt recovered
no interval at 10 deg after convergence_missing and cold retry. It proves
gap retention in CSV. Neither that failure nor the scripted recovery proves
A4 discontinuity fallback or fewer probes on a matched smooth family.
This review makes no B3 queue or unattended release verdict.

### Session 173 (2026-12-22) Screen 05 paired status

Agent review passed this detail in 12/12 s172 fixture clients. Dark and
light at 1000x768, 1280x800 and 1440x900 each passed both selections.
At 30 deg the highlighted table row reads done. Study names Reverse row
12 (done) for Forward row 3 and Forward row 3 (done) for Reverse row 12.
Each disagreement line fits without wrapping. The marker switches between
f [12, 13] and r [16, 17]. Both opposite IDs and Lower log and Upper log
remain visible. The compact table clips the Span flags column after Status.
Study shows the selected forward flag and absolute change of 1.

Screen 05 remains partial. For user review, the table follows trace order
instead of grouping rows by angle as in the reference. Study lets the
reader compare statuses without scrolling to the other row. Both statuses
are done here, so these images cannot detect a swapped status source.
No solver or fallback conclusion follows from this fixture.

### Session 175 (2026-12-22) Screen 05 opposite status at a gap

Agent review passed this detail in all 12 saved 05-gap clients under
`build-gui/fit174/after/limit-search`. Study crops in `build-gui/fit175`
cover both selections in dark and light at 1000x768, 1280x800 and 1440x900.
At 60 deg the unequal statuses distinguish the two sources left ambiguous
in s173. Both status lines fit in every client.

- Forward (6/6) shows Gap (failed) and Other: Reverse row 10 (done).
  The visible JSON gives "Upper probe failed twice". No bounds or endpoint
  log buttons appear for the failed row.
- Reverse (6/6) shows dimensionless Bo bounds 18 and 19 with fixture-9-lo
  and fixture-9-hi, plus Other: Forward row 5 (failed). Both endpoint IDs
  are visible in JSON and both Lower log and Upper log buttons fit.

Screen 05 remains partial pending layout review. This synthetic fixture
shows no forward attempt references. It cannot verify Screen 06 failure
links, solver behavior or qualification.

### Session 176 - Screen 06 failure links (A5, partial)

Source audit only. The limit-search route was planned but not rerun.

- In gui/verify_limitsearch.cpp:957-1000 the s174 forward 60 deg row
  states "Upper probe failed twice" without any attempts. The plot check
  covers a broken forward segment and retained reverse continuity. The
  reason alone cannot identify either worker log.
- At lines 1694-1711 and 1802-1815 the history fixture copies a qualified
  row, including both run IDs and search/attempt references, then changes
  only its status to failed. Selecting it must clear the transcript and
  disable both endpoint buttons. Those references still describe the
  successful probes. The separate single-search retry checks exercise
  a different selection path.
- In gui/fluid/limitsearchpanel.cpp:1300-1317, 1331-1333 and 1389-1418
  Study retains the selected row JSON, but only a done row with bounds
  exposes endpoint controls. The handler also rejects failed rows.
  Neither fixture demonstrates accessible family failure links.

First missing check for Screen 06: recall a forward 60 deg gap without
bounds or endpoint IDs, with two distinct failed upper attempts backed
by saved probe records and different transcripts. Select each failure
and assert the matching run ID and verified text. Keep endpoint controls
disabled. Switch to the reference-free gap and require both failure
links and stale text to clear. Preserve reverse data. B3 warm blocking
and cold branch restart remain separate checks.

### Session 177 - Screen 06 failure selection (partial)

Study joins saved family references to failed attempts and probe records.
The recalled forward 60 degree fixture verifies both logs and clears them
on a gap without references. Reverse data retained. No visual verdict,
solver failure injection or B3 restart check.

### Session 178 - Screen 06 unresolved recall (partial)

Recalled a synthetic unresolved gap with one completed lower attempt and
two failed upper attempts. Verified stale text clears on hash mismatch,
the intact log reopens and reverse data survives. Compact visual review,
real failure injection and explicit B3 restart remain open.

### Relay A5 (2026-12-23) - Screens 05 and 06 event label (partial)

The plot names the recorded event between the angle range and the gap label.
Viewed 05-gap-forward-dark-1000 with the label; it is complete and clear of
the gap label. Synthetic rows. User sign-off of Screens 04-06 remains open.
