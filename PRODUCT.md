# Product

<!-- impeccable:product-schema 1 -->

## Platform

adaptive

Recorded as `adaptive` by the owner's choice. In this product it means one native desktop application (Qt 6 Widgets, C++) that follows each desktop OS's conventions. Windows is the shipped and tested target today. It does not mean iOS or Android; mobile guidance does not apply. Impeccable's web-only tools (`live`, `generate`, `detect`) do not apply to this code.

## Users

Primary: researchers and graduate students who model capillary and low-gravity fluid statics, such as propellant tanks, capillary channels, menisci, drops, bridges and bubbles. They work at a Windows desktop and want trustworthy equilibrium shapes, energies and stability answers. Many of them do not know the full Surface Evolver datafile and command language yet.

Secondary, with equal claim to capability: existing Surface Evolver users who are fluent in Ken Brakke's command language. They want a modern window around the same engine and must never lose power, speed or direct access to the raw engine, console and `.fe` source.

## Product Purpose

Surface Evolver 2.70a minimizes the energy of surfaces under constraints. The desktop GUI makes that engine usable for fluid modeling without hiding it. Users can design a fluid configuration, generate an ordinary `.fe` model, evolve it, inspect it and report results. They can also open, edit and run any existing datafile.

Success: a fluids user reaches a correct, reproducible equilibrium and its physical results, and an expert never needs to leave the GUI to do what the CLI does.

## Positioning

The GUI is a faithful front end to the real Surface Evolver engine, not a reimplementation. The legacy C engine runs as an isolated process and is the only numerical authority. Every GUI action becomes an engine command that a user could type. Fluid designs compile to plain, editable `.fe` datafiles that replay in the plain CLI. Physics features are accepted only against known solutions or reference datafiles.

## Operating Context

Three workspaces share one engine and one live model:

- **Evolve:** viewport, model tree, Inspector, Evolution, Mesh and other panels, plus Console and History.
- **Editor:** a QScintilla-based `.fe` source editor with Problems, navigation and run controls.
- **Design:** a parametric fluid modeler (sketch, extrude, revolve, place fluid, mesh, study, results, regime maps) saved as `.evfd` files.

Supporting material: bundled sample datafiles (`fe/`), the HTML manual (`doc/`), guided tutorials and lessons, fluid templates, and the Collicott fluid-mechanics notes (`reference/collicott-guide/`). An MCP server (`evolver-mcp`) lets agents drive the GUI and engine. Real-window `--verify-*` routes and regression batches gate every feature.

## Capabilities and Constraints

- **The engine is the authority.** Displayed authoritative numbers come only from engine-published state at safe boundaries. The GUI never estimates, fakes or caches authoritative values. Display-only settings stay local.
- **Keyboard and menu parity.** Every operation is reachable through a menu, a shortcut and Search actions (Ctrl+Shift+A). Every control has an accessible name and a tooltip.
- **Consistent, user-friendly UI.** One action registry, one dispatch route and shared components across workspaces. The same concept looks and behaves the same everywhere.
- **Fully testable.** Every UI feature must be verifiable automatically, through a real-window `--verify-*` gate, the MCP server, or both. Visual changes need real-graphics checks, never offscreen or headless substitutes.
- Protocol v1 is frozen; new state fields are optional and additive only.
- Terminology follows the engine and the manual: datafile, model, body, facet, edge, vertex, constraint, quantity, iteration, refine.

## Brand Commitments

Name: Surface Evolver (version 2.70a). Original program by Ken Brakke; keep that credit. Existing desktop conventions: Segoe UI on Windows with tabular digits, System, Dark and Light themes, and Lucide icons. Visual direction is recorded in planning documents (`planning/gui/archive/workspace-design.md`, `planning/gui/chrome-spec.md`, decision D-262), not here.

## Evidence on Hand

- Sample models in `fe/` (for example `cube.fe`, `mound.fe`, `column.fe`, `tankex.fe`).
- Fourteen-plus fluid design templates in `gui/fluid/templates/`, including stadium and elliptic capillary-channel examples.
- Validation evidence under `planning/gui/validation/` and `planning/fluid/validation/`.
- No user testimonials, usage metrics or external reviews exist. Do not invent them.

## Product Principles

1. The engine tells the truth; the interface shows it faithfully and never pretends.
2. Fluids first, experts never blocked: guide newcomers without removing any raw power.
3. One concept, one look, one route: consistency across Evolve, Editor and Design.
4. If it cannot be tested automatically, it is not done.
5. Every result is reproducible from plain files in the plain CLI.

## Accessibility & Inclusion

Full keyboard operation, accessible names and descriptions on every control, and screen-reader announcements for task changes. Layouts must hold at 100% and 200% display scaling, in both Light and Dark themes. No formal standard has been chosen yet.
