# Motion and polish upgrade: implementation plan

Proposal, 3 December 2026. Not yet a decision. When it is accepted, it becomes
**D-251**. The interactive mockup is
[motion-design.html](motion-design.html). Open it locally, and use its review bar
to switch Full, Reduced and Off motion, ¼-speed slow motion and the theme. Its
Motion log names the token behind each animation as it fires.

## Goal

Make the desktop GUI feel immediate and continuous. A user should always be able
to see where something went, what changed and whether the engine is working.
This should look the same in Evolve, Editor and Design, without slowing any
input and without weakening the rule that the engine is the only numerical
authority (D-003, `gui/AGENTS.md`).

## Non-goals

- Interpolating geometry between snapshots, or animating published numbers
  (count-ups, rolling digits, eased plots). A snapshot replaces the scene in one
  frame. A value changes to the engine's exact text and then flashes.
- Delaying a command so that an animation can finish. Dispatch is always
  synchronous with the input.
- Changing protocol v1, the capability map, `ActionSpec` or the History record.
  This work is presentation only.
- Adding a third-party animation library, QML or Qt Quick. Qt Widgets'
  `QVariantAnimation`/`QPropertyAnimation` and painting are enough.

## Principles

1. **One vocabulary.** There are five durations, two curves, one travel
   distance and one exit factor (table below). Everything goes through
   `Motion::`. Never write a literal millisecond count at a call site.
2. **Movement for place, fade for change.** An indicator slides to show where
   the selection went. A panel, page or row fades to show that its content
   changed. A size change animates only when the user caused it.
3. **Interruptible.** Each animation is retargetable from its current value.
   A second click while a panel is opening starts the next transition from
   wherever the first one is, with no queueing. `Motion::` keeps at most one
   animation per (object, channel).
4. **Honest.** Progress is determinate only when the engine says how far it
   has got (iterations requested and done from the solver block). Otherwise it
   is the indeterminate busy line. Delay-to-show is 300 ms and minimum-visible
   is 400 ms, so fast commands never flicker.
5. **Respect the platform.** On Windows, the "Show animations in Windows"
   setting (`SPI_GETCLIENTAREAANIMATION`) selects Reduced by default. A new
   Preferences > Appearance setting, *Interface motion: Full / Reduced / Off*,
   overrides it. Reduced turns every slide and resize into a fade of at most
   120 ms and stops loops (the busy sweep becomes a static line). Off is
   instant.
6. **Deterministic gates.** Verification routes force Off (`--verify-*` sets
   `Motion::setMode(Off)` before building the shell), so no existing pixel or
   timing assertion changes. One new route exercises Full mode.

## Tokens

| Token | Value | Used for |
| --- | --- | --- |
| `Motion::Fast` | 120 ms | Hover and press fills, focus ring, console line fade-in, dialog fade |
| `Motion::Standard` | 200 ms | Selection indicators, panel/page/command-row crossfade, chips, banners, state-chip colour, theme switch |
| `Motion::Emphasis` | 280 ms | User-driven size changes: panel host width, drawer height, notice and History tile entry |
| `Motion::Camera` | 250 ms | Existing `NavigationController` tween, which keeps its value but reads it from `Motion::` |
| `Motion::Flash` | 700 ms | Changed-value highlight decay (accent at 34% to 0) |
| `Motion::Out` | easeOutCubic | Appearing. This is already `Navigation::easeOut` |
| `Motion::InOut` | easeInOutCubic | Moving between two places |
| exit factor | ×0.7 | Leaving runs faster than arriving |
| `Motion::Slide` | 8 logical px | The only travel distance. It is 0 in Reduced |

`Motion::duration(token)` applies the mode. It returns 0 for Off, and in
Reduced it returns `min(token, Fast)` for fades and 0 for movement. A
developer-only environment variable, `EVOLVER_MOTION_SCALE`, multiplies all
durations (4 = slow-motion review).

## Architecture

New files `gui/motion.h` and `gui/motion.cpp` go in the GUI target. Pure logic
(mode resolution, durations, the curves and retarget maths) is also listed on
`evolver-gui-unit`.

```cpp
namespace Motion {
enum class Mode { Full, Reduced, Off };
enum Token { Fast, Standard, Emphasis, Camera, Flash };
Mode mode(); void setMode(Mode); Mode platformDefault();
int duration(Token, bool movement = false);   // applies mode and scale
QEasingCurve out(); QEasingCurve inOut();
// One live animation per (target, channel), retargeted from its current value.
QVariantAnimation *animate(QObject *target, const char *channel, QVariant from, QVariant to,
                           Token, QEasingCurve, std::function<void(const QVariant &)> apply);
void flash(QWidget *row);                       // paints the decay via FlashOverlay
void crossfade(QWidget *container, std::function<void()> swap);   // grab, swap, fade the grab out
}
class SelectionIndicator : public QWidget;      // pill / edge / underline that tracks a checked button
class NoticeHost : public QWidget;              // bottom-right notices over the viewport
class BusyLine : public QWidget;                // 2 px line under the workspace bar
```

**Crossfade technique.** Grab the outgoing content with `QWidget::grab()`. This
includes the `QOpenGLWidget` viewport, because Qt 6 composes it. Put the grab in
a child overlay `QLabel` and perform the real swap immediately. Then fade the
overlay with a `QGraphicsOpacityEffect` on the overlay only. Live widgets never
get an opacity effect, because that would force offscreen rendering of GL
content and break the viewport. The incoming content is fully interactive from
the first frame.

**Hover and press fills.** Today these are style-sheet `:hover` rules, which
cannot transition. Phase 4 moves the tool-button, rail-row and drawer-selector
fills into a `MotionStyle : QProxyStyle` over Fusion. The proxy keeps a
per-widget hover alpha that animates on `Enter`/`Leave`. The style-sheet
selectors keep border, padding, focus and checked state. This is the riskiest
step, so it is last, and it is gated by the control ledger and the Legacy pixel
probes, where it must be pixel-identical in Off.

## Surfaces

| # | Surface (file) | Change | Technique |
| --- | --- | --- | --- |
| S1 | Workspace bar (`workspacebar.cpp`, `shellworkspace.cpp`) | A pill slides between Evolve, Editor and Design (Standard, InOut). The central area crossfades (Standard, Out). | `SelectionIndicator` under the buttons, and `Motion::crossfade` around the `workspaceMode` swap |
| S2 | Busy line (`workspacebar.cpp`) | A 2 px accent sweep under the bar while the engine is busy, from any origin: button, console, program, Apply. The state text reads Running/Idle | `BusyLine` driven by the engine's busy/idle transitions, with a 300 ms delay and a 400 ms minimum |
| S3 | Evolve rail and panel host (`workspacechrome.cpp`) | The accent edge travels between rows. The panel content crossfades with the 8 px slide, the incoming panel starting at 35% of the outgoing fade. Collapse and expand animate the host width (Emphasis, InOut). The window still keeps its size (chrome-spec rule) | `SelectionIndicator` (vertical); the per-frame width uses `QMainWindow::resizeDocks` on the active dock |
| S4 | Drawer (Console, History) | The top line slides. The drawer height animates on collapse and open. The panes crossfade | as S3, horizontal |
| S5 | Design task tabs (`ribbon.cpp`) | The underline moves and stretches to the tab's measured width and turns `finish` on SKETCH. The command row crossfades, with exit ×0.7. Wrapping onto two lines snaps (no animation) | Indicator child of `QTabBar#designRibbonTabs`. The style-sheet underline is removed once the indicator draws it |
| S6 | Evolution panel (`evolution.cpp`) | Energy, scale and iteration rows flash on change. `SolverPlot` draws a head dot with a one-shot ring pulse when a sample arrives | `Motion::flash`; the ring is painted by `SolverPlot` itself with a `QVariantAnimation` |
| S7 | Evolve run control (`workflow.cpp`) | While a counted `g n` runs, the button reads *Stop (k/n)* with a determinate fill from the published solver iteration counts. Without counts, it shows only the busy line | Painted fill; no timer-based guess |
| S8 | Notices (`shell.cpp`, plus the 20 `statusBar()->showMessage` sites) | A shared `NoticeHost` at the bottom right of the viewport, with good, info, warning and error kinds and at most 3 stacked. Info and good auto-dismiss after 4 s, hover pauses them, and a life bar shows the time left. Warnings and errors stay. Every notice also goes to `Announce::say` and stays in the status bar's history menu. Error notices never cover the HUD | Child widget over the viewport; its slide is Emphasis, Out |
| S9 | Command error banner | It grows in from 0 height under the workspace bar, never over the viewport, with *Edit in Console* and *Dismiss* | Animated `maximumHeight` |
| S10 | History tiles | A new tile enters with the slide and a fade. An error tile's dot pulses once | Painted by the tile delegate from a per-row start time |
| S11 | Console (`console/`) | New lines fade in (Fast). When the reader has scrolled back (the 2026-12-03 fix), a *↓ n new lines* pill appears. Clicking it smooth-scrolls to the end | Overlay pill; a `QScrollBar` value animation (Standard) |
| S12 | Camera (`navigationcontroller.cpp`) | The tween is unchanged, but its duration comes from `Motion::Camera` and Off/Reduced make it instant. `presentation.animate` stays the per-view switch, and both must be on. The *Camera preview, not committed* chip slides up | Existing timer; chip uses the S8 technique |
| S13 | Dialogs and forms (`actionform.cpp`, `connectdialog.cpp`, `consentdialog.cpp`) | A window-opacity fade (Fast). Invalid fields show an error border, a 3 px ring and a message under the field, with no shake. Focus returns to the invoker on close | `setWindowOpacity` animation; the ring is a style-sheet property `invalid="true"` |
| S14 | Explicit reads (Inspector, element queries) | Skeleton rows appear only if the read is still pending after 150 ms. The fields then fade in with a 30 ms stagger | Placeholder widget; Fast |
| S15 | Document state chips (Design strip, Editor tab row) | The border and text colours fade between states (Standard) | Animated palette property on the chip |
| S16 | Theme switch (`theme.cpp`) | A whole-window crossfade (Standard) when the scheme changes live | `Motion::crossfade` on the main window |

## Quality-of-life additions

These go with the motion work because they share its widgets:

1. *↓ n new lines* in the Console (S11). Also, Ctrl+End always jumps to the
   end.
2. Notices replace transient status-bar text. They carry an action (Show in
   History, Open file, Undo where the document has Undo) instead of only text.
3. A notice history menu on the status bar lists the last 20 notices, so
   nothing that auto-dismissed is lost.
4. Hover-intent tooltips: 500 ms for the first one, then 0 ms while moving
   across neighbouring controls for 1 s (`QStyleHints`/an event filter on the
   ribbon and HUD).
5. Double-clicking a splitter or dock separator restores its default size.
6. Each workspace remembers its last rail panel and drawer pane across
   switches and restarts (`QSettings`), so returning to a workspace shows what
   the user left there.
7. Pixel-scrolling (`ScrollPerPixel`) and a kinetic wheel step for lists,
   History and Console, except in Off mode.
8. A Preferences > Appearance *Interface motion* control with a live preview
   swatch.

## Phases

Each phase is independently reviewable. It lands with its unit tests, the
`--verify-motion` route extended to cover it, and an unchanged control ledger.

1. **Foundation.** `motion.h/.cpp`, the Preferences setting, the platform
   default, `EVOLVER_MOTION_SCALE`, verification forcing Off, and unit tests
   for mode resolution, duration tables, retargeting from mid-flight, and
   Off ⇒ the final value in the same event-loop turn. `NavigationController`
   reads `Motion::Camera`.
2. **Indicators and crossfades.** S1, S3, S4, S5 and S16, plus
   `SelectionIndicator` and `Motion::crossfade`.
3. **Feedback.** S2, S6, S7, S8 (migrating every `showMessage` call site),
   S9, S10, S11, S12's chip, S14 and S15, plus QoL 1–3 and 6.
4. **Fine polish.** `MotionStyle` hover/press fills, S13, and QoL 4, 5, 7
   and 8.
5. **Close-out.** Docs (`gui/user-guide.html` Appearance, `chrome-spec.md`
   motion column), D-251 in DECISIONS, STATUS, the coverage rows for the new
   Preferences control, and evidence under `validation/motion/`.

## Verification

- **Unit (`evolver-gui-unit`).** `tests/test_motion.cpp` covers the curves at
  0, 0.5 and 1, the duration table for each mode, the scale factor, the
  platform default mapping, retarget continuity (no jump in the reported
  value), and a single animation per channel.
- **New route `--verify-motion DIR`** (`verify_motion.cpp`, registered in
  `main.cpp`, `CMakeLists.txt` and `regression-routes.txt`). It runs in Full
  mode against the real engine:
  - Every transition reaches its final state within its duration + 100 ms.
  - Clicking twice mid-transition ends on the second target.
  - Input dispatch latency is unchanged: the History record time is within
    one event-loop turn of the click while an animation runs.
  - The busy line is hidden for a sub-300 ms command and visible for a long
    `g`.
  - Notices dismiss, pause on hover, and are announced (`Announce::recent()`).
  - The viewport's GL content inside a crossfade overlay matches a direct grab
    (no blank frame).
  - Off mode produces identical final widget geometry to Full mode.
  - It runs at 100% and `QT_SCALE_FACTOR=2`.
- **Regression.** The full `regressions.ps1` matrix runs with Off forced and
  must match baseline. The control ledger runs with no control lost, and Legacy
  pixel probes are unchanged.
- **Frame budget.** In Full mode on a 1366×768 at 150% window, a transition
  must not drop the viewport below 50 fps during a running `g 100` on
  `fe/cube.fe` after `r; r; r`. Measure with a frame counter in the route and
  record the result.
- **Builds.** Copy the GUI, unit and engine executables to `bin/` and verify
  them with `cmp`, as CLAUDE.md requires.

## Risks

| Risk | Mitigation |
| --- | --- |
| Opacity effects on GL widgets break rendering | Only grabbed overlays get `QGraphicsOpacityEffect`; live content never does |
| Per-frame `resizeDocks` jitters the layout | Fall back to animating the dock's `maximumWidth` with a fixed viewport-side splitter, then snap to the real size at the end |
| Animations hide timing bugs in gates | Gates run Off. Only `--verify-motion` runs Full, and it asserts final states, not intermediate frames |
| Style-sheet and proxy-style precedence (Phase 4) | Remove only the specific `:hover` background rules the proxy replaces. The ledger and pixel probes gate it |
| CPU on low-end machines | Every animation stops when its widget is hidden or the window is minimised. The busy sweep repaints only its 2 px strip |
| Over-animation | Count: one indicator, one content change and at most one size change per user action. Anything else is a flash or nothing |
