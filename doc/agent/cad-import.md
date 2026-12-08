# CAD import into Design

## What a reference is

`design_import` reads an STL, OBJ, PLY, STEP or IGES file and adds it to the
design as a reference body: a mesh with recognised faces (plane, cylinder,
cone, sphere, torus or freeform). A reference is never generated and never
reaches the engine. Only features converted from it are part of the study.
Pass the file's length `units` (default mm) and the file axis that becomes
`+z` (`up`, default `+z`). STEP and IGES need the optional CAD import
component (`evolver-cadimport`); without it the tool refuses those files.

## Reading faces

`reference_faces` lists each recognised face with its index, surface type,
point, axis and radii in design length units, the fit residual and the area.
A freeform face has no exact surface and cannot be converted. Use the GUI's
Fit as... to refit one as a primitive if the source is known to be one.

## Converting

`design_convert` with `faces` turns the listed faces into Patch features in
one edit: `target` Wall (exact surface), Constraint, Pinned edge or Plate
obstacle (two parallel planes). Give `contact_angle` (degrees) to set the
angle of a new wall for every liquid. Without `faces` the whole body becomes
one wall: an axisymmetric part a profile sketch and a Revolve wall, a
prismatic one a section sketch and an Extrude Tube wall; the `report` gives
the class, the fit and the faces left for face conversion. Check the result
with `design_get` and the generator diagnostics before `design_apply`.

## Modify operations

`design_edit` accepts `{"op": "modify", "command": ..., "feature": name,
"values": {...}}` with the Design dialog's field keys and choice labels:

- `combine`: `operation` Join, Cut or Intersect; `target` (another feature's
  name); `rim` Seal, Pinned edge or Bore as wall for a Cut through a wall.
- `pattern`: `pattern` Linear, Circular or Mirror; `count`, `dx`, `dy`, `dz`
  (linear), `axis` X, Y or Z and `angle` in degrees (circular), `axis` XY, XZ
  or YZ and `offset` (mirror). Copies follow later edits of the source.
- `split`: `plane` XY, XZ or YZ; `offset`; `keep` Positive side, Negative side
  or Both sides. The cut face is marked for a symmetry study. Curved faces
  are cut only across their axis.
- `offset_face`: `distance` along the outward normal and `name`, for a Patch.

Refusals name the feature and the reason; a refused op changes nothing.

## Re-import

Converted features keep a link to their reference face. When the source
file changes, the desktop shows a banner and a review of each linked value
(now and in the file); values edited by hand since import are kept. There is
no MCP re-import tool: ask the user to review the change in the GUI.
