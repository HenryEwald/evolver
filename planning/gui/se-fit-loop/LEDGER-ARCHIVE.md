# SE-FIT relay ledger archive

Closed items moved out of LEDGER.md.

## Sessions 35-45 (moved s54)
- 35: merged tree rebuilt; 5 sweep/limit routes PASS; bin/ evolver-engine,
  evolver, evolver-gui, evolver-gui-unit updated (cmp ok).
- 36: gui-unit PASS; fixture R PASS all lanes; screen 02 heading, interval
  graphic, labelled dock rows. bin/ evolver-mcp, evolver-gui updated (cmp ok).
  evolver-gui-unit in bin/ is the s35 build (gui-unit not rebuilt; no unit change).
- 37: dock Facts rows side by side (compactNumericRows); limit-search 45/45.
  Header Open folder / Copy as JSON; gui-unit PASS; dock focus during search.
  Timeline WIP reverted at wind-down (check "exit before verified restart"
  failed 51/52); patch kept untracked at build-gui/fit37/timeline-wip.patch. bin/ evolver-gui,
  evolver-gui-unit updated (cmp ok).
- 38: screen 02 worker event timeline + Show log; live rows carry
  retry_verified (retry 52/52, default 475/475, gui-unit PASS). bin/ evolver-gui,
  evolver-gui-unit updated (cmp ok). Dock per-probe attempt table, retention
  note, Open run beside Stop (retry 58/58, gui-unit PASS; default route not
  rerun). Open: wider Facts row pitch in the 02 capture. bin/ evolver-gui,
  evolver-gui-unit updated again (cmp ok).
- 39: default limit-search 475/475 on s38 HEAD; 02 capture-time pitch check
  (retry 60/60). 03 Facts port failed default route, shelved in
  build-gui/fit39/03-facts-wip.patch. bin/ evolver-gui updated (cmp ok).
- 40: 03 dock Facts groups landed; default limit-search 477/477, =finish
  55/55. bin/ evolver-gui updated (cmp ok).
- 41: retry 60/60 on s40 HEAD; landmark INFO logging; 03 one-line header with
  Open folder / Export CSV, default 485/485 DPR 1. bin/ evolver-gui updated (cmp ok).
  gui-unit PASS; bin/ evolver-gui-unit updated (cmp ok). Dock-summary hide shelved
  at wind-down: build-gui/fit41/dock-summary-wip.patch (unbuilt).
- 42: 03 dock hides outcome/event while centre report open (before 486/490,
  after 490/490 DPR 1). Dock groups in reference order (before 490/510, after
  510/510). bin/ evolver-gui updated (cmp ok). Agent verdicts 01-03 recorded
  (Partial; open gaps in se-fit-1a/screens.md). 03 lengths at tolerance
  precision (before 490/514, after 514/514); bin/ evolver-gui updated (cmp ok).
  gui-unit PASS on 6251cd6b; unit exe not relinked, bin/ copy already matches (cmp ok).
- 43: retry 60/60 on HEAD. 03 Search history line + success-tone callout
  (before 514/522, after 522/522 default; finish 57/57). bin/ evolver-gui updated (cmp ok).
- 44: 03 centre tabs Endpoints | All probes | Attempts | Worker log (before
  454/458, after 538/538; retry 60/60; finish 57/57); gui-unit PASS. bin/
  evolver-gui, evolver-gui-unit updated (cmp ok). Dock endpoint buttons hide
  with the centre report open (before 538/546, after 546/546); bin/ evolver-gui
  updated again (cmp ok).
- 45: 03 header holds Return to viewport and chooser (before 547/552,
  after 552/552). bin/ evolver-gui updated (cmp ok).
  Retry 60/60. Stopped-replacement branch reached via a saved stopped
  record from the =1 run (PASS 31/31; recipe in checks.txt). Finish 57/57.
  01 retry check box (before 22/23, after 60/60; default 552/552);
  gui-unit PASS. bin/ evolver-gui, evolver-gui-unit updated (cmp ok).

- 58: Screen 05 LimitFamilyTable model only, mcpLimitFamily 40/43 -> 43/43. Updated bin/evolver-gui-unit.exe (cmp passed). Panel and plot pending.
- 59: Screen 05 family table and selection, limit-search retry 82/83 -> 83/83. Updated bin/evolver-gui.exe (cmp passed). V14 and closeout baseline failures in se-fit-2/checks.txt.
- 60: Screen 05 selected JSON evidence, setup 53/57 -> 54/57 (FIX-185), retry 84/84. Updated bin/evolver-gui.exe (cmp passed). Closeout FIX-059 persists.
- 61: Screen 05 plot model, mcpLimitFamily 43/46 -> 46/46. Updated bin/evolver-gui-unit.exe (cmp passed). FIX-059 persists.
- 62: Screen 05 plot and keyboard. Setup 54/58 -> 55/58 (FIX-185). Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 63: A5 six-row CSV reconstruction, mcpLimitFamily 49/49. Updated bin/evolver-gui-unit.exe (cmp passed). Close FIX-059.
- 64: A5 file-backed reload, 22 positions in trace order. Setup 55/59 negative control, 56/59 correct (FIX-185). Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 65: Screen 05 plot follows table reset. Setup 56/60 -> 57/60 (FIX-185). mcpLimitFamily 49/49. Updated bin/evolver-gui.exe and bin/evolver-gui-unit.exe (cmp passed).
- 66: Screen 05 full clients, setup 60/72 -> 72/72 at 100% and 150%. Partial layout. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 67: Screen 05 centre comparison and viewport toggle. Setup 60/72 -> 73/73 both scales. Updated bin/evolver-gui.exe (cmp passed). V14 authoring still fails.
- 69: Screen 05 flagged span pair inspection. Setup 75/78 -> 78/78. Updated bin/evolver-gui.exe (cmp passed). V14 authoring and FIX-059 remain open.
- 70: Screen 05 fallback inspection. Setup 78/80 -> 80/80. Updated bin/evolver-gui.exe (cmp passed). V14 authoring and FIX-059 remain open.
- 71: Screen 05 family CSV preview and export. Setup 80/81 -> 81/81. Updated bin/evolver-gui.exe (cmp passed). V14 and FIX-059 persist.
- 46: 01 pinned Copy as JSON / Run search (before 552/556, after 556/556);
  02 axis bracket ends (before 556/557, after 557/557). gui-unit not rerun.
  bin/ evolver-gui updated (cmp ok).
- 47: gui-unit PASS on s46 HEAD (364 s); bin/ evolver-gui-unit updated (cmp ok). A3, A4, A5
  pure cores (stubs 75/86, 94/102, 111/114; real 114/114 portable). gui-unit not rebuilt with
  the cores. Retry 64/64 and finish 61/61 on the s46 gui build.

## Sessions 72-76 (moved s91)
- 72: Screen 05 CSV layout reviewed across 24 captures. Setup 81/81 twice. Partial, see se-fit-2/screens.md. No bin changes. Close FIX-059.
- 73: Screen 05 synthetic 60 degree gap. Setup negative 93/94 then 94/94. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 74: Screen 05 synthetic gap review, 24 clients. Native setup 94/94. Compact reason clips. No bin changes. Close FIX-059.
- 75: Screen 05 keyboard and accessible Reason. Setup 98/98 both scales. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 76: Compact Reason fits. Setup 102/102 both scales. bin/evolver-gui.exe updated (cmp passed). Close FIX-059.

- 77: Screen 05 selected angle gap label. Setup 126/126 both scales. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.

- 78: Screen 05 amber reverse trace and legend. Setup 126/130 -> 130/130 both scales. Updated bin/evolver-gui.exe (cmp passed). V14 and FIX-059 persist.

- 79: A4 saved 10 deg midpoint inside tolerance, cold qualified. See se-fit-2/checks.txt. No bin changes. Close FIX-059.

- 80: Default limit-search 650/650 in 502 s. No bin changes. Close rejected regression ID, then FIX-059.

- 81: Screen 05 legend and gap labels reviewed across 24 clients. Partial. No bin changes. Close FIX-059.

- 82: Screen 05 orientation ticks. Setup 118/154 -> 154/154 both scales. Updated bin/evolver-gui.exe (cmp passed). V14 and FIX-059 persist.
- 83: Screen 05 selected bounds and run IDs. Setup 154/157 -> 157/157 both scales. Updated bin/evolver-gui.exe (cmp passed). V14 and FIX-059 persist.
- 84: Screen 05 Study review partial across 48 clients. Compact capture scroll hides lower bound. No bin changes. Close FIX-059.
- 85: Screen 05 Study capture scroll. Setup 191/205 -> 205/205 both scales. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 86: Screen 05 flagged pair visible with bounds. Updated bin/evolver-gui.exe (cmp passed).
- 87: Screen 05 compact JSON keyboard traversal. Updated bin/evolver-gui.exe (cmp passed).
- 88: Screen 05 Ctrl+End/Home ignored. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 89: Screen 05 JSON external Tab stops both ways. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 90: Screen 05 compact fallback visible. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 91: Screen 05 forward fallback plot keys. Setup 271/271 both scales. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 92: Screen 05 reverse fallback keys. Setup 279/279 both scales. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 93: Screen 05 compact 90 deg turn passed both scales. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 94: Screen 05 gate audit partial. Historical family selection next. No bin changes.
- 95: A5 session history for cancelled families passed. Qualified IDs pending. Updated bin/evolver-gui.exe (cmp passed). FIX-185 and close FIX-059.
- 96: A5 qualified history fixtures passed. Setup 285/288 (FIX-185). Updated bin/evolver-gui.exe (cmp passed).
- 97: Screen 05 history visual slice passed 24 captures. Setup 298/298 both scales. Updated bin/evolver-gui.exe (cmp passed). Screen partial.
- 98: Screen 05 empty family cleared selection, bounds, JSON and CSV and hid table and plot in both themes. Setup 300/300. Screen partial. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 99: Screen 05 signed Bo history [-13,-12] and [-1,1] passed both themes and scales. Setup 312/312 each. Screen partial. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 100: Screen 05 long JSON paths passed at 1000 x 768 in both themes and scales. Setup 316/316 each. Screen partial. Updated bin/evolver-gui.exe (cmp passed).
- 101: Screen 05 history stayed readable with the shell engine pointer cleared at 1000 x 768 in both themes. Setup 320/320 at each scale. Screen partial. Updated bin/evolver-gui.exe (cmp passed).
- 102: Screen 05 combined forward 30 degree selection, flagged pair, forward gap, intact reverse and matching CSV passed both themes and scales. Setup 326/326 each. Screen partial. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 103: Screen 05 reverse 30 degree selection and nine Left keys back to forward passed on one recorded family. Setup 456/456 at each scale. Screen partial. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.
- 104: Screen 05 Right keys selected the failed forward and qualified reverse 60 degree rows with unchanged family and CSV. Setup 522/522 each scale. Screen partial. Updated bin/evolver-gui.exe (cmp passed). Close failed on existing FIX-059 status.
- 105: Screen 05 history returned from reverse 60 via the cancelled family to forward 0 with matching bounds, JSON and CSV. Setup 546/546 each scale. Screen partial. Updated bin/evolver-gui.exe (cmp passed). Close FIX-059.

- 106: Screen 05 forward 30 deg combined visual subset passed across 12 captures. Study and action layout remain partial. No bin changes.

- 48: rebuilt gui + gui-unit with s47 cores; FamilyRun core (portable 125/125, stub 116/125);
  withOrientation + familyOrientation suite. bin/ evolver-gui, evolver-gui-unit updated (cmp ok). MCP header WIP shelved at build-gui/fit48/family-mcp-header-wip.patch.

- 107: A5 IDs display only. See screens.md s107. No bin changes.
- 108: A5 endpoint logs. bin/evolver-gui.exe cmp OK. See checks s108.
- 109: FIX-186 endpoint tabs. bin/evolver-gui.exe cmp OK. See checks s109.
- 110: A5 long endpoint tails. bin/evolver-gui.exe cmp OK. See checks s110.
- 111: A5 prefix mismatch passed. bin/evolver-gui.exe cmp OK.

## Sessions 50-51 (moved s114)
- 50: limit_family_find registered (stub 18/19, real 25/25; mcpDrift 1021/1021; mcpLimitSearch 37/37).
  bin/ evolver-gui, evolver-mcp updated (cmp ok). Full gui-unit PASS (ctest 353 s); bin/ evolver-gui-unit
  updated (cmp ok). Real-engine smoke done: 0 deg [0.375,0.4375], 10 deg
  predicted -> fallback -> unresolved (convergence_missing), gap kept in CSV.
- 51: FIX-184 (plain-gradient stop certifies creeping tilted bubble; CG continuation evidence). A3 span
  wiring drafted, shelved unbuilt at build-gui/fit51/span-wiring-wip.patch. No builds; bin/ unchanged.

## Decisions (s36)
- Live interval endpoints derive side and run from the recorded attempt rows
  (matching bond decimal) instead of adding fields to the MCP progress bounds.
- Fixture R runs with build-tools/Scripts/python.exe -I (psutil installed there).

- 115: Screen 05 predicted source_case saved. 223 checks passed. bin/evolver-gui.exe, evolver-gui-unit.exe and evolver-mcp.exe cmp OK (MCP via build-mcp-gui). Close blocked by FIX-059.
- 116: Screen 05 prediction source angle in Study. Setup 567/567. bin/evolver-gui.exe cmp OK. V14 22 existing failures. Close FIX-059.
- 117: Compact prediction and fallback crops passed. Setup 571/571 twice. bin/evolver-gui.exe cmp OK. Close FIX-059.
- 118: Initial sides survived fallback (screens.md). No bin changes. Close FIX-059.
- 119: Initial prediction sides 8/8. bin/evolver-gui-unit.exe cmp OK. Close FIX-059.
- 120: Study initial sides. Setup 572/572. bin/evolver-gui.exe cmp OK. Close FIX-059.
- 121: Compact prediction sides reviewed. Setup 576/576 twice. bin/evolver-gui.exe cmp OK. Close FIX-059.
- 122: Compact fallback audit (screens.md). No bin changes.
- 123: Compact midpoint fallback reviewed. Setup 576/576 twice. bin/evolver-gui.exe cmp OK. Close FIX-059.
- 124: Compact client fallback reviewed. Setup 580/580 twice. bin/evolver-gui.exe cmp OK. Close FIX-059.
- 125: Wider fallback clients reviewed. Setup 608/608 twice. bin/evolver-gui.exe cmp OK. Close FIX-059.
- 126: Midpoint flag isolation. Setup 620/620 twice. bin/evolver-gui.exe cmp OK.
- 127: Both midpoint previews lack matching artifacts. Audit only. No bin changes.
- 128: Recorded midpoint previews. Setup 636/636 twice. bin/evolver-gui.exe cmp OK. Close FIX-059.
- 129: Compact CSV tails pass. FIX-188 reverse hidden. Setup 644/644. bin/evolver-gui.exe cmp OK. Close FIX-059.
- 130: FIX-188 verified, setup 646/648 to 648/648. bin/evolver-gui.exe cmp OK. Close FIX-059.
- 131: Wider CSV previews pass. Setup 704/704. bin/evolver-gui.exe cmp OK. Close FIX-059.
- 132: Gate 05 audit. Forward pair proven, reverse flag untested. No bin changes.
- 133: Reverse pair passed 6 captures. Setup 716/716. bin/evolver-gui.exe cmp OK. Close FIX-059.
- 113: Compact endpoint logs passed agent review (8 crops). No bin changes.
- 114: Prediction audit in screens.md. No bin changes.
- 134: FIX-189 reproduced 6/6. bin/evolver-gui.exe restored, cmp OK.
- 135: FIX-189 verified 722/722. bin/evolver-gui.exe cmp OK.
- 136: Reverse 30 visual audit, six clients. Screen 05 partial. No bin changes.
- 137: Reverse 150% matched s136. Setup 722/722. No bin changes.
- 49: MCP family job layer (parse, case request, driver, result; stub 9/18, real 18/18; mcpLimitSearch
  37/37) and real FamilyExecution (unregistered). bin/ evolver-gui-unit updated (cmp ok); evolver-gui not rebuilt.
- 52: A3 span wiring landed (fail-before: no compile; after mcpLimitFamily 34/34, mcpLimitSearch 37/37, mcpDrift 1021/1021).
  bin/ evolver-gui, evolver-gui-unit, evolver-mcp updated (cmp ok). Real-engine [0,10] CG span smoke started (build-gui/fit52/smoke.log).
- 53: screen 04 step a: previewLimitFamily + shared limitFamilyBudgetRefusal (stub 35/39 -> 39/39). bin/ evolver-gui,
  evolver-gui-unit, evolver-mcp updated (cmp ok).
  Step b1: family form + preview callout in limitsearchpanel (route =1 64/65 -> 70/70, default 563/563).
  Run family visible but disabled until LimitFamilyJob dispatch (decision: one panel with a Search combo,
  not a 6th sweep mode; Private engines shown read-only from the budget). bin/ evolver-gui, evolver-gui-unit updated (cmp ok).
- 138: Reverse 30 fallback breaks the flagged link. Test specified in se-fit-2/screens.md. No bin changes.
- 139: Reverse 30 history round trip, setup 776/776. bin/evolver-gui.exe updated (cmp OK).
- 140: Forward 30 history round trip, setup 830/830. bin/evolver-gui.exe updated (cmp OK).
- 141: Screen 05 selected comparison audit and test proposal in se-fit-2/screens.md. No bin changes.
- 142: Screen 05 pure selectedTracePair, 11/11. bin/evolver-gui-unit.exe updated (cmp OK). UI pending.
- 143: Study selected trace intervals and gap clearing. Setup 861/861. bin/evolver-gui.exe updated (cmp OK).
- 144: Screen 05 touching intervals and ambiguous reverse tested. Setup 866/866. bin/evolver-gui.exe updated (cmp OK).
- 145: Screen 05 Study comparison passed ten remaining crops (se-fit-2/screens.md). No bin changes.
- 146: Forward 30 canonical audit both themes. Plot context and grouping partial (screens.md). No bin changes.
- 147: Signed Bo midpoint plot key. Screen 05 partial. bin/evolver-gui.exe updated (cmp OK).
- 148: Screen 05 plot key passed six crops (se-fit-2/screens.md). No bin changes.
- 149: Screen 05 dashed Flagged span legend added. Partial. bin/evolver-gui.exe updated (cmp OK).
- 150: Flagged span passed compact 150% and wider 100% review in both themes. Screen 05 partial. No bin changes.
- 151: Screen 05 ring aligned across 12 crops. Vertical guide absent. Partial. No bin changes.
- 152: Screen 05 solid angle guide. Setup 927/927. bin/evolver-gui.exe updated (cmp OK).
- 153: Screen 05 guide and ring passed 24 plot views (se-fit-2/screens.md). Partial. No bin changes.
- 154: Screen 05 grouping audit. Both rows fully visible in 2/12 views. Partial. No bin changes.
- 155: Screen 05 compact audit recommends marking selection in Study. Partial. No bin changes.
- 156: Screen 05 Study selection marker. Setup 907/927 then 927/927. bin/evolver-gui.exe updated (cmp OK).
- 157: Screen 05 marker review passed 12 crops (se-fit-2/screens.md). Long bounds pending. No bin changes.
- 158: Compact precision passed 943/943 after fixture correction. bin/evolver-gui.exe cmp OK.
- 159: Screen 05 adjacent rows reviewed. Recommend opposite row number in Study. Partial. No bin changes.
- 160: Study opposite row. Setup 919/943 then 943/943. limitTracePair 11/11. bin/evolver-gui.exe and bin/evolver-gui-unit.exe cmp OK.
- 161: Screen 05 compact verdict and log buttons visible 8/8. Partial. No bin changes.
- 162: Study opposite run IDs. Setup 919/943 then 943/943. limitTracePair 11/11. bin/evolver-gui.exe and bin/evolver-gui-unit.exe cmp OK.

- 56: screen 04 gap (c) inline units implemented. Source checks 0/4 to 4/4. Real-window approval failed before launch. bin/ evolver-gui updated (cmp ok).
- 57: Screen 04 gap (c) verified, retry 81/82 before and 82/82 after. Six dock comparisons in se-fit-2/screens.md. Updated bin/evolver-gui.exe (cmp passed). Session close still flags FIX-059.
- 54: Run family dispatch + Stop (route =1 before 70+2 FAIL, after 74/74; default 567/567); degree-sign byte fixed.
  bin/ evolver-gui, evolver-gui-unit updated (cmp ok).
  Screen 04 captures (dark/light, 1440/1280/1000) + agent verdict Partial; route =1 80/80. bin/ evolver-gui updated again (cmp ok).
- 55: screen 04 gap (d) preview callout accent tone (route =1 before 80/81, after 81/81).
  bin/ evolver-gui updated (cmp ok).
- 163: Screen 05 opposite IDs, intervals and logs fit 4/4 compact captures. Partial. No bin changes.
- 165: Screen 05 compact flag review 4/4 (se-fit-2/screens.md). No bin changes.
- 164: Study span flag. Setup 928/943 then 943/943. limitTracePair 11/11. bin/evolver-gui.exe and bin/evolver-gui-unit.exe cmp OK.
- 166: Screen 05 fallback audit (screens.md). Study comparison recall pending. No bin changes.
- 167: Study recall 36/36, setup 979/979. bin/evolver-gui.exe cmp OK. Screen 05 partial.
- 168: CSV recall 36/36, setup 1015/1015. bin/evolver-gui.exe cmp OK. Screen 05 partial.
