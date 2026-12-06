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

None yet.
