# Fix ledger

Tools, controls and features found non-functional or unusable, recorded for
a later session (D-258). Agents add entries with the MCP tool
`issue_record` or, while working in the repository, by editing this file.
Users add entries with Report broken on a control's help card. Recording
does not mean fixing in the same session. Each agent session lists the
entries it added under "Recorded for fixing" in its session summary.

The next session reads the open entries first. A fix sets `Status` to
`fixed` and adds the commit and the validation link.

Open rows of the UI sweep stay in
[validation/ui-sweep/bugs.md](validation/ui-sweep/bugs.md) and are not
copied here.

## Entry format

```
### FIX-nnn: <control or tool id>: <one-line symptom>

- Date: YYYY-MM-DD
- Build: <executable and build date or commit>
- Kind: broken | unusable | wrong-doc
- Tried: <what was done, exact command or clicks>
- Observed: <what happened, with exact error text>
- Expected: <what should happen, and the source that says so>
- Workaround: <what was used instead, or none>
- Session: <agent session or "user">
- Status: open | fixed (<commit>, <validation link>)
```

## Entries

### FIX-001: generator (Cylindrical tank): rotation round-off written into constraint formulas

- Date: 2026-12-06
- Build: evolver-gui-unit, Linux scratch harness, branch cad-import (D-259 Task 8)
- Kind: broken
- Tried: generate `09-tank-ring.fe` and run `g 200` with the CLI (`gui/tests/test_cadgate1.cpp`, raw template run)
- Observed: `constraint 1 convex formula: 0*x+1*y+6.123233995736766e-17*z=...` (cos 90 degrees); the same datafile with that coefficient written as 0 ends `g 200` at energy 1.6079892709 instead of 1.6044707226 (0.22 percent), because this start is unstable
- Expected: a rotation by a multiple of 90 degrees writes exact 0 and 1 coefficients, so the datafile does not depend on floating-point round-off
- Workaround: G-CAD1 writes coefficients below 1e-15 as 0 in both datafiles before the engine runs
- Session: D-259 cad-import session
- Status: open
