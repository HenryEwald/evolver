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
