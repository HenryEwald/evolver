# Polygon sketch operations through MCP

Catalog 1.18 adds operations to the existing atomic `design_edit` batch:

- `add_sketch` / `update_sketch`: `name`, `plane` (`xy`, `xz`, `yz`), optional
  `offset` expression, and `loops`. The first loop is the outer polygon, followed
  by hole polygons. Each loop is an array of finite numeric `[x,y]` pairs without
  a repeated closing point. Limit 128 points across the operation. Loops must be
  simple, nondegenerate and have valid disjoint interior holes.
- A feature's `sketch` resolves a unique sketch name. Extrude records also accept
  `distance`, `symmetric` and `gas_model` (`fixed_volume` / `ideal_gas`).
- `update_fluid`: resolve `name`; optionally set `density`, `tension`, `source`
  or `rename`. Material ID and ambient role remain unchanged.

Updating a sketch replaces its entire polygon definition and preserves its ID;
it does not merge old dimensions or construction geometry. An invalid operation
rolls back the entire batch. Unknown/ambiguous names, duplicate names and
nonfinite points are refused. These operations have no filesystem paths.
All Design replacements use the shared workspace and its consent/Undo rules.

`design_get` returns additive sketch summaries containing ID, name, plane and
point/entity counts. Its default output contains no sketch coordinate arrays.
For curved outlines, supply explicit chords and record geometry sensitivity;
fluid mesh refinement does not refine those chords.

Expressions such as `offset` and feature dimensions are stored as typed. The
workspace evaluates them through one evaluator, so equivalent expressions
(`2*r` and `r+r`) give the same value. Compare evaluated values, not text: a
lesson check reads `design:parameterValues.NAME` for numbers and
`design:parameters.NAME` only for the text as typed (D-255).

These are authoring operations. Generator diagnostics, disposable validation,
Apply and the applicable physics/replay gates still determine whether a document
is usable; a successful edit is not a convergence claim.
