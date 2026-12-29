# Surface Evolver final release relay

Status: Ready to run. Suggested relay name is `final-release`.

Copy the text below into the relay goal.

---

Prepare Surface Evolver 2.70a for final release. Diagnose defects, implement focused fixes, add regression coverage and verify the actual Windows distribution. Carry the work across sessions until you can give a defensible GO or NO-GO for a specific candidate. Planning alone does not complete this goal. Leave publication, signing, tagging, pushing and installation to the release owner.

## Start and resume

Follow the relay driver's handoff and completion conventions. Run `tools/development/session-start.ps1` first on Windows. Read the relay handoff, root and applicable directory AGENTS.md files, `planning/development/WORKFLOW.md`, the remaining issues, GUI status, fix ledger and `planning/gui/release-index.md`. Check current decisions and the release receipt procedure. Treat previous passes, failures and issue counts as leads. Verify what actually reached this branch.

Record the target branch, HEAD, local changes, active worktrees, owners, toolchains and build directories. Preserve user edits and frozen baselines. Coordinate overlapping engine, GUI and automation work through their owners. Flag intended changes missing from the candidate. Never silently merge another relay or certify unintegrated work.

On the first pass, build a compact queue from current evidence. Track each risk, reproduction, severity, owner, status and proof. Inventory required checks and shipped components against current packaging, including MCP if shipped. Establish a fresh baseline with CLI smoke, engine startup and a real GUI load, evolve, save and reopen cycle. Start investigating the highest-impact failure in this session.

## Diagnose and repair

Prioritize silent numerical errors, data loss, crashes, hangs and failures to build, install or launch. Then address broken workflows, compatibility and significant performance regressions. Check beyond the ledger. Exercise these boundaries with representative samples and failure cases.

- Compare CLI and engine results under identical commands and settings. Check energy, volume, constraint residuals, topology, orientation, convergence, dump/reload and threaded determinism against known answers or trusted baselines. Include a constrained fluid case.
- Test invalid input followed by valid work, model replacement, cancellation and engine failure recovery. Verify protocol compatibility, dispatcher use and agreement between displayed and engine state.
- Exercise editing, viewport selection, undo, save/reopen and export in real windows. Check that failed operations preserve the model and existing files.
- Stage the distribution locally. Check runtime dependencies, examples, documentation, version strings, package contents and installer metadata. Launch staged tools from an unrelated directory with EVOLVERPATH unset. Check paths containing spaces and confirm no dependency on the checkout.

For each defect, capture the smallest failing case, expected result and its basis, observed output and exact build. Distinguish product, harness and environment faults. Trace the cause, add a failing regression where practical, fix it and rerun the reproduction plus a neighboring case. Follow all change-specific checks in AGENTS.md. Inspect `tools/regression/check.ps1 -Plan` and run affected real-window routes. Report numerical deltas and justified tolerances. Preserve assertions and investigate intermittent failures even when a retry passes.

Work one cause at a time. Avoid unrelated redesigns and feature additions. When blocked, record the exact diagnostic, owner and next action, then continue independent work. At each session close run `git diff --check`, layout checks for new or moved files and `tools/development/session-close.ps1`. Update the relay handoff with candidate identity, completed work, evidence paths, outstanding risks and the next exact command. Keep raw output in ignored build trees and compact evidence under the appropriate planning area's validation directory.

## Certify and finish

Once fixes are integrated, rebuild from identified clean source using the pinned kits. Stage one candidate and record source revision, build settings, artifact paths and SHA-256 hashes. Run the full applicable release matrix from the current inventory, including CLI, numerical, engine, GUI unit and real-window checks, shipped integrations and packaging checks. Reconcile every required check against the receipt. Apply documented waivers only within their accepted scope. If binaries change, invalidate their earlier certification and repeat the required checks on the replacement candidate.

Deliver a concise release report with the candidate identity, fixes and regression proofs, pass/fail/blocked/waived counts, evidence links, unresolved issues and their user impact. Update the release index for the evaluated candidate while preserving historical evidence.

Give GO only when all mandatory gates pass or have applicable documented waivers, no release blocker remains and residual risks are explicitly accounted for. Otherwise give NO-GO with exact actions needed to clear each blocker. End blocked only after exhausting independent work. Never claim an unrun check passed or a release was published.
