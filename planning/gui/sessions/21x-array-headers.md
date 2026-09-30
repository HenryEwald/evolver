# Session 21x-array-headers - Datafile header array initializers

Continuation split from [21x-arrays](21x-arrays.md) on 2026-09-28. Coverage
row: `program.arrays`.

The 21x-arrays real-engine gate proves `define headerprobe real[2] = {4,5}`
in a datafile header loads and its two entries print `4 5`. Header array
declarations and nested initializers have no typed model authoring form yet.
They are outside the read-section Program dock, whose array declarations and
sample corpus are typed. This is the measured remainder of the 21x-arrays
one-family scope.

Objective: import, edit and visually create header arrays with real and
integer dimensions and nested brace initializers, including partial
initializers whose missing values the engine sets to zero. Preserve original
bytes for unchanged declarations and AuthorIds across edits and Undo.

Gate: a dock-generated header initializer and a handwritten one load in
separate real engines with identical entries and errors. Editing one value
preserves unrelated bytes. A header initializer imports with no source-only
region, its Manual link works, `--verify-acceptance` and prior routes pass,
and `program.arrays` becomes `implemented_21x_arrays`.

Copy/paste prompt: `Implement continuation 21x-array-headers from planning/gui/sessions/21x-array-headers.md. Run a real-engine header initializer gate, update coverage/status, and stop.`

## Result (2026-09-29)

Header real and integer arrays now import as typed declarations with their
initializer text and AuthorIds. The Declarations dock has a dimension and
index-value grid; it emits nested braces and omits trailing blank values so
the engine initializes them to zero. A changed initializer patches its linked
bytes while the rest of the datafile stays byte-identical. Undo and Redo keep
the declaration's AuthorId. The local Manual button opens `syntax.htm#arrays`.

The [real-engine gate](../validation/21x-array-headers/checks.txt) passes
27/27. Handwritten and dock-generated files load in separate CLI engines and
both print `hdr 4 5 6 0 7 0` without errors. Both imports have no source-only
region. [Acceptance](../validation/21x-array-headers-acceptance/checks.txt)
passes 47/47 with no `program.arrays` source-only entry. The row is
`implemented_21x_arrays` and visual authoring is 78/80. Native smoke and V01
contracts (1303/1303) pass.
The [56-route regression](../validation/21x-array-headers-regressions.txt)
has zero unexpected failures; roundtrip retains its 11 known CRLF-worktree
checks. The source route passed with a short evidence path after a long path
made its nested-file readiness check fail. `git diff --check` is clean.
