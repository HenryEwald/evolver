# Desktop polish handoff

## First item

An empty Evolve workspace offers **Try the cube**, **Open a model**, and
**Start the tutorial** once the real engine publishes a model-free file-name
prompt. A normal launch still follows Preferences > Start in. For the default
Design launch, select Evolve in the workspace bar.

- `gui/workflow.cpp` builds the panel and refreshes it from existing workflow
  state. The panel uses the normal shared Open path for the sample, the existing
  File > Open action for the picker, and the existing tutorial menu action for
  **First run in Evolve**. The tutorial opens at its introduction, where the
  learner can choose to load the practice copy.
- `gui/shell.cpp` layers the panel and viewport as siblings. Workspace switches
  update the panel through `gui/workspaces.cpp`. The viewport keeps its parent
  and OpenGL context. The panel hides while a load is in flight and returns if
  the engine comes back to the empty file-name prompt.
- `--verify-evolve-start DIR` drives the production controls in a real window.
  It selects the cube with the keyboard, exercises the real file picker and
  lesson introduction, checks workspace isolation, and verifies the rendered
  sample and its single History entry. See [validation](../validation/evolve-start/checks.txt).

The build-tree route, five affected regressions, CLI smoke, and the staged
runtime checks passed. The local installer is in
`build-route-audit/evolve-start-package/`, with the staged file hashes in
`build.txt`. The host has a per-user installation, so installer execution
and clean-machine validation remain pending. The checked GUI executable is
`build-route-audit/gui/bin/evolver-gui.exe`.

To rerun the focused checks from the repository root in PowerShell:

```powershell
& planning/gui/validation/regressions.ps1 -Build build-route-audit `
    -Engine build-route-audit-native/bin/evolver-engine.exe `
    -Routes evolve-start,workflow,design-start,tutorial,workspace-navigation,startup `
    -Parallel 1 -Retry 0 -Out build-route-audit/evolve-start-rerun
```

## Second item

**Help > About Surface Evolver** opens a Qt dialog with the application
icon, the credit to Kenneth A. Brakke, and separate desktop build and engine
version fields. The engine version comes from the existing handshake's
`build` identifier. **Copy system info** writes just the two versions,
Windows version, Qt version, and renderer.

The repository's `VERSION` file sets the desktop build and installer display
version. Staging derives the numeric Windows file version from the major and
minor numbers and reads both version properties back from the setup EXE. The
current values are `2.70a` and `2.70.0.0`.

The pinned Windows build, About clipboard route, six affected regressions,
CLI smoke and staged runtime checks passed. The matching installer is in
`build-route-audit/about-package/` with hashes and properties in `build.txt`.
This host already has a per-user installation. Install/uninstall and
clean-machine validation remain pending. See [About validation](../validation/about/checks.txt).

To rerun the relevant routes from the repository root in PowerShell:

```powershell
& planning/gui/validation/regressions.ps1 -Build build-route-audit `
    -Engine build-route-audit-native/bin/evolver-engine.exe `
    -Routes about,startup,bridge,evolve-start,control-help,control-ledger,workspace-navigation `
    -Parallel 1 -Retry 0 -Out build-route-audit/about-rerun
```

## Third item

**View > Copy viewport image** sits beside **Save viewport image...** and
appears in **Search actions**. The same Copy action is in the
empty-space viewport context menu. The View and Files save controls share the
PNG picker, overwrite check, framebuffer capture and atomic write.
Success and failure use desktop notices. A failed save includes the path
and the reason, and cancelling the picker closes it quietly. The actions
send no engine commands and add no History entries.

The `--verify-viewport-image DIR` gate uses a real engine and hardware OpenGL
on Windows. It exercises both Copy entries, checks the native clipboard
bitmap and its pixels, and compares PNGs from both Save controls with the
viewport framebuffer. It also checks a locked clipboard, a failed save,
and cancellation from both pickers.

The pinned Windows build, the new gate, 11 affected regressions and CLI
smoke passed. The staged payload passed the viewport-image and package
runtime checks, and both payload manifests matched. The installer and its
hashes are in `build-route-audit/viewport-image-package/`. The gate drives
the Qt widget picker. Native picker chrome in a normal launch,
install/uninstall and clean-machine validation remain pending.
See [viewport image validation](../validation/viewport-image/checks.txt).

To rerun the focused checks from the repository root in PowerShell:

```powershell
& planning/gui/validation/regressions.ps1 -Build build-route-audit `
    -Engine build-route-audit-native/bin/evolver-engine.exe `
    -Routes viewport-image,files,session-files,model-tree,viewport,presentation,navigation,control-help,control-ledger,research-ui,evolve-start,about `
    -Parallel 1 -Retry 0 -Out build-route-audit/viewport-image-rerun
```

## Fourth item

Evolve History shows **Running** until completion, then **Succeeded**,
**Failed** or **Cancelled** and the elapsed time. The completion boundary is
in the tooltip. An engine interruption gives pending rows an **Interrupted**
outcome. The live run indicator and History share the shell's monotonic
clock, which starts at the engine's execution-start event and includes time
spent at prompts. Prompt replies retain their command text and share the
execution's result. The cooperative Stop request stays a separate row.

The common completion callback settles History before a ready-state update
can dispatch another command. History replay, Copy command and script export
still read the exact command from the existing record.

The pinned Qt 6.8.3 and MinGW-w64 GCC 13.1.0 build, the native History
gate, CLI smoke and staged runtime checks passed. The existing
`ide-session` Where am I assertion also fails with the prior packaged GUI
and the same engine. The dedicated debugger gate passed. See
[History validation](../validation/evolve-history/checks.txt) for the route
results and hashes.

The matching installer is
`build-route-audit/evolve-history-package/SurfaceEvolver-2.70a-win64-setup.exe`.
The package report is `build.txt` in that directory. The installed product
preflight stopped because this host already has a per-user installation.
Install/uninstall and the clean-machine walkthrough remain pending.

To rerun the focused checks from the repository root in PowerShell:

```powershell
& planning/gui/validation/regressions.ps1 -Build build-route-audit `
    -Engine build-route-audit-native/bin/evolver-engine.exe `
    -Routes evolve-history,workflow,evolution,model,files,session-files,external-io,checkpoints,console,bridge,ide-session,ide-port-debugger,live-geometry,tutorial,evolve-start,actions,navigation `
    -Parallel 1 -Retry 0 -Out build-route-audit/evolve-history-rerun
```

## Fifth item

Evolve accepts one readable local `.fe` datafile or `.dmp` snapshot on the
viewport or the **Start evolving** panel. File extensions are case-insensitive.
The drop follows the shared Open workflow. At startup it supplies the file
name, and with a ready model it sends the normal `load` command. A busy engine
uses the existing Open notice. Unsupported drops leave the model and History
as they were. Design retains its CAD drop handling.

`--verify-evolve-drop DIR` sends Qt drag enter, move and drop events through
the real window with a real engine. The gate covers both extensions at startup
and with a loaded model, rejects unsupported inputs and busy drops, and
checks that reopening the saved snapshot restores the evolved energy.

The pinned Windows build, CLI smoke and staged runtime checks passed.
The drop gate passed 17/17 in both the build tree and the staged payload.
The focused batch passed 17 of 18 routes. The older `ide-session` route
reproduced its known Where am I failure at 58/59. The dedicated
`ide-port-debugger` route passed 95/95.

The matching installer is
`build-route-audit/evolve-drop-package/SurfaceEvolver-2.70a-win64-setup.exe`.
The report `build.txt` in the same directory records the package and binary
hashes. Installer SHA-256 is
`b87bfe62f3e6d5c1df7ac0899adb444e880e166ebcfb32adb6e44cd6951728b6`.
See [drop validation](../validation/evolve-drop/checks.txt) for the focused
regressions, payload checks and developer-machine preflight.

To rerun the focused checks from the repository root in PowerShell:

```powershell
& planning/gui/validation/regressions.ps1 -Build build-route-audit `
    -Engine build-route-audit-native/bin/evolver-engine.exe `
    -Routes evolve-drop,workflow,evolve-start,files,session-files,workspace-navigation,design-start,cad-import,viewport,navigation,actions,startup,bridge,evolve-history,viewport-image,about,ide-session,ide-port-debugger `
    -Parallel 1 -Retry 0 -Out build-route-audit/evolve-drop-rerun
```

## Release pass

Use a single matching candidate for the installer, recorded hashes, and the
clean-machine walkthrough. Run `packaging/windows/selftest.ps1` with that
installer on a clean Windows machine. Use the same installer for a manual
Start menu launch, Evolve file opening from File Explorer, evolution, snapshot
save and reopen. Include a rejected drop, and check the first-run controls,
About version fields, viewport image feedback and completed History rows.
Record the candidate SHA-256 and the machine and walkthrough results together.
The developer host already has a per-user installation. Its self-test stops at
the install preflight.
