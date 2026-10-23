# Chapter 3 vane reconstruction spike — incomplete

The supplied thesis has been hashed and sections 3.3–3.5 read. Figures
3.9–3.14 were inspected as page images (printed/PDF pages 43–47). The source
SHA-256 is `358685ee5f87ab82e598fe98bef4cdb18732d7cbe34177bfe09226406947486c`.
Page renders and source PDF remain untracked. No vane-dependent result,
critical fill or convergence certification is claimed.

Four preliminary documents are available: `sphere-R0.1.fe`,
`sphere-R4.5.fe`, `sphere-R9.fe` and `capsule-R4.5.fe`. Their radii and material inputs
come from the task card and A-01. Each contains an embedded Design document;
open it with MCP `design_open` to inspect or change it. Initial liquid fill,
seed, mesh and schedule choices are recorded in A-04, not inferred from a plot.
The capsule has straight length 2R and hemispherical ends, as specified in
§3.3.4 p37/Fig. 3.4. Its separate bootstrap input and exact MCP operations
are in `data/inputs/task46-capsule-*`; A-05 records inherited seed/schedule
choices. Horizontal cases must rotate the tank relative to the radial field.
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
| Four simple vanes over 70% length | Zero-thickness Plate obstacle, four copies | §3.5.1 p44/Fig. 3.10 shows finite straight outlines. Exact tips and centering are undimensioned. Current generator requires one rectangular opening clipped by the tank; arbitrary finite axial blades with passages beyond both ends are unsupported. |
| Full vane at 0.9R bottom offset | DomedTank, zero-contact-angle wall handling | §3.5.2 pp44–45/Fig. 3.11 shows curved upper and inset lower ends; prose calls the offset axial. Curved openings exceed the rectangular-window restriction; interpolation is undimensioned. No rectangular substitute is called a replica. |
| Asymmetric horizontal capsule vanes | DomedTank and radial zero Plate | §3.5.3 pp46–47/Figs. 3.12–3.14 show unequal X-Z/Y-Z profiles with curved ends. Generator accepts one obstacle and repeats one profile; unequal profiles are unsupported. Exact offsets and curvature need assumptions when reconstructible. |

The template requires dimensionless units, one fixed-volume annular Gas
Extrude, one DomedTank and one zero Plate, with one common rectangular
opening. See `gui/fluid/zerovanegen.cpp` feature-count checks and
`gui/fluid/vaneset.cpp` rectangular-opening validation. A private MCP
capability probe adding an unequal second zero Plate returned:

> Zero (vane): Unequal second vane: use one fixed-volume Gas Extrude, one DomedTank and one Zero obstacle; suppress other physical features

The exact call/response is in `build-mcp-gui/task-46-resume/calls.jsonl`
and `unsupported.txt`. The failing draft was not saved as a usable model.
Discrepancy D-05 records the limitation. The smallest next step is a separate
product task adding bounded axial blades, curved openings and independently
specified profiles, with authoring interfaces and real-engine geometry and
physics gates. The campaign card forbids implementing those features here.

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

The three spheres previously passed generator diagnostics, disposable validation
and live apply. This resume's new capsule passes those checks, and all four
files pass fresh native CLI loading. Capsule generation warns that `0.4*R`
exceeds the smallest face and uses 1.78583 instead; this is not a certified
campaign mesh. Loading a file does not
establish convergence, mesh independence, numerical agreement with the thesis,
or a passing replication gate. Task 46 remains incomplete until the missing
variants can be built. No gate is relaxed to work around D-05.

The PDF blocker is resolved. MathWorks MATLAB MCP Server v0.15.0 was
downloaded from the official repository and its release digest verified.
A real MCP environment call returned MATLAB release2025b; both required
file/test tool interfaces are available. No persistent client configuration
or toolbox installation was performed. No MATLAB replication script was run.
The Task 43 isolation finding is resolved and checkpoint C was approved;
checkpoint D is not approved.
