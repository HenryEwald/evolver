# Design interaction capture packet

Captured 2026-10-11 from the current D-179 binary, SHA-256
`ccd730f04f98fb418e5cfba90b9801e7c18343fb82797f37b6c85505ba2a7544`.

Each link is an unchanged native PNG. **Original** is the QWidget capture;
**composited** replaces the viewport region with its hardware OpenGL framebuffer,
including production annotations. No image was resized or retouched in this packet.
Each scale directory has `checks.txt` and `provenance.json` recording source paths,
byte sizes and SHA-256 hashes; all 42 copies matched their sources.

Requested Qt factors 1/1.5/2 produce actual DPR 1.5/2.25/3 on this Windows
150-percent display. Actual DPR 1 was NOT RUN. Every capture uses the NVIDIA
GeForce RTX 4080 SUPER hardware renderer, real engine and exposed off-desktop
window. The gate pins Legacy presentation for its pixel probes.

These are local authoring states before Apply; the status bar belongs to the
previously loaded cube engine model. No solve or physics acceptance is implied.
The selection highlighting in the command previews is intentional.

| State | Factor 1 (DPR 1.5) | Factor 1.5 (DPR 2.25) | Factor 2 (DPR 3) |
| --- | --- | --- | --- |
| Box width arrow | [original](scale-1/box-dimension-preview.png) / [composited](scale-1/box-dimension-preview-composited.png) | [original](scale-1.5/box-dimension-preview.png) / [composited](scale-1.5/box-dimension-preview-composited.png) | [original](scale-2/box-dimension-preview.png) / [composited](scale-2/box-dimension-preview-composited.png) |
| Sketch on a clicked box face | [original](scale-1/face-sketch-edit.png) / [composited](scale-1/face-sketch-edit-composited.png) | [original](scale-1.5/face-sketch-edit.png) / [composited](scale-1.5/face-sketch-edit-composited.png) | [original](scale-2/face-sketch-edit.png) / [composited](scale-2/face-sketch-edit-composited.png) |
| Finished sketch in 3D | [original](scale-1/finished-sketch-3d.png) / [composited](scale-1/finished-sketch-3d-composited.png) | [original](scale-1.5/finished-sketch-3d.png) / [composited](scale-1.5/finished-sketch-3d-composited.png) | [original](scale-2/finished-sketch-3d.png) / [composited](scale-2/finished-sketch-3d-composited.png) |
| Extrude arrow looking normal to the sketch | [original](scale-1/extrude-end-on.png) / [composited](scale-1/extrude-end-on-composited.png) | [original](scale-1.5/extrude-end-on.png) / [composited](scale-1.5/extrude-end-on-composited.png) | [original](scale-2/extrude-end-on.png) / [composited](scale-2/extrude-end-on-composited.png) |
| Extrude distance preview | [original](scale-1/extrude-arrow.png) / [composited](scale-1/extrude-arrow-composited.png) | [original](scale-1.5/extrude-arrow.png) / [composited](scale-1.5/extrude-arrow-composited.png) | [original](scale-2/extrude-arrow.png) / [composited](scale-2/extrude-arrow-composited.png) |
| Revolve angle preview | [original](scale-1/revolve-arrow.png) / [composited](scale-1/revolve-arrow-composited.png) | [original](scale-1.5/revolve-arrow.png) / [composited](scale-1.5/revolve-arrow-composited.png) | [original](scale-2/revolve-arrow.png) / [composited](scale-2/revolve-arrow-composited.png) |
| Existing Move arrow on an edge-only ring | [original](scale-1/pinned-ring-move.png) / [composited](scale-1/pinned-ring-move-composited.png) | [original](scale-1.5/pinned-ring-move.png) / [composited](scale-1.5/pinned-ring-move-composited.png) | [original](scale-2/pinned-ring-move.png) / [composited](scale-2/pinned-ring-move-composited.png) |

[Measured checks and limitations](../checks.txt). R7's full final branch check remains pending.

