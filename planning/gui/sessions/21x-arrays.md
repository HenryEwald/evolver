# Session 21x-arrays - Array closure

Continuation split from [21x](21x.md) on 2026-09-28 under its one-family
scope bound. Coverage row: `program.arrays`.

Evidence: [21x acceptance](../validation/21x-acceptance/source-only-tally.csv)
still finds 79 source-only blocks on this row. Most are `define <element>
attribute name type[dims]` in sample read sections; four `define constraint`
forms are currently classified here and need the correct typed owner. The
former [V11a](V11a.md) card lists the other unclosed cases.

Objective: visual and imported array declarations including element extra
attributes, array initializers in a datafile header, whole-array arithmetic,
print slices and supported array datatypes. Measure engine refusals for other
datatypes and record them explicitly. Preserve the V11 bindings and AuthorIds.

Gate: no `program.arrays` source-only block or node in the V11a fixtures or
sample corpus, or a smaller card names the measured remainder. Dock gestures
generate each supported form without raw Evolver syntax. Generated and
handwritten fixtures have identical real-engine output, array contents and
errors, including a datafile-header initializer and a print slice. The row is
`implemented_21x_arrays`, its manual links work, `--verify-acceptance` and
earlier routes pass, `V01-check-contracts.py` passes and `git diff --check` is
clean.

Copy/paste prompt: `Implement continuation 21x-arrays from planning/gui/sessions/21x-arrays.md. Read 21x and V11a, run the real-engine array gate, update coverage/status, and stop.`

## Result (2026-09-28)

The read-section and sample-corpus array gap is closed. `define <element>
attribute name type[dims]` imports as a typed Program block, has dock fields
and a working Manual link, and keeps its AuthorId through Undo and Redo.
The four `define constraint` forms are typed constraint blocks. The
[acceptance corpus](../validation/21x-arrays-acceptance/checks.txt) passes
44/44: `program.arrays` source-only entries fell from 79 to 0, and
`data.constraints` has none. Whole-array scalar multiplication in the
[real-engine gate](../validation/21x-arrays/checks.txt) prints the same
`array 4 6` and `array sum 6 9` for handwritten and generated text. The gate passes 18/18,
including engine probes for a header initializer, a print slice and
unsupported datatypes.

Measured on the Windows CLI: `print a[1]` for a 2-D array is ERROR 3268;
`define words string[2]` reads but assigning text to an element is a syntax
error and printing the array is ERROR 3667; `define typedvalues edge[2]`
is a syntax error. Array addition succeeds; direct `array * array` is a
syntax error despite the manual example, so the author guides users to
the typed `matrix_multiply` command. A datafile-header initializer reads
`{4,5}` as `4 5` in the engine.

The datafile-header initializer still lacks a typed model authoring form.
It is split to [21x-array-headers](21x-array-headers.md), and the row remains
`partial_21x_arrays` until that card passes. The original gate's
generated-header requirement and `implemented_21x_arrays` status are not
claimed here.

V01 contracts pass 1295/1295 and the native smoke check passes. The
[52-route regression](../validation/21x-arrays-regressions.txt) has zero
unexpected failures (roundtrip's 11 known checks remain). After adding the
measured array-product diagnostic, [programs, roundtrip and arrays](../validation/21x-arrays-targeted-rerun.txt)
were rerun on the final build with zero unexpected failures. `git diff --check`
is clean.
