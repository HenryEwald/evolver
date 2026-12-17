# Approved visual gates · SE-FIT

[Implementation plan](../SE-FIT-PLAN.md) · [Compare a capture locally](compare.html) · [Gallery](review.html) · [Review booklet](Review.pdf) · [SHA-256 manifest](SHA256SUMS.txt)

The user approved all 13 designs on 17 December 2026. The PNGs are frozen design references captured from the approved HTML with Chrome 159.0.8154.107, Windows, device scale 1, 1440 × 948 viewport, cropped to the 1440 × 900 application area. Gallery navigation is outside the crop. These are design assets. Never treat them as previously passing Qt captures. No native behavior has been certified by this approval.

## How to compare

1. Pick each affected row below. Pin a deterministic fixture, selected record, generation, job state, window size, dock arrangement and camera. Record engine and GUI hashes, route, DPI, theme, Qt version, fixture digest and revisions. Capture transient states with a controlled test barrier or event signal. Avoid timing-dependent sleeps. Do not inject mock measurements into a production view to force a match.
2. Use the real Qt window, normal hardware renderer and clean route settings, off the user's desktop per [GUI instructions](../../../gui/AGENTS.md). At 100% scaling capture the **client area** at 1440 × 900 in dark and light. Exclude OS frame, cursor and unrelated popups. Preserve the unscaled PNG. Keep normal application chrome. The mockup footer's review ID and illustrative-data label, browser navigation and invented sample values are excluded from production requirements.
3. Open [compare.html](compare.html) locally. Choose the matching screen and theme, load the route PNG and use side-by-side, 1:1 and Wipe. The page checks image dimensions only. Confirm actual theme and selected state separately. Retain the original PNG and an annotated comparison or a written landmark-by-landmark record. A wrong size requires recapture for the canonical gate.
4. Compare at 1280 × 800 and 1000 × 768 logical pixels and exercise 150% Windows scaling for affected layouts. Use native ribbon folding, scrollable dock contents, elision with accessible full text and minimum widths. No screenshot stretching. Check keyboard traversal, accessible names, visible focus and ability to reach primary action, cancel, warning and selected evidence. Include long paths, negative values, a missing capability and an empty result.
5. Assert data, interaction and geometry in the real-window route. Compare controls with their approved **semantic** counterparts. Inspect chart and viewport overlays at a matched camera. Studio rendering is for visual review only. Any automated viewport pixel probe uses pinned Legacy presentation and interior samples at least 2 px from edges in a separate check. No whole-window pixel equality or averaged similarity score.

## Layout decision rule

At 1440 × 900 the reference client has a 165 px top area, 1046 px center, 394 px right dock, 32 px dock title, bottom dock tabs and a 28 px status bar. Use these as alignment targets. For each capture log actual top-of-content, dock boundary and status-bar boundary in logical pixels. **Proposed review triggers** are displacement over 12 px vertically or 20 px horizontally at canonical size. Investigate and explain any excess, including matching existing Qt chrome. Unexplained material drift blocks the gate. The native shell remains authoritative for unchanged chrome. Avoid hard-coded fixed sizes to chase the picture.

Pass requires matching workspace, action grouping, information order, relative prominence, plot semantics, warning state, primary action, selection, units and linked evidence. No overlapping controls, clipped essential text, inaccessible rows, ambiguous color-only status, hidden blocking reason or result/current-model confusion. Accept measured values, native font metrics, widget glyphs, mesh tessellation and live timestamps when they preserve meaning. Record material design changes for explicit review before updating any reference. A partial card can pass its implemented subset with named exclusions. The full screen remains pending until its remaining cards and both themes pass.

## Screen matrix

|Approved screen and files|State to capture|Required adjacent check|
|---|---|---|
|01 · Set up a crossing · A1 A2 B1 B2 [dark](approved/01-dark.png) / [light](approved/01-light.png)|Study → Limit search, one cold 30° case. Plane and gas selection in the viewport, range and width above geometric event, worker limits and Run below.|Change axis and plane, orbit without changing measurement. Reject nonfinite range and missing body. Disable Run with a reason. Verify Stop does not retry.|
|02 · Inspect a retry · A2 B1 B2 B5 [dark](approved/02-dark.png) / [light](approved/02-light.png)|Exit probe 03 once, accept its replacement, hold the next active stage. Show interval, both attempt rows, worker log and selected attempt details.|Select each attempt and open its own evidence. Inspect time budget, actual stage and Stop. Adaptive work has no invented percentage.|
|03 · Review a bracket · A1 A2 B2 [dark](approved/03-dark.png) / [light](approved/03-light.png)|Open a qualified two-sided interval. Show precise bounds, units, endpoint rows, all probes, attempts, logs, selected run and interpretation.|Select both endpoints and reload. Verify the original input and dump, no live mutation, separate energy, mesh and Hessian results. Edit design and check historical labeling.|
|04 · Set up a family · A3 A4 A5 [dark](approved/04-dark.png) / [light](approved/04-light.png)|Choose one geometry and 0–90° in 15° steps, both directions. Show prediction, jump thresholds, floor and limits.|Confirm 14 independent trace positions, two cold starts and validation of invalid floor and exhausted budget.|
|05 · Compare traces · A3 A4 A5 B3 [dark](approved/05-dark.png) / [light](approved/05-light.png)|Select 30° in a two-trace fixture with disagreement and a flagged span change. Match legend, distinct markers, table, bounds and evidence dock.|Switch direction and selected row. No averaging. Inspect flagged pair, fallback and CSV. Keyboard selection follows the plot.|
|06 · Investigate a gap · A3 A4 A5 B3 [dark](approved/06-dark.png) / [light](approved/06-light.png)|Fail the upper probe twice at 60° forward. Retain reverse data. Break the segment, label the gap and show failure links.|No interpolation or zero substitution. Warm descendants blocked, cold restart explicit. Any subsequent points show their distinct branch.|
|07 · Resume a queue · B3 B4 B5 [dark](approved/07-dark.png) / [light](approved/07-light.png)|Open ten cases after four completions with case 5 include changed. Hold 5–7. Show the hash mismatch, remaining budget and Resume 3 cases.|Resume 8–10 only. Verify four untouched results, disabled resume for insufficient budget and safe cancellation.|
|08 · Check mesh targets · C1–C5 [dark](approved/08-dark.png) / [light](approved/08-light.png)|Use converged energy, failed max edge and exhausted facet cap. Show actual versus requested values, distribution, cleanup and classification controls.|Verify incomplete outcome and skipped classification. Check alternate count rule, fixed bins, stale histogram and checkpoint restore.|
|09 · Configure a tank · D1 [dark](approved/09-dark.png) / [light](approved/09-light.png)|Preview spheroidal ends, cylinder, ring and interior gas seed. Show editable ratios, opening and clearance in Properties.|Try flat ends and intersect the seed. Failed Apply preserves document and Undo count. Valid Apply creates one entry.|
|10 · Inspect an STL cavity · D2 [dark](approved/10-dark.png) / [light](approved/10-light.png)|Preview a triangulated box, grouped planes, scale, inward normals, seed and potential. Select via table.|Check leak, inverted normals and recess errors. No dependence on broken viewport picking or mutation before confirmation.|
|11 · Set steady spin · D3 [dark](approved/11-dark.png) / [light](approved/11-light.png)|Show axis through origin, direction arrow, signed speed, units and separate tides setting in Fluid setup.|Reverse speed and move origin. Reject zero axis. Keep qualification warning until the physics review passes.|
|12 · Export a surface · E1 E2 [dark](approved/12-dark.png) / [light](approved/12-light.png)|Use retained open film and reflected copy with visible seam, both open loops, winding, counts, scale and precision.|Save disabled until acknowledgement. Verify single-copy E1 state first, then E2 reflection. Cancel, stale source and write failure preserve destination.|
|13 · Review a sequence · E3 E4 E5 [dark](approved/13-dark.png) / [light](approved/13-light.png)|Frame 2 selected, third missing, camera locked. Show playback, fixed curvature scale, centroid and unavailable mass center.|Step into gap, pause and reopen read-only. Check unsupported curvature, no implicit execution, no live edits or document writes.|

D4 reuses the family views. D5 and AVM have no approved production interface. Existing equivalent tools must demonstrate the same workflow before closing a Verify card. If a new surface becomes necessary, record the gap instead of claiming visual approval for it.

## Evidence format

Record one entry per state and theme under the card's compact validation folder. Keep actual captures, overlays, and logs in the untracked build output. Record a reproducible path and SHA-256 for each. Preserve first failures and link the follow-up. No automatic rebaseline.

```text
Card / screen / theme / subset / deferred controls
Commit / binary hashes / Qt / OS scaling / client size / renderer
Route / fixture hash / selection / stage / commands
Approved filename + digest / capture path + digest
Content top / dock x / status top / deltas / explanation
Layout / text and units / chart and viewport / keyboard / adjacent state
Compact sizes / 150% scaling / first failure / corrective evidence
Visual verdict / functional verdict / numerical verdict / reviewer / date
```

To check the approved files in PowerShell from the repository root, run

```powershell
$root = 'planning/gui/se-fit-mockups'
Get-Content "$root/SHA256SUMS.txt" | ForEach-Object {
    $digest, $file = $_ -split '  ', 2
    if ((Get-FileHash -LiteralPath (Join-Path $root $file) -Algorithm SHA256).Hash -ne $digest) {
        throw "Reference changed: $file"
    }
}
```
