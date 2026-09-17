# GUI architecture decisions

This log records product decisions separately from implementation assumptions. A
later phase may supersede an entry only with concrete incompatibility evidence or
a new user decision.

| ID | Status | Decision | Rationale and consequence |
| --- | --- | --- | --- |
| D-001 | Accepted | The first release is a native Windows desktop application. | The installed application must not require WSL. The existing Unix CLI remains supported. Native engine feasibility is phase 02's gate. |
| D-002 | Accepted | Use Qt 6 Widgets and C++ for GUI code under `gui/`. | Qt is optional for CLI builds. The exact Qt release and compiler are deliberately deferred to phase 03 after phase 02 selects an engine toolchain from evidence. |
| D-003 | Accepted | Run the legacy C engine in an isolated process. | C recovery jumps never cross C++ lifetimes. GUI and engine communicate through a versioned local protocol; the engine remains numerical authority. |
| D-004 | Accepted | Integrate a command console and an embedded viewport in one workspace. | Typed commands and graphical actions use one executor and one model state. GLUT is not embedded. |
| D-005 | Accepted | Full scope includes a visual model builder. | Source-only editing does not close declaration/model-construction coverage. Stable authoring IDs remain distinct from runtime element IDs. |
| D-006 | Accepted | Visual programs use structured blocks and visual expressions synchronized with source. | Evolver remains execution authority. Invalid text retains the last valid visual representation and is never overwritten. |
| D-007 | Working assumption; not approved | Use a dockable scientific-desktop layout with console, model tree, inspector, task panels, and toolbars. | Phase 03 builds a reviewable shell. This is not recorded as an accepted user decision. |
| D-008 | Architecture baseline | The engine owns runtime truth; GUI edits become engine commands and state is reconciled at safe boundaries. | No parallel GUI simulation model and no state-changing polling commands. Conservative full invalidation is acceptable initially. |
| D-009 | Architecture baseline | Preserve stdout and stderr as transcript channels separate from structured protocol framing. | Direct writes, pipes, and redirection cannot corrupt control messages. Ordering between independently captured streams is not claimed. |
| D-010 | Architecture baseline | Do not promise generic simulation Undo. | Later checkpoints cover only measured dump/reload fidelity. External side effects and partial mutations remain explicit. Author-document undo is separate. |
| D-011 | Architecture baseline | Use typed, oriented engine IDs plus model generation and revision in selections. | Reloads/topology changes cannot silently retarget stale selections; synthetic rendered vertices are not editable identities. |
| D-012 | Architecture baseline | Publish only complete immutable state and geometry snapshots. | Snapshot generation occurs at interpreter-safe boundaries; incomplete/recovered captures are discarded. |
| D-013 | Selected in phase 02 | Build the isolated native C engine with TDM-GCC 10.3.0/MinGW Makefiles and `EVOLVER_HEADLESS=ON`. | This toolchain passed the real native gate. The engine remains a separate process, so phase 03 may select a different Qt ABI. Revisit the engine compiler only with measured incompatibility or packaging evidence. |

## Phase-03 selections and remaining work

- D-014 (selected in phase 03): pin GUI Qt **6.8.3 win64_mingw** and Qt's
  MinGW-w64 **GCC 13.1.0** kit. Native hardware GL/docking/focus/DPI checks pass.
  The C engine retains D-013's TDM-GCC compiler and separate cache/process.
  Root build options default to CLI on / GUI off; GUI-only builds disable CLI.
- D-015 (implementation assumption): model tree left, inspector right, console
  bottom, central QOpenGLWidget. Qt title widgets provide consistent Float/Dock,
  Close and mouse docking in both states. Cap initial size to the work area at
  high scaling. D-007 remains an assumption, not user approval of the screenshot.
- Phase 04 completed the serialization/transport selection and froze protocol v1.

## Phase-04 protocol selections

- D-016 (selected in phase 04): protocol v1 uses a 12-byte big-endian header,
  strict UTF-8 JSON control and bounded binary snapshot chunks on a private
  loopback TCP socket. stdout/stderr remain separately drained transcripts.
  This preserves D-003/D-009 and permits native C Winsock2 without Qt linkage.
  Envelope/shape is in [protocol.md](protocol.md) and
  [schema.json](../../gui/protocol/schema.json). Any incompatible change needs
  a new negotiated major and adversarial gate before panel work.
- D-017 (selected in phase 04): vendor unchanged **cJSON 1.7.19**, MIT license,
  with a C wrapper enforcing strict syntax, Unicode, resource and shape checks.
  Recorded hashes/license are in [vendor manifest](../../gui/protocol/vendor/README.md).
  No Python runtime or C++ interpreter is added to the shipped C engine.
- D-018 (scheduling contract): one pending input assembly, no command backlog
  during execution/prompts; cancellation bypasses that queue through a
  synchronized owner mailbox. Completion occurs at the declared safe boundary.
  Disconnect invalidates the session; recovery spawns a fresh session and never
  silently replays partially executed commands. Numerical rollback is not claimed.
- Transport gate passes on the selected native engine compiler and WSL. Mock
  cancellation and opaque geometry only test protocol behavior. Real lifecycle
  is phase 05, nested input/recovery/Stop phase 06, state payload phase 07 and
  primitive coordinate/layout fidelity phase 08. D-007 remains the dockable
  working assumption; accepted platform/framework/authoring decisions persist.

## Phase-05 bridge implementation

- D-019 (measured native repair): TDM-GCC Win64 LOAD crashes in Windows
  `RtlVirtualUnwind` when longjmp returns to main; the same input crashes the
  unbridged CLI with 0xC0000005. Main's MinGW Win64 C setjmp targets now use
  `_setjmp(buf, NULL)`, the kit's register-restore variant. C++ is excluded and
  all intervening interpreter/recovery frames remain C. Before/after diagnostics
  and successful CLI/engine load are retained in phase-05 evidence.
- D-020 (implementation detail within frozen v1): bridge input remains in the
  legacy prompt/getstring/MOREIN/file-stack machinery. One assembled submission
  retains its execution ID across source lines; only the outer stdin boundary
  finishes it. Qt sends bounded UTF-8 chunks and rejects busy input visibly.
  State invalidation is conservative; real values are demonstrated through
  ordinary interpreter reports pending phase-07 property contracts.
- D-021 (encoding scope): isolated Windows engine argv, fopen, wildcard search
  and EVOLVERPATH use wide Windows APIs with UTF-8 bridge strings. Normalize GUI
  search directories to native separators to avoid the legacy mixed-slash
  basename lookup defect. CLI codepage semantics and other legacy OS APIs are
  preserved. This is not a blanket Unicode port of shell/export APIs.
- D-022 (lifecycle detail): drain structured control through EOF and separately
  await QProcess exit before deciding clean shutdown. Owner-originated q exit
  declares STOPPED; requested shutdown also acknowledges. Windows kill-on-close
  job assignment is mandatory, with an actual parent-kill/child-exit check.
  No reconnect/replay is implemented. Phase 06 retains the complete recovery UI
  and cooperative Stop scope. D-007's dockable layout remains an assumption.

## Phase-06 implementation decisions

- D-023 (recovery): a recoverable error inside a nested interpreter prompt
  aborts the active bridge execution to the outer C recovery target. The legacy
  error cleanup resets its evaluation frame, so resuming the nested frame is
  invalid; a native syntax-error reproduction crashed before this repair.
  Unconsumed source/prompt replies are discarded. The next command is accepted
  after the structured error completion. Existing CLI behavior is preserved.
- D-024 (Stop): cancellation is a synchronized receiver-to-owner mailbox.
  The owner observes it before the next complete iteration or while waiting
  for prompt input, acknowledges observation, then publishes cancelled
  completion. A command without such a safe check can be explicitly force
  terminated after 10 seconds. Force termination marks the session failed;
  restart launches a fresh isolated worker without replaying partial work.
