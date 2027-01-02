# Surface Evolver — Windows desktop edition

**[Download the Windows beta (64-bit)](https://github.com/HenryEwald/evolver/releases/download/v2.0-beta.1/SurfaceEvolver-2.0-win64-setup.exe)**
· [All releases](https://github.com/HenryEwald/evolver/releases)

**Beta 2.0** is the current installer. It replaces earlier betas in the same application folder.
Check the SHA-256 hash in the [beta release notes](https://github.com/HenryEwald/evolver/releases/tag/v2.0-beta.1)
before installing it. The desktop now has its own version number. Its engine is Surface Evolver 2.70a.

Model soap films, liquid bridges and capillary surfaces in tanks and channels.
Build a fluid model visually, edit its `.fe` datafile and watch the surface
evolve as its energy decreases under constraints.

The desktop app runs Kenneth Brakke's Surface Evolver in a separate
`evolver-engine` process. The engine performs all numerical calculations.
You can run the same `.fe` datafiles in the classic command-line program.

![Evolve workspace with an evolved double bubble](.github/images/evolve.png)

## Try the public beta

1. On **64-bit Windows 10 or 11** with an OpenGL-capable GPU, run the
   installer. The default per-user installation needs no administrator rights.
2. Open **Surface Evolver** from the Start menu. Save any open work before
   starting the lesson. It replaces the active model with a practice copy of `cube.fe`.
3. Choose **Help → Learn** and search for **First run in Evolve**.
4. Follow the coach through one iteration, then ten more. Watch the cube
   round out as energy falls and volume stays near its target. Open **History**
   to see the commands you ran.
5. Hold the right mouse button on **Step** for 0.8 seconds or press **F1**
   with Step focused. Try the quick guide, then practice opening a bug report
   without submitting it.

The installer also includes the CLI, examples, scripts and HTML manual.
Look under **Surface Evolver** in the Start menu for the **Desktop user guide**
and **Surface Evolver manual**. You can open `.fe` models and `.dmp` snapshots
from Windows Explorer.

### Learn

Beta 2.0 includes **67 tutorials** covering 42 tools, 17 problem types and
8 troubleshooting guides. Press **Ctrl+Alt+G** to open Learn.

- **Find a lesson** by tool, problem, topic or symptom. Check the estimated
  time and difficulty, from Basic to Advanced. Eight short lessons replace
  the former SE-FIT tour.
- **Get help while working.** Press **F1** on a control for a quick guide and
  related lessons. Guides that run on your own model save a checkpoint first.
- **Make and share tutorials.** The tutorial maker lets you pick controls
  on screen, record actions, test steps and share a lesson with its practice
  files in one `.evtutorial` file.
- **Ask a connected agent** to find a lesson or propose one for your open
  model. You decide whether to start or save it.

### Send feedback

Open **Help > Report a Bug**. Choose **Pick from window**, click one or more
controls, then choose **Done**. Describe what went wrong. **Optional logs**
lets you add, review and edit recent activity,
the latest recorded crash or system details. Remove private information first.
Choose **Review on GitHub**. For a long report, choose **Copy and open GitHub**
and paste the body with **Ctrl+V**. Sign in and submit the public issue in
your browser. **Report broken** on a help card can preselect the control.

[Open a GitHub issue](https://github.com/HenryEwald/evolver/issues/new) with the release tag,
Windows version, steps to reproduce, and what you expected and observed.
For a tutorial issue, include the lesson title and step. For an unexpected
numerical result, include the commands and a small model you can share.

### Desktop updates

**Beta 1.5 and earlier cannot find Beta 2.0.** Run its installer once.

From Beta 2.0 on, the desktop checks GitHub Releases at every startup and daily
while open. It downloads a new version in the background and shows it in the
status bar. Choose **Restart and update**, **Update when I close**, **Later** or
**Skip this version**. **Help > Restore Previous Version** goes back one version.
Change how updates arrive in **Preferences > Updates**.

## What the desktop app does

Three workspaces share one engine and one live model.

| Workspace | Use it to |
|---|---|
| **Evolve** | View and rotate the surface, run iterations, refine, inspect elements, watch energy and volume, and type engine commands in the Console. |
| **Editor** | Edit `.fe` source with syntax highlighting, diagnostics, navigation and run controls. |
| **Design** | Build a fluid configuration parametrically: sketch, extrude, revolve, place fluids, set contact angles and Bond number, mesh, solve, sweep and map regimes. Saves `.evfd` files. |

![Editor workspace showing the double-bubble datafile](.github/images/editor.png)

![Design workspace with a liquid bridge between two spheres](.github/images/design.png)

### More features

- **Fluid templates**: sessile, pendant and inclined drops, liquid bridges,
  tank rings, double bubbles, vane tanks, capillary channels and more.
- **Analysis**: stability checks, critical-fill and critical-point search,
  parameter sweeps and regime maps, with results exported as tables and figures.
- **CAD import** for STEP and IGES files is available in builds made with
  OpenCASCADE. The beta installer leaves it out.
- [Collicott's fluid-mechanics notes](reference/collicott-guide/README.md)
  cover wetting, gravity and stability in capillary models.
- **Checkpoints and recovery**: snapshots, crash recovery and a full command
  history that replays in the CLI.
- **Keyboard parity**: every action has a menu entry, a shortcut and a place
  in Search actions (Ctrl+Shift+A). System, Dark and Light themes.
- **Agent automation**: an MCP server (`evolver-mcp`) lets AI agents drive the
  engine and the GUI, with explicit user consent. See
  [`gui/mcp/AGENTS.md`](gui/mcp/AGENTS.md).

## Command-line quick start

On Windows, open **Surface Evolver command line** from the Start menu
and enter `cube.fe` at the datafile prompt.

For a Unix build, run these commands from the repository root after
[building from source](#build-from-source).

```sh
export EVOLVERPATH="$PWD/fe:$PWD/doc"
bin/evolver fe/cube.fe
```

At the `Enter command:` prompt, try `g 10` (ten iterations), `r` (refine),
`g 10` again, then `q` twice to leave the model and exit. The full command reference is in the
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
