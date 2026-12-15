# D-275 Phase 5 gate captures

Row captures of every Settings row with a visual indicator (Tasks 20 and 21),
in light and dark, with Motion Full and with Motion Off. Taken by the
`settings` route (`--verify-settings`) on `fe/cube.fe` at commit
"settings: Task 22 hover preview".

Files: `preview-<row>-<light|dark>.png` (Motion Full, caught mid-animation
where the indicator animates) and `preview-<row>-<light|dark>-off.png`
(Motion Off: animated sketches show their finished drawing).

Rows: theme, display significant digits, motion, viewport visual style,
mouse preset, and the nine solver sketches (conjugate gradient, Ribiere,
check increase, area normalization, jiggle, Runge-Kutta, diffusion, autopop,
autochop).

Review asked at this gate: approve the previews, and say which solver sketch,
if any, is misleading (plan Task 21: rewrite it).

Hover preview (Task 22) has no capture: the route checks it numerically
(hovering the wireframe choice changes the viewport style and leaves the
store unchanged; leaving restores it).
