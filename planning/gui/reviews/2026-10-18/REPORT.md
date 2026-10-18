# Design and Explore / Evolve visual audit

Visual audit of the native Surface Evolver Qt desktop application, 18 October 2026. Scope: Design and Explore / Evolve, including Design sketching; Author workspace and its editors are excluded. No product fixes are implemented. Baseline: branch zero-vanes, commit 1443092d, initially clean worktree. 21 findings: 3 P1, 13 P2, 5 P3. P1 = high-impact misleading or obstructed core workflow; P2 = substantial usability/visual defect; P3 = polish or design improvement. Confirmed means observed in the captured app state; Recommendation means a design judgment, not a failed functional contract.

[Compact handoff](HANDOFF.md) | [Illustrated document](../../../../build-visual-audit-20261018/visual-audit.html) | [All captures](../../../../build-visual-audit-20261018/gallery.html)

## Method and limits

146 captured window states plus one startup-route capture, producing 245 PNG files including detail crops. Main pass: 62 states at QT_SCALE_FACTOR=1 (actual DPR 1.5), repeated at factor 2 (actual DPR 3); focused pass: 22 states at DPR 1.5. Main logical sizes: 1280x800, 1600x960, Design compact 1000x768. Dark and live Light themes. Real Windows platform and NVIDIA GeForce RTX 4080 SUPER hardware OpenGL 4.6.0, driver 610.88; no software/offscreen platform. A disposable capture driver replaces only verifyDesignLayout in a copy of the existing object archive; it links the current application objects and drives their production actions, handlers and panels. QWidget::grab captures include the real QOpenGLWidget and child overlays. Normal GUI executable and product source were not changed. Captures exclude OS window borders and the user's desktop. Forced-size review states are intentionally distinct from unmodified startup behavior.

This is a visual/workflow audit, not a numerical acceptance or release certification. The drop uses a shortened solve to populate a real report; no physical accuracy or convergence is inferred. A full seed sweep, active long-running progress/Stop review, all templates, arbitrary datafiles, keyboard/screen-reader audit, cold Light launch and monitor-transfer behavior were not covered. Existing startup route passes, but its captured window is taller than the requested default and its footer says Input needed (file_name) while the top chip says Engine ready; investigate with clean settings/on-desktop sizing before treating those as confirmed product defects. Several finding groups share layout causes; they are not independent numerical bugs.

## Finding index

| ID | Priority | Area | Evidence type | Finding |
| --- | --- | --- | --- | --- |
| [VA-01](#va-01) | P1 | Design | Confirmed | A new design inherits the previous design's Results and Study message |
| [VA-02](#va-02) | P1 | Design | Confirmed | Gas Properties squeezes the value column almost out of view |
| [VA-03](#va-03) | P1 | Design | Confirmed | Apply leaves the Design geometry out of frame until Fit |
| [VA-04](#va-04) | P2 | Shared | Confirmed | Design shows unqualified energy and residuals from a different applied model |
| [VA-05](#va-05) | P2 | Shared | Confirmed | Live Light theme leaves Design ribbon icons nearly invisible |
| [VA-06](#va-06) | P2 | Design | Confirmed | Selected timeline labels have poor contrast on yellow |
| [VA-07](#va-07) | P2 | Design | Confirmed | Results hides units and truncates values at the normal dock width |
| [VA-08](#va-08) | P2 | Design | Confirmed | Fluid setup overflows horizontally and hides core controls |
| [VA-09](#va-09) | P2 | Explore | Confirmed | Default dock splits leave task panels too short to operate |
| [VA-10](#va-10) | P2 | Explore | Confirmed | Explore forms clip explanations and state text horizontally |
| [VA-11](#va-11) | P2 | Design | Confirmed | Ribbon task tabs and the displayed task panel can disagree |
| [VA-12](#va-12) | P2 | Design | Confirmed | Derived constraints creates nested scrolling and clips the window bounds |
| [VA-13](#va-13) | P2 | Design | Confirmed | Sketch entry retains unrelated Properties and overlaps its guidance |
| [VA-14](#va-14) | P2 | Design | Confirmed | Browser facts clip and the overlay competes with geometry |
| [VA-15](#va-15) | P2 | Design | Recommendation | Disabled actions need visible, task-specific next steps |
| [VA-16](#va-16) | P3 | Design | Recommendation | Study gives every action the same visual weight |
| [VA-17](#va-17) | P3 | Design | Recommendation | Empty Design reserves a blank history strip but offers little starting guidance |
| [VA-18](#va-18) | P3 | Shared | Recommendation | User-facing labels mix friendly names and internal keys |
| [VA-19](#va-19) | P3 | Shared | Confirmed | Search action text runs directly into its shortcut hint |
| [VA-20](#va-20) | P3 | Shared | Recommendation | Task navigation and chrome use several competing visual styles |
| [VA-21](#va-21) | P2 | Design | Confirmed | Section tray covers the left end of the navigation HUD |

<a id="va-01"></a>

## VA-01 · P1 · A new design inherits the previous design's Results and Study message

Design; Confirmed.

**Observed:** After solving the sessile drop and updating its report, opening the zero-thickness vane template leaves Drop volume, Drop pressure and Plate / Drop rows visible in Results. Export CSV remains enabled, while Update report is disabled. Study still says Solve submitted through Program. The table does not identify the old design. The drop height display changes from about 0.9065 to 0.0009065 after the document switch. Source inspection explains the risk: buildFluidResults converts retained fluidResults using the current design.units. This audit does not claim a new physical calculation occurred; it establishes that historical numbers are presented under a different document and unit context.

**Why it matters:** A user can mistake or export an old report as the current tank's results. Stale solver warnings do not identify the cross-document mismatch.

**Reproduce:**

1. Create a sessile-drop template, save it, Apply, Solve, then Update report.
2. Open the zero-thickness vane-tank template without applying it.
3. Open Results and Study; compare the report rows and status with the new Browser feature names.

**Proposed direction:** Bind each report and Study status to the originating document ID/hash, generation and unit context. On document replacement, clear the active report or show an explicitly named historical report using its own units. Keep historical export available only with unmistakable provenance. Reset the Study lifecycle message to the new document's actual state.

**Acceptance:** Switch among two templates, an opened design and a new empty design after a report. No old report appears as current, no unit conversion uses the unrelated new document, and export names the report source. Preserve the active engine until Apply.

**Starting files:** `gui/fluid/resultspanel.cpp:18`, `gui/fluid/resultspanel.cpp:20`, `gui/fluid/designpanel.cpp:826`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** Compare Drop height up and Drop feature names before/after the document switch; inspect the retained Study message. Also reproduced at DPR 3.

- [scale1/D14-results-populated-detail.png](../../../../build-visual-audit-20261018/scale1/D14-results-populated-detail.png)
- [scale1/D18-vane-results-detail.png](../../../../build-visual-audit-20261018/scale1/D18-vane-results-detail.png)
- [scale1/D18-vane-study-detail.png](../../../../build-visual-audit-20261018/scale1/D18-vane-study-detail.png)

<a id="va-02"></a>

## VA-02 · P1 · Gas Properties squeezes the value column almost out of view

Design; Confirmed.

**Observed:** At 1280x800 logical pixels, selecting Gas in the vane template leaves Name, Kind, Extent, profile_index and Role/Fluid values at the far right behind the panel boundary. The long Target volume label reserves most of the form width. Extent wraps into a thin sliver. A horizontal scrollbar is required to read ordinary properties. Widening the panel to 550 logical pixels restores the fields, demonstrating a form-layout problem rather than missing values. At 1000x768 the same panel consumes roughly a third of the window and still clips.

**Why it matters:** The main editing surface is hard to read and edit at the supported desktop size; users lose the relationship between labels, expressions and values.

**Reproduce:**

1. Open the zero-thickness vane-tank template in Design at 1280x800.
2. Expand Properties and select Gas.
3. Compare the normal panel with a panel widened to 550 logical pixels.

**Proposed direction:** Use a responsive form with wrapping labels or stacked label/field rows below a width threshold. Give editable fields a usable minimum width without making the whole form horizontally scroll. Put optional units/help on a second line. Keep the starting-shape map usable independently of the form's longest label.

**Acceptance:** At 1280x800 and 1000x768, Name, Extent, expressions, Role and Fluid are readable without horizontal scrolling at DPR 1.5 and 3. Panel widening remains optional.

**Starting files:** `gui/fluid/designpanel.cpp:336`, `gui/fluid/designpanel.cpp:404`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** The field column begins near the normal panel's right edge. Compare the same content after widening.

- [focus/F06-gas-properties-detail.png](../../../../build-visual-audit-20261018/focus/F06-gas-properties-detail.png)
- [focus/F07-gas-properties-wide-detail.png](../../../../build-visual-audit-20261018/focus/F07-gas-properties-wide-detail.png)
- [scale1/D21-compact.png](../../../../build-visual-audit-20261018/scale1/D21-compact.png)

<a id="va-03"></a>

## VA-03 · P1 · Apply leaves the Design geometry out of frame until Fit

Design; Confirmed.

**Observed:** The drop and plate are visible immediately before Apply. After validation/loading finishes, the Browser still reports 4108 display triangles and the feature timeline is unchanged, but only the origin guides remain in the viewport. Fit restores the same design geometry. This reproduces in the main capture sequence and a separate focused sequence. The screenshots establish a framing/camera-state problem; the exact mutation site has not been isolated.

**Why it matters:** A successful Apply looks like the model vanished, undermining confidence in the operation and hiding the next interaction target.

**Reproduce:**

1. Open a sessile-drop template in Design and Fit it.
2. Save the design, then Apply and wait for completion.
3. Observe the empty-looking viewport, then click Fit.

**Proposed direction:** Trace Apply's document refresh, generated-scene update and camera handling. Preserve or intentionally reframe the local Design view across the engine reload. Add a real-window check for visible geometry before/after Apply; do not mask the issue by resetting the engine's view_matrix.

**Acceptance:** The design remains framed after Apply at both tested DPRs, with the local camera policy preserved. Switching back to Explore still shows the engine-owned view correctly.

**Starting files:** `gui/fluid/designpanel.cpp:860`, `gui/fluid/designpanel.cpp:977`, `gui/viewport.cpp:134`, `gui/viewport.cpp:453`, `gui/fluid/designworkspace.cpp:742`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** Compare the center viewport across all three images; the Browser triangle count stays nonzero.

- [focus/F02-before-apply.png](../../../../build-visual-audit-20261018/focus/F02-before-apply.png)
- [focus/F03-after-apply.png](../../../../build-visual-audit-20261018/focus/F03-after-apply.png)
- [focus/F04-after-fit.png](../../../../build-visual-audit-20261018/focus/F04-after-fit.png)

<a id="va-04"></a>

## VA-04 · P2 · Design shows unqualified energy and residuals from a different applied model

Shared; Confirmed.

**Observed:** An empty Untitled design with zero display triangles still shows Energy 5.11249..., a body-1 volume residual and cube element counts. A new vane template likewise shows the previously applied drop's energy and counts. The Browser says local camera, but the status chips do not say which model they describe. The values may be valid engine state; their visual ownership is ambiguous.

**Why it matters:** Users can read the footer as feedback about the design currently on screen, including believing a new template is already applied or solved.

**Reproduce:**

1. Load/evolve cube.fe in Explore, then switch to an empty Design.
2. Apply a drop, then open the vane template without applying it.
3. Read the footer against the Browser and current document title.

**Proposed direction:** Label the status group as Applied model, include a short model identity and show whether it matches the current design. Give the Design document its own lifecycle indicator such as Not applied / Changed since Apply. Preserve the engine as authority and do not recompute local energy.

**Acceptance:** For empty, changed, applied and unrelated designs, users can identify the owner of every energy/residual chip and whether the current document matches it.

**Starting files:** `gui/shell.cpp:222`, `gui/shell.cpp:434`, `gui/workflow.cpp:176`, `gui/fluid/designworkspace.cpp:742`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** Compare zero/current Browser geometry with the live engine values along the bottom edge.

- [scale1/D01-empty-dark.png](../../../../build-visual-audit-20261018/scale1/D01-empty-dark.png)
- [scale1/D15-vanes-overview.png](../../../../build-visual-audit-20261018/scale1/D15-vanes-overview.png)

<a id="va-05"></a>

## VA-05 · P2 · Live Light theme leaves Design ribbon icons nearly invisible

Shared; Confirmed.

**Observed:** Switching from Dark to Light updates backgrounds and ordinary text, but many Design ribbon icons stay pale, including Create primitives, Modify controls, document/save/undo controls and some Browser glyphs. In contrast, the viewport HUD icons and dock caption icons become dark. This is reproduced through the actual Preferences theme action, not only a direct palette change. The fixed dark Design canvas itself is an accepted design choice and is not the defect.

**Why it matters:** Enabled actions resemble disabled actions and lose discoverability. Theme behavior differs within the same window.

**Reproduce:**

1. Start in Dark, enter Design and open a template.
2. Use Preferences > Theme > Light.
3. Compare the Design ribbon, Browser, dock caption and viewport HUD.

**Proposed direction:** Ensure every theme-rasterized icon is registered and refreshed on a live scheme change, including direct QToolButton icons and collapsed ribbon/menu icons. Check enabled/disabled states separately.

**Acceptance:** After Dark -> Light -> Dark, enabled icons are legible on their backgrounds, disabled actions remain distinguishable, and icons agree across ribbon, Browser, menus and HUD. Test a cold Light launch separately.

**Starting files:** `gui/theme.cpp:39`, `gui/theme.cpp:70`, `gui/ribbon.cpp:32`, `gui/ribbon.cpp:80`, `gui/ribbon.cpp:124`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** Pale Create/Modify/document icons on a light ribbon versus dark HUD/dock icons.

- [focus/F10-light-production-switch.png](../../../../build-visual-audit-20261018/focus/F10-light-production-switch.png)
- [focus/F11-dark-production-switch.png](../../../../build-visual-audit-20261018/focus/F11-dark-production-switch.png)
- [scale1/D02-empty-light.png](../../../../build-visual-audit-20261018/scale1/D02-empty-light.png)

<a id="va-06"></a>

## VA-06 · P2 · Selected timeline labels have poor contrast on yellow

Design; Confirmed.

**Observed:** The selected Gas/Drop history item uses a bright yellow fill with very light text and a pale icon in Dark. Browser selection instead uses a subdued blue fill. Source inspection confirms the HistoryBar draws tokens.text over tokens.selection. The dark-theme nominal colors #e6e9ef over #ffd21a yield about 1.19:1 contrast, below a readable body-text target.

**Why it matters:** Selecting an item makes its name harder to read, and selection language differs between the timeline and Browser.

**Reproduce:**

1. Open a template in Dark Design.
2. Select Drop or Gas in the Browser.
3. Read the selected feature's matching history item.

**Proposed direction:** Provide an explicit selected foreground for the timeline, or use an accent treatment that preserves contrast. Harmonize selection semantics with the Browser while retaining a visible outline and non-color cue.

**Acceptance:** Selected item names meet at least 4.5:1 nominal text contrast in both themes, including error and suppressed combinations.

**Starting files:** `gui/fluid/historybar.cpp:111`, `gui/theme.cpp:16`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** Yellow Drop/Gas feature tiles at the bottom of the Design viewport.

- [scale1/D07-fluid-setup.png](../../../../build-visual-audit-20261018/scale1/D07-fluid-setup.png)
- [scale1/D21-compact.png](../../../../build-visual-audit-20261018/scale1/D21-compact.png)

<a id="va-07"></a>

## VA-07 · P2 · Results hides units and truncates values at the normal dock width

Design; Confirmed.

**Observed:** The populated report's Quantity column and full-precision Value column consume more than the panel width. Unit is completely off-screen, Value itself is clipped, and reading the report requires horizontal scrolling. Long Plate / Drop quantity names exacerbate the problem. The same report layout reproduces at DPR 3. This is independent of the cross-document ownership defect in VA-01.

**Why it matters:** A scientific value cannot be safely interpreted when its unit and significant digits are separated off-screen.

**Reproduce:**

1. Apply/solve a sessile drop and Update report.
2. Open Results at the normal roughly 330-logical-pixel dock width.
3. Try to read Quantity, Value and Unit together.

**Proposed direction:** Use a responsive report presentation: wrap quantity labels, reserve a visible unit column and provide compact display precision with an exact-value copy/tooltip/detail route. Preserve full engine values and CSV precision. A stacked quantity/value/unit card is another option for narrow widths.

**Acceptance:** Every row's quantity, readable value and unit are visible together at the default width; exact source decimals and exported precision remain intact.

**Starting files:** `gui/fluid/resultspanel.cpp:18`, `gui/fluid/results.cpp`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** The rightmost Unit header is absent; the Value column runs into its scrollbar.

- [scale1/D14-results-populated-detail.png](../../../../build-visual-audit-20261018/scale1/D14-results-populated-detail.png)
- [scale2/D18-vane-results-detail.png](../../../../build-visual-audit-20261018/scale2/D18-vane-results-detail.png)

<a id="va-08"></a>

## VA-08 · P2 · Fluid setup overflows horizontally and hides core controls

Design; Confirmed.

**Observed:** At the normal Design panel width, the units explanation is clipped at the right edge, the fluid table extends beyond the visible panel, and Add custom fluid is cut off. A horizontal scrollbar spans the bottom. Filling, units, material properties, gravity and explanatory text are mixed in one long form. The first screenshot and its bottom-of-panel companion show that vertical scrolling alone cannot expose complete rows.

**Why it matters:** The panel loses instructions and material controls even for a simple two-fluid template.

**Reproduce:**

1. Open the sessile-drop template at 1280x800 and select Drop.
2. Open Fluid setup and inspect the top and bottom of the form.
3. Try to read the units note and all material-library actions without horizontal scrolling.

**Proposed direction:** Wrap explanatory labels to the viewport, allow button rows to wrap/stack, and give the fluid table its own constrained viewport. Separate Units, Fill tank, Materials and Gravity with clear headings or collapsible sections. Do not expand the whole dock to the table's intrinsic width.

**Acceptance:** No form-level horizontal scroll is needed at the normal width; full help text and material actions are reachable. A table may scroll internally when necessary.

**Starting files:** `gui/fluid/designpanels.cpp:163`, `gui/fluid/designpanels.cpp:287`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** Clipped units sentence, table header and material buttons along the right edge.

- [scale1/D07-fluid-setup.png](../../../../build-visual-audit-20261018/scale1/D07-fluid-setup.png)
- [scale1/D07-fluid-setup-bottom-detail.png](../../../../build-visual-audit-20261018/scale1/D07-fluid-setup-bottom-detail.png)

<a id="va-09"></a>

## VA-09 · P2 · Default dock splits leave task panels too short to operate

Explore; Confirmed.

**Observed:** At 1280x800, the upper right task dock has only about 195 logical pixels of content because Selection occupies a separate lower dock and Console spans the bottom. Evolution initially shows only Published solver state; Mesh initially shows only counters. Their main operations require scrolling. Advanced Analysis similarly opens on introductory text and an empty quantities area. Even at 1600x960, Selection and the tab strip continue to split the right column.

**Why it matters:** Opening a task does not reveal the controls needed to perform it, despite substantial screen space being reserved for auxiliary panes.

**Reproduce:**

1. Load cube.fe in Explore and Window > Reset layout at 1280x800.
2. Open Evolution, Mesh and Analysis in turn.
3. Observe how much of each panel is visible before scrolling.

**Proposed direction:** Rebalance the default split or let a chosen task temporarily own the right column. Keep common task actions in a fixed or immediately visible area, with published diagnostics in a compact disclosure. Retain dock customization and Reset layout.

**Acceptance:** Run/convergence and whole-model mesh controls are visible on task entry at 1280x800, with Console usable and Selection still readily available.

**Starting files:** `gui/shell.cpp:216`, `gui/shell.cpp:486`, `gui/evolution.cpp:398`, `gui/mesh.cpp`, `gui/analysis.cpp`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** The task dock ends just below its initial summary, while Selection fills the lower right.

- [scale1/E01-explore-default-dark.png](../../../../build-visual-audit-20261018/scale1/E01-explore-default-dark.png)
- [scale1/E03-evolution-detail.png](../../../../build-visual-audit-20261018/scale1/E03-evolution-detail.png)
- [scale1/E04-mesh-detail.png](../../../../build-visual-audit-20261018/scale1/E04-mesh-detail.png)

<a id="va-10"></a>

## VA-10 · P2 · Explore forms clip explanations and state text horizontally

Explore; Confirmed.

**Observed:** Evolution, Analysis, Model, Display and Checkpoints show form-level horizontal scrollbars. Model's introductory paragraph is cut mid-word, Analysis loses part of its engine-authority explanation, and Evolution state reasons disappear beyond the right edge. At intermediate scroll positions, large operation lists mix buttons, published state and repeated Manual links. The problem is not confined to a single long file path.

**Why it matters:** Users cannot read constraints or availability reasons in the same view as their controls, and must navigate in two axes through dense forms.

**Reproduce:**

1. Open each listed Explore panel at the reset layout.
2. Read its initial explanation and scroll to the intermediate operation sections.
3. Observe the outer horizontal scrollbar and clipped rightmost text.

**Proposed direction:** Constrain form pages to the scroll viewport, wrap prose and state reasons, and use responsive rows for long controls. Consolidate repetitive help links into contextual help affordances. Preserve exact expressions in editable/detail views.

**Acceptance:** Plain-language prose and availability reasons fit without form-level horizontal scrolling at the reset width and both DPRs; long exact data remains accessible deliberately.

**Starting files:** `gui/evolution.cpp:172`, `gui/evolution.cpp:398`, `gui/model.cpp`, `gui/analysis.cpp:273`, `gui/display.cpp`, `gui/checkpoints.cpp`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** Sentences and availability reasons run under the right scrollbar.

- [scale1/E08-model-settings-detail.png](../../../../build-visual-audit-20261018/scale1/E08-model-settings-detail.png)
- [scale1/E05-analysis-detail.png](../../../../build-visual-audit-20261018/scale1/E05-analysis-detail.png)
- [focus/F01-evolution-50-detail.png](../../../../build-visual-audit-20261018/focus/F01-evolution-50-detail.png)

<a id="va-11"></a>

## VA-11 · P2 · Ribbon task tabs and the displayed task panel can disagree

Design; Confirmed.

**Observed:** Selecting FLUID, MESH, STUDY or RESULTS changes the ribbon's command groups but does not itself open or focus the corresponding dock. In the empty-design sequence, RESULTS is selected while Properties still shows Design name. In the vane sequence, STUDY/RESULTS ribbon tabs can remain over the Gas Properties panel. A user must discover another ribbon control to reveal the actual task content.

**Why it matters:** Two independent task selectors create an unclear active context and make apparently empty task pages look incomplete.

**Reproduce:**

1. Enter Design with Properties visible.
2. Click FLUID, MESH, STUDY and RESULTS across the ribbon.
3. Compare the selected ribbon tab with the right dock title/content.

**Proposed direction:** Choose and document a consistent mapping. Either focus the matching panel on task-tab entry, or make the ribbon explicitly a command category and provide a conspicuous Open panel action. Avoid two controls both appearing to define the same active task.

**Acceptance:** A user entering each task can find its settings/results immediately; the active task and content relationship is evident at compact and wide sizes.

**Starting files:** `gui/ribbon.cpp`, `gui/fluid/designpanels.cpp:44`, `gui/fluid/designworkspace.cpp`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** Selected RESULTS/STUDY at the top versus Properties on the right.

- [scale1/D03-empty-results.png](../../../../build-visual-audit-20261018/scale1/D03-empty-results.png)
- [scale1/D17-vane-tab-study.png](../../../../build-visual-audit-20261018/scale1/D17-vane-tab-study.png)

<a id="va-12"></a>

## VA-12 · P2 · Derived constraints creates nested scrolling and clips the window bounds

Design; Confirmed.

**Observed:** Vanes Properties contains an outer scroll area plus a separate scrollable Derived constraints form/table. Window bounds are cut off at the right edge, and the inner table has its own horizontal and vertical bars. The outer form continues with origin/axis fields. This is especially hard to navigate because the derived read-only summary sits among editable properties.

**Why it matters:** Users cannot inspect a complete derived window or expression at once and can easily scroll the wrong region.

**Reproduce:**

1. Open the vane template, select Vanes and leave Derived constraints expanded.
2. Read Window and the sector expressions at the normal Properties width.
3. Scroll between derived rows and origin/axis fields.

**Proposed direction:** Give the derived summary wrapped, full-width rows and an explicit expand/copy-details route. Prefer one vertical scroll owner; constrain only a genuinely tabular expression list. Label the section as derived/read-only.

**Acceptance:** Window radius/z bounds and one complete expression are readable without hunting through nested scroll regions, with an exact copy route.

**Starting files:** `gui/fluid/roleproperties.cpp`, `gui/fluid/designpanel.cpp`, `gui/fluid/seedmap.cpp`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** Outer scrollbar plus inner expression scrollbars; truncated z bound.

- [scale1/D16-vane-feature-1-detail.png](../../../../build-visual-audit-20261018/scale1/D16-vane-feature-1-detail.png)

<a id="va-13"></a>

## VA-13 · P2 · Sketch entry retains unrelated Properties and overlaps its guidance

Design; Confirmed.

**Observed:** After Gas is selected, entering an existing vane sketch adds the SKETCH ribbon and Sketch Palette, but Properties still shows Gas's origin/axis/role fields at the old scroll position. Browser/timeline selection also remains Gas. The large palette overlaps the bottom instruction strip, cutting the text, and the solid tank obscures much of the active sketch in the captured view. The palette does offer Look at sketch plane, which is a useful recovery control.

**Why it matters:** The active sketch, selected object and editable Properties appear to refer to different things. Key instructions are hidden behind the palette.

**Reproduce:**

1. Select Gas in the vane template and scroll Properties down.
2. Edit Sketch 1 through the production sketch entry path.
3. Compare the SKETCH ribbon, Properties, Browser/timeline selection and bottom guidance.

**Proposed direction:** Make sketch-edit context explicit, focus sketch-relevant Properties, and preserve a separate selection only if clearly labelled. Lay out hints and palette with collision avoidance. Consider framing/orienting the sketch or visibly offering a sketch-plane/isolation action on entry.

**Acceptance:** The active sketch is named consistently; unrelated Gas fields are not presented as its properties, and all guidance remains readable at 1280x800 with both overlay panels open.

**Starting files:** `gui/fluid/designworkspace.cpp:135`, `gui/fluid/sketchpalette.cpp`, `gui/viewport.cpp`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** SKETCH at top, Gas still selected, Gas fields on the right, and the hint strip disappearing behind the palette.

- [scale1/D20-sketch.png](../../../../build-visual-audit-20261018/scale1/D20-sketch.png)

<a id="va-14"></a>

## VA-14 · P2 · Browser facts clip and the overlay competes with geometry

Design; Confirmed.

**Observed:** The zero-vane overview clips the end of 16804 display triangles in the Browser chip. The same panel also shows a complete local-camera label, so the two facts have different fit behavior. At 1000x768, the expanded Browser overlays a substantial portion of the tank while Properties takes the right side. The overlay mechanism and its translucent backing are accepted architecture; the issues are content fit and the cramped composition.

**Why it matters:** A diagnostic count is incomplete and a model centered in the viewport can still lie underneath navigation UI.

**Reproduce:**

1. Open the vane template with Browser expanded.
2. Compare its triangle count with the wider sketch-edit capture.
3. Resize to 1000x768 with Properties expanded.

**Proposed direction:** Give the count a width/wrap policy that always preserves the full fact, or explicitly elide with a tooltip. Keep Browser collapse obvious; consider fitting geometry to unobscured space or a compact overlay mode at narrow sizes.

**Acceptance:** The complete count is available at both DPRs, and compact-window framing leaves the main interaction target clear of the Browser without abandoning the overlay design.

**Starting files:** `gui/fluid/browseroverlay.cpp:93`, `gui/fluid/browseroverlay.cpp:99`, `gui/viewport.cpp:453`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** End of the Browser count; tank extending underneath the left overlay at compact width.

- [scale1/D15-vanes-overview.png](../../../../build-visual-audit-20261018/scale1/D15-vanes-overview.png)
- [scale1/D21-compact.png](../../../../build-visual-audit-20261018/scale1/D21-compact.png)

<a id="va-15"></a>

## VA-15 · P2 · Disabled actions need visible, task-specific next steps

Design; Recommendation.

**Observed:** Results shows a blank wall selector followed by disabled Virtual work and Check stability; the report-update button can be disabled after a document switch. Study shows Run sweep disabled. Some reasons exist in tooltips, but the panel itself often retains an older status rather than stating the prerequisite. The empty Sweep plot has a helpful Run a sweep to collect samples message; other surfaces should offer comparable guidance.

**Why it matters:** Users see inactive controls without an obvious route to make them available, particularly during the Design -> Apply -> Results workflow.

**Reproduce:**

1. Open Results before Apply, and again after opening a new template over an old report.
2. Open Study and inspect the disabled Run sweep control.
3. Read only the visible panel text, without hovering.

**Proposed direction:** Add concise inline prerequisites such as Apply this design, Configure a sweep, or No movable walls. Hide empty selectors or show a named empty state. Derive availability from the existing capability/provenance checks.

**Acceptance:** Each disabled primary task action has a visible reason and useful next step; unknown capability remains distinct from unavailable.

**Starting files:** `gui/fluid/resultspanel.cpp:23`, `gui/fluid/designpanels.cpp:541`, `gui/fluid/sweeppanel.cpp:147`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** Blank wall combo and disabled controls versus the Sweep plot's useful empty-state text.

- [scale1/D18-vane-results-detail.png](../../../../build-visual-audit-20261018/scale1/D18-vane-results-detail.png)
- [scale1/D18-vane-study-detail.png](../../../../build-visual-audit-20261018/scale1/D18-vane-study-detail.png)
- [focus/F08-sweep-empty-detail.png](../../../../build-visual-audit-20261018/focus/F08-sweep-empty-detail.png)

<a id="va-16"></a>

## VA-16 · P3 · Study gives every action the same visual weight

Design; Recommendation.

**Observed:** Generate, Preview, Apply, Solve, Stop, Detach to element editor, Sweep and Run sweep form a vertical stack of nearly identical full-width buttons. The state message and convergence settings follow below. Setup, engine mutation, cancellation and an escape into another editor have no visual hierarchy. This duplicates a second command arrangement in the STUDY ribbon.

**Why it matters:** The intended sequence and current next action are hard to scan; uncommon operations consume the same attention as Apply/Solve.

**Reproduce:**

1. Open Study on a template and compare the button stack with the STUDY ribbon.

**Proposed direction:** Group Prepare (Generate/Preview), Run (Apply/Solve/Stop) and Advanced (Detach/Sweep), with one primary next action driven by actual state. Keep Stop easy to reach while running. Use consistent wording between ribbon and dock.

**Acceptance:** A first-time user can identify the next step and current applied/running state without reading eight equivalent buttons.

**Starting files:** `gui/fluid/designpanels.cpp:541`, `gui/actions.cpp:2590`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** Uniform button stack and the different horizontal ribbon arrangement.

- [scale1/D09-study-detail.png](../../../../build-visual-audit-20261018/scale1/D09-study-detail.png)
- [scale1/D03-empty-study.png](../../../../build-visual-audit-20261018/scale1/D03-empty-study.png)

<a id="va-17"></a>

## VA-17 · P3 · Empty Design reserves a blank history strip but offers little starting guidance

Design; Recommendation.

**Observed:** An empty design shows a dense grid, Browser categories, a Design name field and an empty full-width rounded history bar. The bar looks like a placeholder or incomplete control because it has no label. There is no prominent path to a template or first sketch in the center. Sketch new is visible in the ribbon, which is a useful existing entry point.

**Why it matters:** The first screen spends space on an unexplained empty region while the available starting workflows are visually understated.

**Reproduce:**

1. Start an empty Untitled Design and inspect the central canvas and bottom history area.

**Proposed direction:** Hide/collapse the empty strip or label it with a useful prompt. Add a small dismissible start affordance for New sketch, Create solid and New from template. Avoid making the scientific canvas into a permanent tutorial.

**Acceptance:** The empty view communicates a clear first action and does not resemble an unfinished layout; guidance disappears once content exists.

**Starting files:** `gui/fluid/historybar.cpp:20`, `gui/fluid/historybar.cpp:111`, `gui/fluid/designworkspace.cpp`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** Large blank rounded strip at the bottom of the viewport.

- [scale1/D01-empty-dark.png](../../../../build-visual-audit-20261018/scale1/D01-empty-dark.png)
- [startup/start.png](../../../../build-visual-audit-20261018/startup/start.png)

<a id="va-18"></a>

## VA-18 · P3 · User-facing labels mix friendly names and internal keys

Shared; Recommendation.

**Observed:** Design Properties exposes high_aspect, low_aspect, origin_x, axis_y and profile_index beside friendly labels such as Wall representation and Copy axis. Explore adds READY_MAIN, Generation / revision and numeric-format details near the top of Inspector. Exact identifiers are useful for advanced users, but they dominate routine editing and create inconsistent capitalization and terminology.

**Why it matters:** The UI looks assembled from subsystem data rather than one product vocabulary; users must translate internal labels during ordinary tasks.

**Reproduce:**

1. Compare Tank/Gas Properties, Create Box dialog and Explore Inspector.

**Proposed direction:** Use friendly display labels such as Top dome aspect, Origin X and Profile, with exact keys available in tooltips or an advanced details section. Keep engine diagnostics accessible and preserve expression/identifier fidelity.

**Acceptance:** Common fields use a consistent label/unit/capitalization scheme, while exact data remains discoverable and copyable.

**Starting files:** `gui/fluid/designpanel.cpp:336`, `gui/fluid/commanddialog.cpp`, `gui/inspector.cpp`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** Raw dimension/coordinate keys compared with the friendly Create Box labels.

- [scale1/D16-vane-feature-0-detail.png](../../../../build-visual-audit-20261018/scale1/D16-vane-feature-0-detail.png)
- [scale1/D04-create-box-detail.png](../../../../build-visual-audit-20261018/scale1/D04-create-box-detail.png)
- [scale1/E01-explore-default-dark.png](../../../../build-visual-audit-20261018/scale1/E01-explore-default-dark.png)

<a id="va-19"></a>

## VA-19 · P3 · Search action text runs directly into its shortcut hint

Shared; Confirmed.

**Observed:** The menu-bar corner reads Search actionsCtrl+Shift+A with no visible separation. The shortcut is a separate QLabel laid out inside a QPushButton that also draws its own centered text. This occurs in both themes and at both tested DPRs.

**Why it matters:** A global navigation affordance looks cramped and its label/shortcut become one string.

**Reproduce:**

1. Inspect the top-right Search actions control in either workspace.

**Proposed direction:** Use one layout-owned label and a separate shortcut hint with measured spacing, or put the shortcut solely in the tooltip. Avoid overlapping the button's own text with child content.

**Acceptance:** The label and shortcut remain visibly separate at compact/wide sizes and both DPRs, with an intact accessible name and Ctrl+Shift+A behavior.

**Starting files:** `gui/shell.cpp:158`, `gui/shell.cpp:164`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** Top-right corner: no gap between Search actions and Ctrl+Shift+A.

- [scale1/E01-explore-default-dark.png](../../../../build-visual-audit-20261018/scale1/E01-explore-default-dark.png)
- [focus/F10-light-production-switch.png](../../../../build-visual-audit-20261018/focus/F10-light-production-switch.png)

<a id="va-20"></a>

## VA-20 · P3 · Task navigation and chrome use several competing visual styles

Shared; Recommendation.

**Observed:** The workspace switch is a labelled dropdown in Explore but a document icon and DESIGN label in Design. Design tabs are flat text blocks with hard divider lines; task docks use icon tabs and overflow arrows; the viewport HUD is a rounded icon island; feature history uses bordered black/yellow tiles. The controls work as distinct surfaces, but selection, padding, title case and task naming are not visually coordinated. Explore's many dock tabs also overflow before all tasks can be seen.

**Why it matters:** Switching workspaces feels like changing applications, and users must learn multiple ways to identify the active task.

**Reproduce:**

1. Compare the reset Explore screen with Design, its task dock tabs, and a selected feature history item.

**Proposed direction:** Define a small shared chrome specification for active/hover/disabled states, spacing, icon sizes and task names. Keep the accepted Design ribbon and Explore toolbars; harmonize their presentation and make task overflow discoverable rather than replacing either architecture.

**Acceptance:** A short visual specification covers both workspaces and is demonstrated in paired screenshots. Do not introduce a broad restyle before fixing the higher-priority defects.

**Starting files:** `gui/theme.cpp`, `gui/ribbon.cpp`, `gui/docktitle.cpp`, `gui/viewporthud.cpp`, `gui/fluid/historybar.cpp`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** Compare workspace selector, active tabs, dock tabs, HUD and feature selection styles.

- [scale1/E01-explore-default-dark.png](../../../../build-visual-audit-20261018/scale1/E01-explore-default-dark.png)
- [scale1/D07-fluid-setup.png](../../../../build-visual-audit-20261018/scale1/D07-fluid-setup.png)

<a id="va-21"></a>

## VA-21 · P2 · Section tray covers the left end of the navigation HUD

Design; Confirmed.

**Observed:** Opening the local Design Section tray at 1280x800 places it in the lower left over the expanded bottom HUD. The tray covers the HUD's Home control and competes with Fit. Both overlays avoid the feature-history bar, but they do not avoid each other. The Section view-only label and Done control are clear and should be retained.

**Why it matters:** A display tool obscures the navigation controls that help inspect and recover the view while using it.

**Reproduce:**

1. Open the vane template in Design with the navigation HUD expanded at 1280x800.
2. Open the local Section tray.
3. Inspect the intersection of its lower-right edge with the left end of the HUD.

**Proposed direction:** Give Section, HUD, Browser, sketch guidance and palette a shared overlay placement policy. Reflow or offset the HUD when Section is open; preserve access to Fit, Home and Done.

**Acceptance:** Section and the expanded HUD do not overlap at 1000x768, 1280x800 and 1600x960 at both DPRs, with the history bar visible.

**Starting files:** `gui/fluid/sectionpanel.cpp`, `gui/viewporthud.cpp`, `gui/fluid/designworkspace.cpp`. Locations are navigation starting points, not proven root causes unless explicitly stated.

**Screenshot focus:** Lower-left Section tray lies on top of the first HUD controls.

- [scale1/D19-section.png](../../../../build-visual-audit-20261018/scale1/D19-section.png)

## Additional screen notes

- Create Box: the compact grouped dialog has a clear title and OK/Cancel; its friendly labels are a useful reference for Properties. Default preview was captured; destructive confirmation paths were not exercised.
- Mesh: the short Design panel is comparatively readable, with a clear Preview mesh action. Its blank optional Feature override has little explanation. Display-mesh preview was captured; meshing accuracy was not revalidated.
- Sweep: the configuration dialog exposes starting shapes with explicit sector/window summaries and explains the private engines. It requires scrolling to later settings. The empty plot gives a useful collection prompt. Populated 20-column tables and active sweep progress need a separate audit.
- Section: view-only wording and Done are clear; VA-21 captures the overlap defect.
- Explore Selection: element type, paging and counts are visible, but its permanent dock consumes space needed by other task panels (VA-09). No forged/stale-identity behavior was tested.
- Explore Files/Checkpoints/History: inspected as support panels only; no user files, checkpoints or saved workspace were overwritten. Long explanations overflow (VA-10). History has a largely blank state in the pre-command capture.
- Wide layout: extra width helps the viewport but leaves Model tree labels elided and many right-hand task tabs behind overflow arrows. A wider window does not fix per-form responsive behavior.
- Design Browser: local-camera wording, named features, visibility checkboxes and the seed-map legend are useful existing cues. Retain them while addressing VA-14.

## Validation receipt

All three capture processes exited 0; all 146 manifest save entries are true. Unmodified --verify-design-start exited 0 with RESULT PASS. stderr files were empty. Documentation/source-path/image checks and git diff --check are recorded in [checks](../../validation/visual-audit-20261018/checks.txt). No numerical regression, full route inventory, rebuild of normal product targets, installer test or package rebuild was required/performed for this documentation task.
