# PT2 full-window captures

Current V12 GUI: SHA256
`5792A361E6EA4059A9975E1987F591C410DF99D41647040736F5DCCEDBC181B0`.
Fluid-results passes163/163 and Design-interaction110/110 at each factor,
819 checks total, exits0 without retries, native NVIDIA OpenGL. Compact
checks are in `../v12/`. Physics/checkpoint approval remains pending.

| Qt factor | Actual DPR | V12 full-window dimension preview |
| --- | --- | --- |
| 1 | 1.5 | [Capture](../../../../../build-21-gui/pt2-task11-v12-scale1/design-interaction/box-dimension-preview.png) |
| 1.5 | 2.25 | [Capture](../../../../../build-21-gui/pt2-task11-v12-scale15/design-interaction/box-dimension-preview.png) |
| 2 | 3 | [Capture](../../../../../build-21-gui/pt2-task11-v12-scale2/design-interaction/box-dimension-preview.png) |

## Earlier V11 captures

V11 GUI: SHA256
`F94EE49C81D10736F87C0AFC476580316F137F9F72C13A55F49072E5477F612A`.
Fluid-results passes 163/163 and Design-interaction 110/110 at each factor,
819 checks total, all exits 0 with no retries. The windows were exposed off
desktop on native NVIDIA OpenGL. Compact checks are in `../v11/`.
Physics acceptance and user screenshot approval remain pending.

| Qt factor | Actual DPR | V11 full-window dimension preview |
| --- | --- | --- |
| 1 | 1.5 | [Capture](../../../../../build-21-gui/pt2-task11-v11-scale1/design-interaction/box-dimension-preview.png) |
| 1.5 | 2.25 | [Capture](../../../../../build-21-gui/pt2-task11-v11-scale15/design-interaction/box-dimension-preview.png) |
| 2 | 3 | [Capture](../../../../../build-21-gui/pt2-task11-v11-scale2/design-interaction/box-dimension-preview.png) |

## Historical committed P11 captures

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
