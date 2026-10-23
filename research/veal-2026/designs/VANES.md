# Chapter 3 vane reconstruction spike — incomplete

Task 46 is blocked on the thesis PDF. No vane reconstruction, capsule geometry,
critical fill, convergence certification or replication result is claimed here.
The source manifest hash remains null. The required sections 3.3–3.5 and
Figures 3.9–3.14 have not been inspected.

Three preliminary spherical documents are available: `sphere-R0.1.fe`,
`sphere-R4.5.fe` and `sphere-R9.fe`. Their radii and physical material inputs
come from the task card and A-01. Each contains an embedded Design document;
open it with MCP `design_open` to inspect or change it. Initial liquid fill,
seed, mesh and schedule choices are recorded in A-04, not inferred from a plot.
Both coefficient variants remain required in the campaign. No solve or
critical-fill result has been entered in the target results or run ledger.

## Existing feature evidence

The live MCP template `15-zero-vane-tank` reports:

- `Tank`: DomedTank wall; radius RD, cylindrical length L, two dome aspects
  `dome_aspect`, display wall `0.05*RD`.
- `Vanes`: Plate obstacle, `thickness: zero`, `copies: 4`, `profile_index: 0`.
- `Gas`: Extrude gas feature using the existing sketch/zero-vane machinery.

These are existing template capabilities, not a reconstruction of the thesis.
The generated `.fe` header is authoring output, not a source for thesis dimensions.
The live template inspection is retained in
`build-mcp-gui/task-46-inspect/design_get.json`.

## Required reconstructions still open

| Requested variant | Existing feature to investigate | Missing evidence |
| --- | --- | --- |
| Four simple vanes over 70% length | Zero-thickness Plate obstacle, four copies, sketch profile | Exact endpoints, azimuth and wall/profile intersections from the figures |
| Full vane at 0.9R offset | Existing profile placement and zero-vane obstacle constraints | Definition and direction of the offset and end geometry |
| Asymmetric horizontal capsule vanes | Existing DomedTank, sketches and per-feature placements | Capsule straight length/dome geometry, asymmetry and orientation |

No missing product feature is silently implemented in this campaign. If the
figures require unsupported intersections or vane connectivity, record a follow-up
with the precise figure evidence before modeling it.

## Authoring interface ruling

`design_edit` can add a material but cannot change the existing ambient material.
The spherical bootstrap inputs therefore use the existing
`session_open({design: <JSON path>})` reader to import explicit LOX/Gas material
inputs. All geometry, units, acceleration, contact angle and schedule changes,
and the generated `.fe` saves, were then made through MCP tools. This changes
research data only; no product code was patched. The input documents and exact
MCP operations are recorded under `data/inputs/task46-*`.

## Validation limits and next step

All three preliminary files passed generator diagnostics, sandboxed disposable
validation, real session apply and fresh CLI parsing. Loading a file does not
establish convergence, mesh independence, numerical agreement with the thesis,
or a passing replication gate. The next step is to provide the actual PDF,
hash it, inspect the specified page images and reconstruct the missing variants.
The separate Task 43 GUI isolation finding remains deferred to the next session.
