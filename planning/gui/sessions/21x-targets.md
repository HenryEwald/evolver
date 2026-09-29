# Session 21x-targets - Named attribute assignments

Continuation split from [21x](21x.md) on 2026-09-28. The remaining
quantity, method instance and variable attribute assignment forms were
measured in [21i](../validation/21i-references/checks.txt) and explicitly
assigned to 21x. They currently appear as `roundtrip.opaque` whole blocks,
for example `hooke.modulus := 0` and `stretch.modulus := 100` in the knotty
and mylarcube read sections. Their right-hand values are typed 21i
expressions.

Objective: a typed Assignment block and dock target picker for the grammar's
quantity `target`, `modulus`, `tolerance`, `volconst`, method instance
`modulus`, and variable `pdelta`/`pscale` assignment forms. Preserve source
spelling and refuse invalid targets with the engine's error.

Gate: the named sample read sections import without a whole source-only block
for these forms; dock-built generated source matches handwritten output and
attribute values in a real engine. The manual link is reachable, earlier
routes and `V01-check-contracts.py` pass, and `git diff --check` is clean.

Copy/paste prompt: `Implement continuation 21x-targets from planning/gui/sessions/21x-targets.md. Read 21x and 21i evidence, run its real-engine gate, update coverage/status, and stop.`

## Result (2026-09-28)

The named attribute assignments are typed. `owner.attribute op value` imports
as an Assignment block that keeps the owner in `callee` and the attribute as
written in `attribute`. This covers a quantity's `target`, `modulus`,
`tolerance` or `volconst`, a method instance's `modulus`, and a variable's
`pdelta`, `pscale` or `scale`. Original bytes stay unchanged, and an edit
rewrites only the edited block. The Program dock's assignment form has a
Target picker. It offers a program variable or a named attribute, with the
owner taken from the engine's and model's quantities, method instances and
variables. The attribute list shows only what that owner's kind accepts.
Each choice has a Manual link to `quants.htm` or `datafile.htm`.

Measured on the Windows CLI and cited by the validator and the dock: a wrong
quantity attribute (`value`, `pressure`, `fixed`) or `::=` is ERROR 3372.
A method instance attribute other than `modulus`, or `::=`, is 3379. A
variable attribute other than `pdelta`/`pscale`/`scale` (including
`delta`) is 3380. `::=` on a variable attribute is 3988, and an unknown
owner is 2380. `=` is 3415, and the parser does not read it as an
assignment. Owner and attribute are case-insensitive, and spaces around
the dot are accepted.

The [real-engine gate](../validation/21x-targets/checks.txt)
(`--verify-targets`) passes 21/21. Ten attribute assignments were built only
with pickers and fields, plus a printf. Run in the active engine, they print
`21x-targets 0.75 6 0.001 0.25 4 0.02 5 0.3 3`, the same as the generated
and handwritten files in the CLI. The engine's published quantity state
holds the assigned target, tolerance, volconst and modulus. All 11 refusals
agree with the CLI. The knotty.fe read section, re-emitted canonically,
sets the same moduli as the original. The sample corpus has no source-only
block holding these forms: knotty.fe has 18 typed forms and mylarcube.fe
has 3.

[Acceptance](../validation/21x-targets-acceptance/checks.txt) passes 44/44.
The `roundtrip.opaque` source-only tally fell from 88 to 67. No coverage row
changes status: `program.variables` stays `implemented_21x` with this
evidence added. Visual authoring stays 69 of 80. V01 contracts pass
1295/1295, and the native smoke check passes. The
[53-route regression](../validation/21x-targets-regressions.txt) has zero
unexpected failures (roundtrip's 11 known checks remain). `git diff --check`
is clean.
