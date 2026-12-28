# Surface Evolver 2.70a — desktop edition

Ken Brakke's **Surface Evolver** minimizes the energy of surfaces under
constraints: soap films, liquid drops and bridges, capillary surfaces in tanks
and channels, strings and higher-dimensional simplices. This repository keeps
the original C engine (2.70a, merged from 2.30c) and adds a native Windows
desktop application around it, built for low-gravity and capillary
fluid-statics work.

The desktop app does not reimplement the engine. The legacy C program runs as
an isolated `evolver-engine` process and is the only numerical authority.
Every GUI action becomes an engine command you could type yourself, and every
fluid design compiles to a plain `.fe` datafile that replays in the plain CLI.

![Evolve workspace with an evolved double bubble](.github/images/evolve.png)

## Download

**[Download the Windows installer (64-bit)](https://github.com/HenryEwald/evolver/releases/latest/download/SurfaceEvolver-2.70a-win64-setup.exe)**
· [All releases](https://github.com/HenryEwald/evolver/releases)

- Windows 10 or 11, x86_64, with an OpenGL-capable GPU.
- Installs per user; no administrator rights needed.
- Includes the desktop app, the engine, the `evolver` command-line program,
  sample datafiles and scripts, the HTML manual and an optional CAD import component
  (STEP and IGES).
- Associates `.fe` datafiles and `.dmp` snapshots with the app.
- Each release lists the installer's SHA-256 hash in its notes.

Linux and macOS users can build the command-line program from source (below).

## What the desktop app does

Three workspaces share one engine and one live model.

| Workspace | Use it to |
|---|---|
| **Evolve** | View and rotate the surface, run iterations, refine, inspect elements, watch energy and volume, and type engine commands in the Console. |
| **Editor** | Edit `.fe` source with syntax highlighting, diagnostics, navigation and run controls. |
| **Design** | Build a fluid configuration parametrically: sketch, extrude, revolve, place fluids, set contact angles and Bond number, mesh, solve, sweep and map regimes. Saves `.evfd` files. |

![Editor workspace showing the double-bubble datafile](.github/images/editor.png)

![Design workspace with a liquid bridge between two spheres](.github/images/design.png)

Other features:

- **Fluid templates**: sessile, pendant and inclined drops, liquid bridges,
  tank rings, double bubbles, vane tanks, capillary channels and more.
- **Analysis**: stability checks, critical-fill and critical-point search,
  parameter sweeps and regime maps, with results exported as tables and figures.
- **CAD import**: bring container walls in from STEP or IGES files (OpenCASCADE).
- **Learn** (Ctrl+Alt+G): one window to find the 17 guided tutorials, a quick
  guide for each control and the manual, plus Collicott's fluid-mechanics notes
  in [`reference/collicott-guide/`](reference/collicott-guide/README.md).
- **Checkpoints and recovery**: snapshots, crash recovery and a full command
  history that replays in the CLI.
- **Keyboard parity**: every action has a menu entry, a shortcut and a place
  in Search actions (Ctrl+Shift+A). System, Dark and Light themes.
- **Agent automation**: an MCP server (`evolver-mcp`) lets AI agents drive the
  engine and the GUI, with explicit user consent. See
  [`gui/mcp/AGENTS.md`](gui/mcp/AGENTS.md).

## Command-line quick start

The classic interface is still here. After installing, open
**Surface Evolver command line** from the Start menu, or build from source and run:

```sh
export EVOLVERPATH=$PWD/fe:$PWD/doc
bin/evolver fe/cube.fe
```

At the `Enter command:` prompt, try `g 10` (ten iterations), `r` (refine),
`g 10` again, `s` (show), and `q` to quit. The full command reference is in the
HTML manual in [`doc/`](doc/) and through `help` at the prompt.

## Build from source

The engine is roughly 180k lines of C and builds with CMake.

**Linux, macOS or WSL (CLI only):**

```sh
cmake -S . -B build -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build build --parallel
```

Add `-DEVOLVER_HEADLESS=ON` to build without OpenGL or GLUT.

**Windows desktop app:** the engine and CLI build with TDM-GCC 10.3; the GUI
builds with Qt 6.8.3 and MinGW-w64 GCC 13.1.0. Exact commands, the pinned kit
and the installer steps are in [`gui/README.md`](gui/README.md) under
"Pinned Windows kit" and "Windows package". Compile-time options for the
engine (`MAXCOORD`, `LONGDOUBLE`, `PTHREADS` and others) are listed in
[`CLAUDE.md`](CLAUDE.md).

## Repository layout

| Path | Contents |
|---|---|
| `src/` | Surface Evolver C engine and CLI |
| `gui/` | Qt 6 desktop app, engine bridge, MCP server, tutorials, tests |
| `fe/` | Sample datafiles and command scripts |
| `doc/` | HTML manual (also used by `help`) |
| `packaging/windows/` | Inno Setup installer scripts and notices |
| `reference/` | Fluid-mechanics study notes |
| `research/` | Reproducible research projects and evidence |
| `planning/` | Design decisions and validation records |

Architecture notes are in [`gui/ARCHITECTURE.md`](gui/ARCHITECTURE.md);
working rules and validation commands are in [`AGENTS.md`](AGENTS.md).

## Credits and license

Surface Evolver was written by **Kenneth A. Brakke**
([kenbrakke.com/evolver](https://kenbrakke.com/evolver/evolver.html)). The
engine, the sample datafiles and the manual come from his distribution, which
states that the program is freely available.

The desktop application (`evolver-gui.exe`) statically links QScintilla and is
distributed under the GNU General Public License version 3. Qt is used under
the LGPL version 3. Full third-party notices are in
[`packaging/windows/NOTICES.txt`](packaging/windows/NOTICES.txt) and are
installed with the app.
