# PT2 full-window captures

The existing Design interaction route ran against the final PT11 GUI binary,
with a real native window exposed off desktop and NVIDIA hardware OpenGL.
Every requested factor passed 110/110 checks. These are existing workspace
controls; propellant creation and sweep controls belong to Tasks 12-16.

| Qt factor | Actual DPR | Full-window dimension preview |
| --- | --- | --- |
| 1 | 1.5 | [Capture](../../../../../build-21-gui/pt2-task11-final-scale1/design-interaction/box-dimension-preview.png) |
| 1.5 | 2.25 | [Capture](../../../../../build-21-gui/pt2-task11-final-scale15/design-interaction/box-dimension-preview.png) |
| 2 | 3 | [Capture](../../../../../build-21-gui/pt2-task11-final-scale2/design-interaction/box-dimension-preview.png) |

Each directory also contains sketch, extrusion, revolve and pinned-ring
full-window captures. Raw PNG files stay untracked in the build tree; compact
checks and measured factors/DPR are recorded beside this index. User screenshot
approval remains pending at the PT2 checkpoint.
