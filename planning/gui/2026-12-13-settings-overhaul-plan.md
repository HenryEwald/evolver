# Settings overhaul plan (D-275)

Status: D-275 recorded 2026-12-14. Tasks 1-34 done on branch settings-overhaul;
final validation in validation/settings-final.md. Proposed 2026-12-13 (the
console overhaul plan holds a proposed D-274).

The GUI's settings are spread over the Edit, View and Window menus, the
Console and Editor settings menus, the Appearance, Automation and Startup
options dialogs, the Evolution and Display panels, the viewport HUD and
fifteen source files. Each one reads and writes `QSettings` in its own way.
Nothing lists them, nothing says which ones differ from the default, and only
one setting (interface motion) shows what it does before you choose it. This
plan adds one settings registry and one Settings window. Every existing page
keeps its controls, but those controls bind to the same registry, so a change
made on a page shows in the Settings window at once and the reverse. Each
setting gets an icon, a plain description and, where a picture helps, a live
preview. Phase 7 adds tools that other programs do well: profiles, a change
history with undo, hover preview, settings in action search, "copy engine
settings as commands", a restart queue and deep links.

## Findings that drive the plan

Read from the code on 2026-12-13.

| # | Finding | Where |
|---|---|---|
| F1 | Preferences is an Edit submenu with five unrelated items: two submenus of radio actions (Number display, Start in), a Theme submenu, and two dialogs (Automation, Appearance) with different layouts. | `gui/shell.cpp:1431-1495` |
| F2 | About 35 keys are written from 15 files in three styles: `appSettings()`, the default `QSettings()` constructor (`startup/workspace` in `gui/shell.cpp:1460`, `ide/layout`, `ide/minimap`, `ide/recent` and bookmarks in `gui/ide/editorworkspace.cpp:240,466,621,1680`), and an explicit constructor in `gui/main.cpp:355`. No list of keys and no table of defaults exists. | `gui/appsettings.h` |
| F3 | The viewport presentation (style, lighting, six flags, shrink) has two editors: the Display panel group "Local presentation - this window only" and the viewport HUD. The Display panel copies the viewport's values back on every `frameSwapped`. | `gui/display.cpp:124-158`, `gui/viewporthud.cpp` |
| F4 | Viewport presentation, mouse preset (Evolver / Fusion 360 / ANSYS) and "Animate view changes" are not saved. They reset on every start. | `gui/shell.cpp:1344` (View > Mouse preset), `gui/display.cpp:124` |
| F5 | `tutorials/reduceMotion` is read by the tutorial coach but nothing writes it. It duplicates `appearance/motion`. | `gui/tutorial/coach.cpp:35` |
| F6 | Engine settings live in at least four places: the Evolution panel (Solver options, Scale, Gravity, Topology settings, Numeric settings, Flow models; `gui/evolution.cpp:153-434`), the Display panel (engine display, clipping, periodic copies, colours; `gui/display.cpp:161-421`), the Startup options dialog (`gui/startup.cpp:224-292`) and the Evolve and View menus built from the action registry. Nothing shows which engine settings changed since the model loaded. | as listed |
| F7 | The Editor keeps its own Settings menu on the activity bar (Minimap, Split view, Math view). FIX-014 records the ribbon Settings button as always disabled. | `gui/ide/editorworkspace.cpp:1901-1910`, fix ledger FIX-014 |
| F8 | Action search (Ctrl+Shift+A) finds operations but no preferences. | `gui/actionshell.cpp:495` |
| F9 | No setting can be reset to its default, and none shows that it was changed. | — |
| F10 | Only the Appearance dialog has a preview (`MotionSwatch`). The style icons `style-shaded.svg`, `style-wireframe.svg` and others exist but appear only on the HUD. | `gui/appearancedialog.cpp:21`, `gui/resources/icons/evolver/` |
| F11 | The Gemini key for AI help is stored as plain text in `console/geminiKey`. Any export or profile feature must never copy it. | `gui/console/aihelp.cpp:18-25` |
| F12 | The UI sweep fails 18 "Preferences > Theme > Light" cases (fix ledger, line 228). Check before the Theme menu moves. | `planning/gui/fix-ledger.md:228` |

## Goals

1. One place lists every setting, with search, categories, a Modified filter and reset.
2. Every page keeps its own controls. A page control and the Settings window row for the same setting always show the same value, without polling.
3. Every setting shows what it affects before it changes: an icon, one sentence, a scope badge and, where it helps, a preview picture.
4. Engine settings stay engine-owned. The Settings window shows the published value and sends the same command the page control sends, through `Shell::dispatch`.
5. Settings that the user expects to persist (view style, mouse preset) persist. Verification and test runs never read or write the user's store.
6. Borrowed tools that save real effort: profiles, history with undo, hover preview, settings in action search, engine settings as a command script, a restart queue, deep links.

## Non-goals

- No change to protocol v1 and no new engine state field. The engine adapter reads what the engine already publishes.
- No second input path. Engine settings are commands sent through `Shell::dispatch`.
- No cloud sync of settings.
- No change to the Automation consent rules. MR7/MR8 mandatory gates stay mandatory and the Automation dialog stays the only editor of project folders.
- No new numerical defaults. The plan never changes what the engine does on load.

## Design

### Four scopes

Each setting has exactly one scope. The scope decides where the value lives, who owns it and which badge the row shows.

| Scope | Lives in | Owner | Badge (icon, text) | Example |
|---|---|---|---|---|
| Application | `appSettings()` | GUI | `monitor` "All windows" | Theme, number display, mouse preset |
| Window | memory, optionally a remembered default in `appSettings()` | GUI | `app-window` "This window" | HUD collapsed, current viewport style |
| Engine | engine published state | engine | `cpu` "Engine · this model" | conjugate gradient, gravity, `show_edges` |
| Engine startup | `appSettings()` under `startup/` | GUI, applied at engine start | `power` "Restart engine" | `-q`, thread count, command file |

Automation settings are Application scope with an extra `shield` badge "Consent". Their rows are read-only summaries with an "Edit…" button that opens the existing Automation dialog.

### Registry

One table, `gui/settings/settingsregistry.cpp`, describes every setting: key, scope, category, type, default, title, one-sentence summary, search keywords, icon, preview kind, the pages that also show it, and the manual anchor. Engine settings name the action registry row (`ActionSpec::id`) that changes them and the published state path that reports them. The table is data; behaviour lives in the store and the engine adapter.

### Store and bindings

`SettingsStore` (singleton on `Shell`) reads and writes Application and Window settings, applies defaults, migrates old keys, keeps a change history and emits `changed(key)`. `SettingBinding::bind(widget, key)` connects an existing `QCheckBox`, `QComboBox`, `QSpinBox`, `QDoubleSpinBox`, checkable `QAction` or `QActionGroup` to the store in both directions. Pages keep their widgets and object names; only the wiring changes.

`EngineSettings` adapts engine rows. It reads `engine->stateValues`, prepares the change with `Actions::prepare` and sends it with `Shell::dispatch`. It never stores an engine value in `QSettings`. "Modified" for an engine row means "different from the value published right after the model loaded", because the engine has no separate default table the GUI can trust.

### Settings window

```
┌ Settings ────────────────────────────────────────────────────────────────────┐
│ [⌕ Search settings…                        ] [● Modified 7] [⚙ Engine] [⟳ 1] │
├──────────────────────┬───────────────────────────────────────────────────────┤
│ ◐ Appearance       3 │ Appearance                                [Reset page]│
│ # Numbers            │                                                       │
│ ▣ Workspaces         │ ┃ ◐ Theme                           ◉ All windows     │
│ ✥ Viewport         2 │ ┃   Colours of panels, text and the viewport frame.   │
│ ⌨ Console            │ ┃   ┌─────┐ ┌─────┐ ┌─────┐                           │
│ ✎ Editor             │ ┃   │▓▒░  │ │▓▓▓  │ │░░░  │   System  Dark  Light     │
│ ? Tutorials          │ ┃   └─────┘ └─────┘ └─────┘                    [↺]    │
│ ⬡ Design             │                                                       │
│ 🛡 Automation         │   ≈ Interface motion                 ◉ All windows    │
│ ─ Engine · cube.fe ─ │     How panels and popups move.                       │
│ ⚡ Solver           2 │     (Full) Reduced  Off      [ ▭→▭ preview ]          │
│ ◇ Topology           │                                                       │
│ ∑ Numerics           │   Also on: Edit › Preferences › Appearance  ↗         │
│ ◎ Display (engine)   │                                                       │
│ ⏻ Engine startup   1 │                                                       │
├──────────────────────┴───────────────────────────────────────────────────────┤
│ Profile: Default ▾   History ⟲   Export…  Import…        Stored in: registry │
└──────────────────────────────────────────────────────────────────────────────┘
```

A thick accent bar at a row's left edge marks a modified row (as VS Code does). `[↺]` resets one row. The number after a category counts its modified rows. `[⟳ 1]` counts changes waiting for an engine restart.

### Settings on each page

Every dock with registry settings gets a gear button in its `DockTitle`. It opens a popover with that page's rows (the same `SettingRow` widget as the window) and a link "All settings ›" that opens the Settings window at that category.

```
┌ Display ───────────────────────────── [⚙] [⇱] [×] ┐
│                         ┌ Display settings ──────────────┐
│                         │ ✥ Visual style   ▣ ▢ ◫ ◩ ▥     │
│                         │ ☀ Lighting       Studio ▾      │
│                         │ ▦ Ground grid    [on]          │
│                         │ Remember for new windows [on]  │
│                         │              All settings ›    │
│                         └────────────────────────────────┘
```

Right-clicking any bound control adds "Show in Settings" and "Reset to default" to its context menu.

### Visual indicators

| Kind | What it draws | Used by |
|---|---|---|
| `Icon` | One Lucide or Evolver icon per setting, tinted by theme | every row |
| `ThemeSwatch` | Three mini windows (title bar, panel, viewport) in each scheme's tokens | Theme |
| `MotionSwatch` | Existing pill that slides, fades or jumps | Interface motion |
| `NumberSample` | `4.214738291` formatted at the candidate digits, next to the current | Number display |
| `ImageChoice` | Segmented buttons that show the existing `style-*.svg` icons | Visual style |
| `MouseMap` | A three-button mouse with orbit, pan and zoom labels for the candidate preset | Mouse preset |
| `SolverSketch` | Small schematic drawn from tokens, see Task 21 | solver toggles |
| `CommandChip` | Monospace chip with the exact command the row sends | every engine row |
| `HoverPreview` | Applies a Window or Application visual setting while the pointer rests on a choice, reverts on leave | Theme, style, lighting, flags |

### Borrowed tools

| Tool | Borrowed from | Task |
|---|---|---|
| Settings search with highlighted matches, `@modified` and `@engine` filters | VS Code | 16 |
| Category counts and "Reset page" | JetBrains IDEs | 15 |
| Hover preview of a visual choice | Office ribbon galleries | 22 |
| Gear on a page that opens that page's settings, "Show in Settings" | macOS System Settings, VS Code | 23-24 |
| Settings in the command palette, toggled in place | VS Code, Blender F3 search | 25 |
| Named profiles with a diff before apply, export and import | VS Code profiles, Blender preferences | 26 |
| Change history with undo and source (you, profile, agent) | Figma version history | 27 |
| "Copy engine settings as commands" | MATLAB "Generate code" | 28 |
| Restart queue with one button | JetBrains "Restart to apply" | 29 |
| `evolver-settings:` deep links from help, tutorials and the agent | macOS settings URLs | 30 |

## Interaction table

Implementers follow this table literally. Each row is checked by the `settings` route.

| Trigger | Result |
|---|---|
| Ctrl+, anywhere in the main window | Settings window opens (or raises) at the last category; search field has focus. |
| Edit › Preferences › Settings… | Same as Ctrl+,. The old Preferences submenus stay and are generated from the registry. |
| Type in search | Rows filter as you type (no Enter). Matched words are highlighted. Categories with no match hide. The first match is selected. Empty result shows "No settings match. Search actions instead ›". |
| `@modified`, `@engine`, `@restart` in search | Filter to modified rows, engine rows, rows waiting for restart. Can combine with words. |
| Down/Up in search | Move between visible rows. Enter focuses the row's control. Esc clears search; second Esc closes. |
| Change a row's control | Value applies at once. No OK button. Page control for the same key updates in the same event-loop turn. History gets one entry. |
| Engine row change while engine busy or at a prompt | Control reverts. Row shows "Engine busy: not sent" with the reason from `Actions::availability`. Nothing is sent. |
| Engine row change that equals the published value | Nothing sent. Row shows the existing "No change" note. |
| Engine row with no model loaded | Engine categories show one panel: "Load a model to see its engine settings" with Open… |
| `[↺]` on a row | Value returns to default (Application, Window) or to the load-time value (Engine). One history entry. |
| Reset page | Confirmation lists the rows that will change; Undo is offered for 10 s after. |
| Hover a choice that has `HoverPreview` | After 300 ms of rest the setting previews. Leaving the choice reverts. Click keeps it. Esc reverts. Off when motion is Off. |
| Gear in a dock title | Popover with that page's rows; Esc or click-away closes; "All settings ›" opens the window at that category. |
| Right-click a bound control | Menu adds "Show in Settings" (window opens, row flashes) and "Reset to default". |
| "Also on: …" link in a row | Switches workspace if needed, raises the dock, flashes the control (tutorial highlight overlay). |
| Ctrl+Z / Ctrl+Shift+Z inside the Settings window | Undo / redo the last settings change, including engine changes (an engine undo sends the reverse command). |
| Profile ▾ › a profile | Diff dialog lists every change; Apply applies all as one history entry. |

## Global Constraints

These apply to every task. The task-brief script prepends this section.

- Read `gui/AGENTS.md` and `gui/ARCHITECTURE.md` before editing anything in `gui/`.
- Every engine command leaves through `Shell::dispatch`. Never call `Engine::submit` from new code. Never add a second parser or input path. Engine values are never stored in `QSettings`, except the Engine startup scope, which the Startup options dialog already stores.
- New settings code goes in `gui/settings/`. Every `QSettings` access in new or touched code uses `appSettings()` (`gui/appsettings.h`). Never call the default `QSettings()` constructor.
- Verification and test runs never read or write the user's store: when `viewport->property("verification").toBool()` is true, `SettingsStore` serves defaults and keeps writes in memory. Test mode already redirects `appSettings()` to its profile (D-266); keep that.
- The Gemini key (`console/geminiKey`) is a secret. It is never shown unmasked, exported, copied into a profile, written to history or sent to the agent.
- Colours come from `Theme::tokens(Theme::current())` only. No literal colours. New text-on-background pairs reach 4.5:1 (`Theme::contrast`), with a unit check.
- Icons come from `Theme::icon` / `Theme::themed` and the existing `gui/resources/icons/lucide` and `gui/resources/icons/evolver` folders. New Lucide icons are copied from the Lucide release already vendored (same ISC licence file) and added to the resource file.
- Motion uses `gui/motion.h` helpers and honours `Motion::duration` returning 0. Never write a literal millisecond count except the 300 ms hover dwell, which is a delay, not an animation.
- Object names given in a task are exact. Verify routes and `gui/assist/uiinventory.cpp` find widgets by them. Existing object names on pages must not change.
- Code style: match the file. Qt 6.8, C++17. `gui/settings/*` uses the compact style of `gui/console/*` (no spaces around `=` or after `if`, four-space indent).
- New `.cpp` files go in `gui/CMakeLists.txt` near the console line (`gui/CMakeLists.txt:601`). Pure logic also goes into `evolver-gui-unit` with a `tests/test_settings*.cpp` suite.
- Per task: build `evolver-gui` and `evolver-gui-unit`, run `evolver-gui-unit settings` (and any suite the task names), and run only the routes the task names. Run GUI routes off-desktop, for example `Start-Process bin\evolver-gui.exe -ArgumentList '--verify-settings',$dir,'-qwindowgeometry','1400x900+-4000+-4000'`. Never use an offscreen or headless Qt platform.
- Copy each rebuilt executable into `bin/` and check it with `cmp` (root `CLAUDE.md`).
- Record any broken control you meet in `planning/gui/fix-ledger.md`.
- Commit per task: `settings: Task N <title>`.

Tiers: **A** transcribe (code given), **B** integrate (clear spec, judgment on placement), **C** judgment (needs high effort or Opus).

## Phase overview

| Phase | Theme | Tasks | Gate |
|---|---|---|---|
| 0 | Baseline | 1-2 | Baseline captures; one `QSettings` style |
| 1 | Registry and store | 3-7 | Unit suites only |
| 2 | Page bindings | 8-11 | `settings` route sync checks; existing routes for touched pages |
| 3 | Engine adapter | 12-13 | Engine rows round trip on `cube.fe` |
| 4 | Settings window | 14-18 | Screenshot review, light and dark |
| 5 | Visual indicators | 19-22 | Screenshot review of every preview |
| 6 | In-page access | 23-25 | Interaction table walk-through |
| 7 | Borrowed tools | 26-30 | Screenshot review; profile and history checks |
| 8 | Finish | 31-34 | Full regression batch, numerics, package once |

Stop for the user's screenshot approval at the end of Phases 4, 5 and 7. Run the full regression batch only in Phase 8.

---

## Phase 0: Baseline

### Task 1: Baseline captures and settings census

Tier: B

Read: `gui/shell.cpp:1420-1500`, `gui/display.cpp:120-160`, `gui/evolution.cpp:150-440`, `gui/startup.cpp:210-300`, `gui/ide/editorworkspace.cpp:1895-1915`, `planning/gui/fix-ledger.md:200-240`.

1. Run `--verify-visual-styles` and `--verify-startup` off-desktop on the current `bin/` build. Save full-window captures of: Edit › Preferences open, the Appearance dialog, the Automation dialog, the Display panel, the Evolution panel, the Startup options dialog and the Editor Settings menu, in light and dark. Put them in `planning/gui/validation/settings-baseline/` with a `README.md` that names each file.
2. Write `planning/gui/validation/settings-baseline/census.csv` with columns `key,scope,file,line,reader,writer,default,widget_object_name`. One row per `QSettings` key from F2 and per engine setting control in F6. Get keys with `rg -n 'setValue|value\(' gui --glob '!third_party/**'`.
3. Re-run the UI sweep cases named in F12 alone. If they still fail, add or update the fix-ledger entry with the exact output line. Do not fix them here.

Commit: `settings: Task 1 baseline captures and census`.

### Task 2: One `QSettings` style

Tier: B

Read: `gui/appsettings.h`, `gui/shell.cpp:1455-1475`, `gui/ide/editorworkspace.cpp:150-170,235-245,460-470,615-625,1675-1685`, `gui/main.cpp:350-360`, `gui/testwritepolicy.h`.

Replace every default `QSettings()` constructor and the explicit constructor in `gui/main.cpp:355` with `appSettings()`. Keys and values stay the same. Run `--verify-test-mode` and confirm the registry diff around a test-mode run is still empty (the D-266 check). Add `rg -n 'QSettings\(\)' gui --glob '!third_party/**'` to the task's notes; it must print nothing.

Route: `test-mode`, `ide-editor`, `design-start`.

Commit: `settings: Task 2 route every settings access through appSettings`.

## Phase 1: Registry and store

### Task 3: Setting specification and registry table

Tier: A

Create `gui/settings/settingspec.h`:

```cpp
#pragma once
// D-275: one row per user-visible setting. The table is data; SettingsStore
// and EngineSettings give it behaviour.
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QList>

namespace Settings {

enum class Scope { Application, Window, Engine, EngineStartup };
enum class Type { Bool, Choice, Int, Real, Text, Secret, Path, Action };
enum class Preview { None, ThemeSwatch, MotionSwatch, NumberSample, ImageChoice, MouseMap, SolverSketch };

struct Choice {
    QString value,label,icon;   // icon: optional Theme icon name for ImageChoice
};

struct Spec {
    QString key;                // appSettings key, or "engine/<state path>" for Engine rows
    Scope scope=Scope::Application;
    QString category;           // id from categories()
    Type type=Type::Bool;
    QVariant defaultValue;
    QString title,summary,keywords,icon;
    QList<Choice> choices;      // Choice
    double minimum=0,maximum=0,step=1;
    Preview preview=Preview::None;
    bool hoverPreview=false;
    QStringList pages;          // "Evolve › Display", "Edit › Preferences"; shown as "Also on"
    QStringList controls;       // object names of the page controls bound to this key
    QString manualFile,manualAnchor;
    QString actionId;           // Engine: the ActionSpec that changes it
    QString statePath;          // Engine: dotted path inside engine stateValues
    bool exportable=true;       // false for secrets and machine-local paths
    QStringList legacyKeys;     // read once, migrated, then removed
};

struct Category {
    QString id,title,icon;
    bool engine=false;          // listed under the "Engine · <model>" divider
};

const QList<Category> &categories();
const QList<Spec> &all();
const Spec *find(const QString &key);
QList<const Spec *> inCategory(const QString &category);
QList<const Spec *> onPage(const QString &page);
QString scopeBadge(Scope);      // "All windows", "This window", "Engine · this model", "Restart engine"
QString scopeIcon(Scope);       // "monitor", "app-window", "cpu", "power"

} // namespace Settings
```

Create `gui/settings/settingsregistry.cpp` with `categories()` in this order: `appearance` (Appearance, `palette`), `numbers` (Numbers, `hash`), `workspaces` (Workspaces, `layout-panel-left`), `viewport` (Viewport and navigation, `move-3d`), `console` (Console, `terminal`), `editor` (Editor, `file-code`), `tutorials` (Tutorials and help, `graduation-cap`), `design` (Design, `ev-sketch`), `automation` (Automation and agent, `shield`), then engine categories `solver` (Solver, `ev-solve`), `topology` (Topology, `ev-mesh`), `numerics` (Numerics, `sigma`), `engineDisplay` (Display (engine), `eye`), `startup` (Engine startup, `power`).

Fill `all()` from the Appendix catalogue. Each row's `title`, `summary` and `keywords` are copied from the appendix exactly. Engine rows copy `actionId` and the summary from the matching `ActionSpec` in `gui/actions.cpp`.

Unit suite `tests/test_settingsregistry.cpp` (`UNIT_SUITE(settingsRegistry)`):
- every key is unique; every category id exists; every Choice row has at least two choices and a default among them;
- every Engine row's `actionId` resolves through `Actions::find`;
- every Application key in `census.csv` from Task 1 has a row, except data keys (`ide/recent`, bookmarks, `tutorials/progress`, `layout/*`, `workspace/evolve/drawer`, `workspace/evolve/panel`), which the test lists explicitly;
- `console/geminiKey` has `type==Type::Secret` and `exportable==false`.

Commit: `settings: Task 3 settings registry`.

### Task 4: SettingsStore

Tier: B

Create `gui/settings/settingsstore.h/.cpp`: a `QObject` with

```cpp
QVariant value(const QString &key) const;      // stored value, or the default
void setValue(const QString &key,const QVariant &v,const QString &source="you");
bool isModified(const QString &key) const;
void reset(const QString &key,const QString &source="you");
void setVerification(bool on);                 // defaults only; writes kept in memory
signals: void changed(const QString &key,const QVariant &value);
```

Rules:
- Application keys read and write `appSettings()`. Window keys are held in memory; a Window row with a `remember` partner key (Task 10) also writes that key.
- `setValue` validates against the spec (choice in list, number in range, type) and refuses invalid values with no write and no signal.
- Writing the default removes the stored key, so "modified" means "has a stored value".
- Migration on construction: for each `legacyKeys` entry present in the store, copy it to the new key when the new key is absent, then remove the legacy key. `tutorials/reduceMotion=true` migrates to `appearance/motion=reduced` only if `appearance/motion` is absent.
- `changed` is emitted synchronously after the write.

Unit suite `tests/test_settingsstore.cpp` with an INI file in a `QTemporaryDir` (pattern: `tests/test_automationpreferences.cpp`): default read, round trip, refusal of bad values, reset removes the key, migration, verification mode writes nothing to disk, secret never appears in `QSettings::allKeys()` under any other key.

Commit: `settings: Task 4 settings store`.

### Task 5: Change history

Tier: B

Add to `SettingsStore` a bounded history (200 entries) of `{time, key, before, after, source}` where `source` is `you`, `page`, `profile:<name>`, `agent` or `reset`. Secret keys record `•••` for both values. Provide `undo()`, `redo()`, `canUndo()`, `canRedo()`, `history()` and `beginGroup(label)` / `endGroup()` so a profile apply or Reset page is one entry. History is in memory only; it does not survive restart. Engine entries are added by Task 13.

Unit checks in `test_settingsstore.cpp`: group undo restores every key; undo after reset restores the stored value; redo after a new change is cleared.

Commit: `settings: Task 5 settings history`.

### Task 6: Profile file format

Tier: A

Create `gui/settings/settingsprofile.h/.cpp`. A profile is JSON:

```json
{ "format": "evolver-settings", "version": 1, "name": "Projector",
  "values": { "theme": "light", "display/significantDigits": 6 } }
```

Functions: `QJsonObject exportProfile(const SettingsStore &, const QString &name, bool modifiedOnly)`, `bool readProfile(const QByteArray &, Profile *, QString *error)`, `QList<ProfileChange> diff(const SettingsStore &, const Profile &)`. Export skips `exportable==false` rows and Engine rows. Import ignores unknown keys and reports them by name in the diff as "not recognised, skipped". A value that fails validation is reported as "invalid, skipped".

Unit suite `tests/test_settingsprofile.cpp`: export never contains `console/geminiKey`; round trip; unknown and invalid entries are reported and skipped; diff lists exactly the keys that differ.

Commit: `settings: Task 6 profile format`.

### Task 7: Settings search

Tier: B

Create `gui/settings/settingssearch.h/.cpp`: `QList<Match> search(const QString &query, const SettingsStore &, const QJsonObject &engineState)` where `Match{const Spec *spec; int score; QList<QPair<int,int>> titleSpans, summarySpans;}`.

- Split the query on spaces. Tokens `@modified`, `@engine`, `@restart` filter; others are words.
- Every word must match (case-insensitive prefix of a word) in title, summary, keywords, category title or choice labels. Score: title prefix 100, title word 60, keyword 40, choice label 30, summary 20, category 10; sum over words.
- Synonym table in the file, for example `colour/color`, `dark/theme`, `digits/precision`, `zoom/scale`, `orbit/rotate/mouse`.
- Ties break by registry order.

Unit suite `tests/test_settingssearch.cpp`: "dark" finds Theme first; "color" finds rows written "colour"; `@modified` alone lists only modified rows; spans point at the matched text.

Commit: `settings: Task 7 settings search`.

## Phase 2: Page bindings

### Task 8: SettingBinding

Tier: B

Create `gui/settings/settingbinding.h/.cpp` with `void bind(QObject *control, const QString &key, SettingsStore &)`. Supported controls: `QCheckBox`, `QComboBox` (by item data, falling back to index of `choices`), `QSpinBox`, `QDoubleSpinBox`, checkable `QAction`, `QActionGroup` (each action's `data()` is the choice value), `QLineEdit` (Text and Path). The binding sets the control from the store with a `QSignalBlocker`, writes on the control's user signal with source `page`, and listens to `changed`. It sets the dynamic property `settingKey` on the control (Tasks 24 and 30 use it). Unbinding happens when the control is destroyed.

Unit suite `tests/test_settingbinding.cpp` with real widgets (no window shown): two checkboxes bound to the same key stay equal both ways; a combo with an invalid stored value shows the default.

Commit: `settings: Task 8 setting bindings`.

### Task 9: Preferences menu from the registry

Tier: B

Read: `gui/shell.cpp:1425-1500`, `gui/appearancedialog.cpp`, `gui/motion.h:30-60`, `gui/numberdisplay.cpp`.

Rebuild Edit › Preferences from the registry, keeping today's object names (`preferencesMenu`, `numberDisplayMenu`, `numberDisplay6/10/0`, `themeScheme0/1/2`, `appearancePreferencesAction`, `automation.preferences`). Add "Settings…" (`settingsWindowAction`, Ctrl+,) at the top. Bind each submenu's action group with `SettingBinding`. The side effects of each key (theme crossfade and `Theme::apply`, `NumberDisplay::setSignificantDigits` plus `renderState`, `Motion::savePreference`) move into one `Shell::applySetting(const QString &key)` slot connected to `SettingsStore::changed`. The Appearance dialog's combo binds to `appearance/motion`.

Route: `visual-styles`, `motion`, `usability`.

Commit: `settings: Task 9 preferences menu from the registry`.

### Task 10: Remembered viewport and navigation settings

Tier: C

Read: `gui/display.cpp:120-160`, `gui/viewporthud.cpp`, `gui/presentation.h`, `gui/shell.cpp:1300-1360`, `gui/navigation.h`.

1. Add Window rows for each presentation field (style, lighting, six flags, shrink) and Application rows `viewport/remember` (default true), `viewport/defaultStyle`, `viewport/defaultLighting`, `viewport/defaultFlags`, `viewport/defaultShrink`, `viewport/mousePreset` (default `evolver`) and `viewport/animateViews` (default true).
2. When `viewport/remember` is on, a change to a Window presentation row also writes the default key; a new window starts from the defaults. Verification ignores them (`SettingsStore::setVerification`).
3. Bind the Display panel group and the HUD controls to the same Window keys. Delete the `frameSwapped` copy-back connections in `gui/display.cpp:142-155` for these fields. `viewport->setPresentation` is called only from `Shell::applySetting`. Keep `presentationNotice` updating on `frameSwapped`; it is engine-derived text.
4. Bind View › Mouse preset and View › Animate view changes.

Route: `visual-styles`, `display`, `navigation`, `viewport`. Add a check to `visual-styles`: change style on the HUD, read it on the Display panel in the same turn.

Commit: `settings: Task 10 remembered viewport settings`.

### Task 11: Console, Editor, Design and Tutorial keys

Tier: B

Bind `console/autoFold` (shell context menu), `ide/minimap`, `ide/math` and split view (Editor Settings menu `ideSettingsMenu`), `design/skipSaveWarnings`, `design/propertiesCollapsed`, `workspace/evolve/rail`, `viewport/hudCollapsed`, `tutorials/presentation`. The tutorial coach reads `appearance/motion` instead of `tutorials/reduceMotion` (`gui/tutorial/coach.cpp:35`). Fix FIX-014's Settings item: the Editor ribbon Settings button opens `ideSettingsMenu`; record the fix in the ledger.

The AI help key row (`console/geminiKey`, Secret) shows "Set" or "Not set" and two buttons, "Replace…" and "Remove". It never shows the key.

Route: `console`, `ide-editor`, `tutorial-coach`, `design-workspace`.

Commit: `settings: Task 11 console, editor, design and tutorial bindings`.

## Phase 3: Engine adapter

### Task 12: EngineSettings

Tier: C

Read: `gui/evolution.cpp:300-440` (the "No change" rule and the `published` lookups), `gui/display.cpp:160-200`, `gui/actions.h:57-140`, `gui/shell.h:500`, `planning/gui/protocol.md` (values sections for solver, display and topology).

Create `gui/settings/enginesettings.h/.cpp`:

```cpp
QVariant published(const Settings::Spec &,const QJsonObject &state);   // null when not published
Actions::Preparation prepare(const Settings::Spec &,const QVariant &value,const QJsonObject &state,bool haveState);
bool send(Shell &,const Settings::Spec &,const QVariant &value,QString *note);  // through Shell::dispatch, origin "Settings"
```

`send` refuses with a note, sending nothing, when the action is unavailable (`Actions::availability`), when the engine is busy or at a prompt, or when the value equals the published value at published precision (reuse the Evolution panel's comparison; move it into this file and call it from both places). Engine rows in the Appendix give the state path and action id for each row.

Unit suite `tests/test_enginesettings.cpp` using recorded `stateValues` JSON from `gui/tests/data/` (add one captured from `cube.fe` after load): published values read correctly; equal value sends nothing; each Engine row prepares the same command text as the Evolution or Display panel control.

Commit: `settings: Task 12 engine settings adapter`.

### Task 13: Load-time baseline and engine history

Tier: B

When the engine publishes the first complete state after a model load, `EngineSettings` keeps a copy of every Engine row's value as the baseline. "Modified" for an Engine row means different from that baseline. Reset sends the baseline value. Each successful engine change adds a history entry (source `you`, `page` or `agent`); undo sends the reverse change through the same `send`. A new model load clears the baseline and drops engine entries from history with a note "Engine history ends at model load".

Route: new `settings` route stub (Task 14 creates it) or add the check to `evolution`: toggle conjugate gradient on the Evolution panel, confirm `isModified`, reset, confirm the published value returns.

Commit: `settings: Task 13 engine baseline and history`.

## Phase 4: Settings window

### Task 14: Window, navigation and route

Tier: B

Create `gui/settings/settingswindow.h/.cpp`: non-modal `QDialog` `settingsWindow`, one instance per `Shell`, remembering geometry and last category in Window scope. Layout as in the Design mockup: search field `settingsSearch`, filter chips `settingsFilterModified`, `settingsFilterEngine`, `settingsRestartChip`, category list `settingsCategories` (icon, title, modified count), a `QStackedWidget` `settingsPages` with one scroll page per category, and the footer (`settingsProfileButton`, `settingsHistoryButton`, `settingsExport`, `settingsImport`, `settingsStorageLabel`). The engine divider reads "Engine · <model file name>" and "Engine · no model" when none is loaded.

Add route `settings` to `gui/verificationroutes.inc` (`{"settings", verifySettings, Parallel, Cube, Verify}`) with handler `gui/verify_settings.cpp`. First checks: Ctrl+, opens `settingsWindow`; every category page exists; every registry row has a widget whose `settingKey` property matches.

Commit: `settings: Task 14 settings window and route`.

### Task 15: SettingRow

Tier: B

Create `gui/settings/settingrow.h/.cpp`, used by the window and the page popover. A row shows: icon, title, scope badge (icon and text from `scopeBadge`), summary, the control (built from `Type`), preview widget (Phase 5; a placeholder until then), "Also on:" links, `[↺]` reset button `settingReset_<key>` shown only when modified, a 3 px accent bar on the left when modified, and a note line for refusals and "No change". Object name: `settingRow_<key with / and . replaced by _>`. Disabled engine rows show the availability explanation as the note, not a tooltip only.

"Reset page" (`settingsResetPage`) asks with a list of the rows that will change, applies as one history group and shows a status-bar Undo for 10 s.

Route checks: modified bar appears after a change and disappears after reset; Reset page restores all rows and Undo brings them back.

Commit: `settings: Task 15 setting rows`.

### Task 16: Search and filters in the window

Tier: B

Wire `settingsSearch` to Task 7's `search`. Implement the search rows of the Interaction table exactly. Highlight matched spans with a `QSyntaxHighlighter`-free approach: the row title and summary are `QLabel`s with rich text built from the spans, escaping all user and registry text with `toHtmlEscaped`. Empty result shows `settingsNoMatch` with a link that opens action search with the same text.

Route checks: "dark" selects the Theme row; `@modified` after two changes lists exactly two rows; Esc twice closes.

Commit: `settings: Task 16 settings search in the window`.

### Task 17: Engine pages

Tier: B

Fill the engine categories from `EngineSettings`. Each engine row shows a `CommandChip` with the exact command `prepare` returns for the current control value, updated as the user edits. With no model, the page is `settingsEngineEmpty` ("Load a model to see its engine settings" and an Open… button running the existing open action). While the engine is busy, controls are disabled with the note "Engine busy". After each publish the rows update from state without emitting changes.

Route checks on `cube.fe`: toggle conjugate gradient from the window, the Evolution panel's `solverConjGradBox` shows the same value after the publish; the command chip reads the command the panel would send.

Commit: `settings: Task 17 engine settings pages`.

### Task 18: Startup and Automation pages

Tier: B

Engine startup page: rows for the Startup options dialog fields (`startupCommandFile`, `startupQuantities`, `startupThreads`), bound to the keys that dialog already uses. Changes add to the restart queue (Task 29 shows it; here only `settingsRestartChip` counts). A button "Open Startup options…" opens the existing dialog.

Automation page: read-only summary rows (attach allowed, project folders count, agent consent level, budgets) and "Edit…" (`settingsAutomationEdit`) opening `showAutomationPreferences()`. Agent consent shows three icons: `book-open` explain, `message-circle-question` ask, `pencil` edit, with the current one highlighted.

Route: `settings`, `automation`.

Phase 4 gate: full-window captures of every category in light and dark. Stop for the user's approval.

Commit: `settings: Task 18 startup and automation pages`.

## Phase 5: Visual indicators

### Task 19: Icons

Tier: A

Add these Lucide SVGs to `gui/resources/icons/lucide/` and the resource file: `palette`, `hash`, `layout-panel-left`, `terminal` (if absent), `file-code`, `graduation-cap`, `shield`, `sigma`, `eye` (if absent), `power` (if absent), `monitor`, `app-window`, `cpu`, `mouse`, `keyboard`, `book-open`, `message-circle-question`, `pencil`, `rotate-ccw` (present), `undo-2`, `redo-2`, `user-round`, `bot` (present), `layers` (present), `sparkles`, `file-diff`, `panel-left`, `panel-right`, `blend`, `contrast`, `fold-vertical`, `key-round`, `map`, `presentation`, plus any other icon the Appendix names. Check presence first with `ls gui/resources/icons/lucide`. Unit check: `Theme::icon(name)` is not null for every icon named in the registry and categories.

Commit: `settings: Task 19 settings icons`.

### Task 20: Preview widgets

Tier: B

Create `gui/settings/previews.h/.cpp` with `QWidget *makePreview(const Spec &, SettingsStore &, QWidget *parent)` returning, per `Preview` kind:

- `ThemeSwatch` (`previewTheme`): three 64×44 mini windows, one per scheme, each drawing a title strip, a side panel and a viewport square in that scheme's `Theme::tokens`. Clicking one sets the value. The current one has an accent ring.
- `MotionSwatch`: move the class from `gui/appearancedialog.cpp` to `previews.cpp` unchanged; the dialog includes it from there.
- `NumberSample` (`previewNumber`): two lines in the monospace font, "Now 4.2147" and "With this 4.214738291", using `NumberDisplay` formatting at the current and candidate digits.
- `ImageChoice` (`previewImageChoice_<key>`): segmented buttons with each choice's icon and label underneath; used for Visual style with `style-shaded`, `style-shaded-edges`, `style-wireframe`, `style-hidden-line`, and Engine shown as `eye`.
- `MouseMap` (`previewMouse`): a painted three-button mouse with labels for left, middle, right and wheel taken from the candidate preset's bindings in `gui/navigation*.cpp` (read them, do not copy text).

All drawing uses tokens; add contrast unit checks for label text on each surface.

Route: `settings` captures each preview in both schemes.

Commit: `settings: Task 20 preview widgets`.

### Task 21: Solver sketches

Tier: C

Add `SolverSketch` previews (120×56, painted, tokens only, static when motion is Off, a short loop when motion is Full, using `Motion::loops()`):

| Setting | Sketch |
|---|---|
| Conjugate gradient | Elliptic contour lines; a zig-zag path (steepest descent, muted) beside a two-step path (accent) to the centre. |
| Polak-Ribiere | Same contours, the accent path labelled "PR" with a slightly different second step. |
| Reject moves that raise energy | An energy curve with one step up crossed out. |
| Area normalization | A curve with arrows of equal length (on) beside arrows scaled by local area (off). |
| Jiggle | A vertex with small random displacement arrows. |
| Runge-Kutta | A curved path with four intermediate dots on one step. |
| Diffusion | Two adjacent bodies with arrows across the shared wall. |
| Autopop / autochop (topology) | A short edge collapsing / a long edge splitting. |

Each sketch has an accessible description equal to the row summary. Review with the user before Phase 5 closes; rewrite any sketch the user finds misleading.

Commit: `settings: Task 21 solver sketches`.

### Task 22: Hover preview

Tier: C

For rows with `hoverPreview=true` (theme, visual style, lighting, the six presentation flags), resting the pointer on a choice for 300 ms applies it without writing the store (`SettingsStore::preview(key, value)` and `endPreview()`), leaving the choice reverts, clicking commits, Esc reverts. Theme preview uses the existing crossfade. Disabled when `Motion::mode()==Off` and during verification. Never for Engine rows.

Route: synthetic hover on `previewImageChoice_viewport_style` changes `viewport->presentation.style`; leave restores it; store unchanged.

Phase 5 gate: captures of every preview, light and dark, Full and Off. Stop for the user's approval.

Commit: `settings: Task 22 hover preview`.

## Phase 6: In-page access

### Task 23: Page settings popover

Tier: B

Add `DockTitle::addSettingsButton(const QString &page)` creating a `settings-2` tool button `dockSettings_<dock object name>`. It opens a frameless popover `pageSettingsPopover` with `SettingRow`s for `Settings::onPage(page)` and a link `pageSettingsAll` ("All settings ›") that opens the window at the first row's category. Add it to the Display, Evolution, Console, Inspector and Editor docks and to the Design properties panel header. Esc and click-away close the popover; motion via `gui/motionwidgets.h` popup helpers.

Route checks: each gear opens a popover listing the expected rows; a change there updates the page control in the same turn.

Commit: `settings: Task 23 page settings popover`.

### Task 24: Show in Settings and Reveal on page

Tier: B

For every widget with a `settingKey` property, the shared context-menu builder (`gui/contextmenus.cpp`) adds "Show in Settings" (`showInSettings`) and "Reset to default" (`resetSettingFromPage`). Show in Settings opens the window at the row and flashes it (accent fill fading out with `Motion::duration(Motion::Standard)`).

Each row's "Also on:" link (`settingAlsoOn_<key>_<n>`) switches workspace if needed, opens the dock or menu path and flashes the control with the tutorial highlight (`Shell::tutorialFeatureRect`). Menu paths open the menu and select the item.

Route checks: Show in Settings from `solverConjGradBox` selects its row; the Also-on link from the Theme row opens Edit › Preferences › Theme.

Commit: `settings: Task 24 show in settings and reveal on page`.

### Task 25: Settings in action search

Tier: B

Read: `gui/actions.h:190-230` (`ActionSearch`), `gui/actionshell.cpp:495`.

Action search lists settings after operations, under a "Settings" header, using Task 7's search. A Bool row shows a switch that toggles in place (Enter or click) without closing the popup. A Choice row shows its choices as sub-items ("Theme: Dark"). Other types open the Settings window at the row. Engine rows follow the same `send` refusals and show the refusal in the popup.

Route: `settings` checks "conjugate" lists the engine row and Enter toggles it; `usability` still passes.

Phase 6 gate: walk the Interaction table and record pass or fail per row in `planning/gui/validation/settings-interaction.md`.

Commit: `settings: Task 25 settings in action search`.

## Phase 7: Borrowed tools

### Task 26: Profiles

Tier: B

Built-in profiles in `gui/settings/profiles/` (resource files): **Default** (no values, applies every default), **Projector** (light theme, 6 digits, Studio lighting, ground grid off, gradient background off), **Teaching** (Start in Explore, tutorials presentation on, motion Reduced, console auto-fold on), **Large meshes** (visual style Shaded, vertex markers off, edge classes off, animate views off). User profiles live in `appSettings()` under `profiles/<name>` as profile JSON.

Footer `settingsProfileButton` menu: profiles with a check on the active one, "Save current as…", "Export…" (`.evsettings.json`, modified only by default), "Import…", "Manage…". Applying shows the diff dialog `profileDiff` (table: setting, now, after, with icons); Apply is one history group with source `profile:<name>`. Profiles never contain Engine rows or secrets. Imports from a file go through `readProfile` refusals.

Status bar shows the active profile name when not Default, as a chip `profileChip` that opens the same menu.

Route: apply Projector, check the diff lists only changed keys, undo restores all.

Commit: `settings: Task 26 profiles`.

### Task 27: History panel

Tier: B

`settingsHistoryButton` opens a side sheet `settingsHistory` in the window: newest first, each entry with a source icon (`user-round` you, `layers` page, `file-diff` profile, `bot` agent, `rotate-ccw` reset), time ("2 min ago"), setting title, before → after (secrets as `•••`), and a per-entry "Revert" that sets the setting back to `before` as a new entry. Undo and redo buttons at the top; Ctrl+Z and Ctrl+Shift+Z while the window has focus.

Route: two changes, revert the first from the sheet, check values and three entries.

Commit: `settings: Task 27 history panel`.

### Task 28: Engine settings as commands

Tier: B

On each engine category and in the footer, a menu `engineSettingsExport` with:
- "Copy changes as commands": one line per modified Engine row, the command `prepare` returns, with a leading comment `// Engine settings changed since <model> loaded, <date>`;
- "Save as command file…": the same text to a `.cmd` file (through `TestWritePolicy::writeRefused`);
- "Open in Editor": a new untitled Editor document with that text.

"Apply command file…" is out of scope: running a script is already File › Run script.

Route: change two engine rows, copy, compare the clipboard to the expected two commands.

Commit: `settings: Task 28 engine settings as commands`.

### Task 29: Restart queue

Tier: B

Changes to Engine startup rows collect in a queue. `settingsRestartChip` shows the count. When the count is above zero, the window shows a banner `settingsRestartBanner` ("2 changes apply when the engine restarts", Restart engine, Later). Restart engine calls the existing `restartEngineAction`. The queue clears when the engine starts with the new options. The main window status bar shows the same chip `restartPendingChip`.

Route: change thread count, see the banner, press Later, chip remains.

Commit: `settings: Task 29 restart queue`.

### Task 30: Deep links and agent inventory

Tier: C

1. Links of the form `evolver-settings:<key>` or `evolver-settings:@<category>` in help pages, tutorial cards and AI help replies open the Settings window at that row. Add the handler where `gui/help` and tutorial cards already route `doc/` links; never register the scheme with the operating system.
2. `gui/assist/uiinventory.cpp` reports each setting row with key, title, scope, value (masked for secrets) and whether the agent may change it. Agent changes go through `SettingsStore::setValue` (source `agent`) or `EngineSettings::send` and require consent level `edit`; at `ask` the existing consent prompt appears; at `explain` they are refused. Automation and Secret rows are never agent-writable.
3. Update `gui/mcp/AGENTS.md` if the MCP surface changes; it should not, since the agent acts through the existing UI drive.

Route: `agent-drive` check that a settings change at `ask` prompts; `settings` checks a deep link.

Phase 7 gate: captures of profile diff, history sheet, restart banner. Stop for the user's approval.

Commit: `settings: Task 30 deep links and agent inventory`.

## Phase 8: Finish

### Task 31: Keyboard and accessibility

Tier: B

Tab order: search, filters, category list, rows top to bottom, footer. Every control has an accessible name equal to the row title; previews have accessible descriptions. Category list supports type-ahead. Contrast unit checks for every new token pair. Run `usability` keyboard-only checks with the window open.

Commit: `settings: Task 31 keyboard and accessibility`.

### Task 32: Performance

Tier: B

Budgets: Settings window first open under 150 ms on `cube.fe` (log `settingsOpenMs` in the route); search update under 16 ms per keystroke over the full registry; no `SettingsStore` work on `frameSwapped`. Build pages lazily on first visit if the budget fails.

Commit: `settings: Task 32 settings performance`.

### Task 33: Documentation and decision

Tier: B

Write the D-275 entry in `planning/gui/DECISIONS.md` (scopes, registry, engine ownership, secrets, verification rule). Add a "Settings" section to `gui/user-guide.html` with captures. Update `gui/ARCHITECTURE.md` with `gui/settings/` and `planning/gui/STATUS.md`. Update `gui/shell-coverage.csv` rows for the new controls.

Commit: `settings: Task 33 documentation`.

### Task 34: Full regression and package

Tier: B

Run the full regression batch (`regressions.ps1`), numerics and the package once. Record results in `planning/gui/validation/settings-final.md`. Copy final executables to `bin/` and check with `cmp`.

Commit: `settings: Task 34 final validation`.

---

## Appendix: setting catalogue

Titles and summaries are final text. `Pages` gives the "Also on" entries. Engine rows give the action id; take the state path from the control that already shows the value in the named file.

### Application and Window

| Key | Scope | Category | Type, default | Title | Summary | Icon | Preview | Pages |
|---|---|---|---|---|---|---|---|---|
| `theme` | App | appearance | Choice system/dark/light, system | Theme | Colours of panels, text and the viewport frame. | `palette` | ThemeSwatch, hover | Edit › Preferences › Theme |
| `appearance/motion` | App | appearance | Choice full/reduced/off, platform | Interface motion | How panels, popups and folds move. Reduced fades; Off jumps. | `sparkles` | MotionSwatch | Edit › Preferences › Appearance |
| `display/significantDigits` | App | numbers | Choice 6/10/0, 10 | Number display | Digits shown for energies, volumes and other published numbers. The engine's values are unchanged. | `hash` | NumberSample | Edit › Preferences › Number display |
| `startup/workspace` | App | workspaces | Choice design/explore, design | Start in | Workspace shown when the program starts. | `layout-panel-left` | none | Edit › Preferences › Start in |
| `workspace/evolve/rail` | App | workspaces | Bool, false | Evolve panel rail | Show the icon rail beside Evolve's panels. | `panel-left` | none | Window › Drawer |
| `viewport/style` | Window | viewport | Choice engine/shaded/shadedEdges/wireframe/hiddenLine, shaded | Visual style | How the surface is drawn in this window. | `eye` | ImageChoice, hover | Evolve › Display, viewport HUD |
| `viewport/lighting` | Window | viewport | Choice studio/legacy, studio | Lighting | Studio uses soft key and fill lights; Legacy matches the classic Evolver look. | `sun` | hover | Evolve › Display, viewport HUD |
| `viewport/gradientBackground` | Window | viewport | Bool, true | Gradient background | Shade the viewport background from top to bottom. | `blend` | hover | Evolve › Display, viewport HUD |
| `viewport/edgeClasses` | Window | viewport | Bool | Edge classes | Colour edges by role: boundary, triple and fixed. | `ev-mesh` | hover | Evolve › Display, viewport HUD |
| `viewport/vertexMarkers` | Window | viewport | Bool | Vertex markers | Draw a dot at each vertex. | `circle-dot` | hover | Evolve › Display, viewport HUD |
| `viewport/orientationTint` | Window | viewport | Bool | Orientation tint | Tint facet backs so inside and outside differ. | `contrast` | hover | Evolve › Display, viewport HUD |
| `viewport/xray` | Window | viewport | Bool | X-ray | See through facets to hidden edges. | `ev-ghost` | hover | Evolve › Display, viewport HUD |
| `viewport/grid` | Window | viewport | Bool | Ground grid | Draw a reference grid under the model. | `grid-3x3` | hover | Evolve › Display, viewport HUD |
| `viewport/shrink` | Window | viewport | Real 0..0.3 step 0.05, 0 | Element shrink | Shrink each facet toward its centre to see the mesh. | `box` | none | Evolve › Display, viewport HUD |
| `viewport/remember` | App | viewport | Bool, true | Remember view style | New windows start with the last visual style, lighting and flags. | `pin` | none | Display settings popover |
| `viewport/mousePreset` | App | viewport | Choice evolver/fusion360/ansys, evolver | Mouse preset | Which buttons orbit, pan and zoom. | `mouse` | MouseMap | View › Mouse preset |
| `viewport/animateViews` | App | viewport | Bool, true | Animate view changes | Standard views and Fit move smoothly instead of jumping. | `move-3d` | none | View › Navigation |
| `viewport/hudCollapsed` | App | viewport | Bool, false | Collapse viewport controls | Start with the viewport HUD folded. | `chevron-down` | none | viewport HUD |
| `console/autoFold` | App | console | Bool | Fold long output | Fold command output longer than a screen. | `fold-vertical` | none | Console context menu |
| `console/history` | App | console | Action | Command history | Commands kept between sessions. Clear removes them. | `history` | none | Console |
| `console/geminiKey` | App | console | Secret, not exportable | AI help key | Key used by Console AI help. Stored on this computer only. | `key-round` | none | Console › AI help |
| `ide/minimap` | App | editor | Bool, true | Minimap | Show a narrow overview of the file beside the editor. | `map` | none | Editor › Settings |
| `ide/math` | App | editor | Choice off/preview/rendered, off | Math view | Show expressions as formatted math. | `sigma` | none | Editor › Settings › Math view |
| `tutorials/presentation` | App | tutorials | Bool | Presentation mode | Larger tutorial cards and pointer, for teaching on a projector. | `presentation` | none | Help › Tutorials |
| `design/skipSaveWarnings` | App | design | Bool, false | Skip save warnings | Save Design files without the check summary. | `ev-save` | none | Design › Save |
| `design/propertiesCollapsed` | App | design | Bool, false | Collapse properties | Start with the Design properties panel folded. | `panel-right` | none | Design properties |
| `automation/*` | App | automation | summary rows | Automation | Agent attachment, consent level and compute budgets. Edit opens the Automation dialog. | `shield` | none | Edit › Preferences › Automation |

Exact keys for the Window viewport rows follow the field names in `ViewPresentation` (`gui/presentation.h`); adjust the table if a name differs and say so in the commit.

### Engine

Read each value from the state path the named panel control already reads. Summaries come from the action's `summary`.

| Action id | Category | Control | Panel object name | Preview |
|---|---|---|---|---|
| `evolve.conjugate_gradient` | solver | Bool | `solverConjGradBox` | SolverSketch |
| `evolve.ribiere` | solver | Bool | `solverRibiereBox` | SolverSketch |
| `evolve.check_increase` | solver | Bool | `solverCheckIncreaseBox` | SolverSketch |
| `evolve.normalize_force` | solver | Bool | `solverAreaNormBox` | SolverSketch |
| `evolve.jiggle` | solver | Bool | `solverJiggleBox` | SolverSketch |
| `evolve.jiggle_temperature` | solver | Real | (Evolution panel field) | none |
| `evolve.runge_kutta` | solver | Bool | `solverRungeKuttaBox` | SolverSketch |
| `evolve.diffusion` | solver | Bool | `solverDiffusionBox` | SolverSketch |
| `evolve.optimize` | solver | Real (bound) | Scale group | none |
| Topology settings group rows | topology | per action | `gui/evolution.cpp:208` group | SolverSketch for autopop, autochop |
| Numeric settings rows | numerics | per action | `gui/evolution.cpp:236` group | none |
| Gravity rows | numerics | per action | `gui/evolution.cpp:249` group | none |
| Display toggles `edges`, `triple_edges`, `bounding_box`, `boundary_facets`, `wall_facets`, `ridge_colors` | engineDisplay | Bool | `gui/display.cpp:161` group | none |
| Clipping, periodic copies, `show_trans` rows | engineDisplay | per action | `gui/display.cpp:239,283,328` groups | none |

One-shot operations (perturbations, Run to convergence, camera commands) are actions, not settings, and stay out of the registry.

### Engine startup

| Key | Type | Title | Summary | Object name |
|---|---|---|---|---|
| startup command file key | Path | Command file | Commands the engine runs after loading a model. | `startupCommandFile` |
| startup quantities key | Choice none/-q/-a | Named quantities | Convert built-in energies to named quantities at load. | `startupQuantities` |
| startup threads key | Int 1..64 | Threads | Worker threads for energies and quantities (`-p`). | `startupThreads` |

Take the exact keys from `gui/startup.cpp` in Task 18.
