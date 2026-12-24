# SE-FIT D4 fixtures

Original datafiles for card D4 of [the plan](../../SE-FIT-PLAN.md). Each header defines the
contact constraints, corner support, length scale, orientation and Bond number. The numbers
measured with them are in [checks.txt](../../validation/se-fit-3/checks.txt).

| | `edge-drop.fe` | `junction-bubble.fe` |
|---|---|---|
| Body | liquid drop on a flat face, held at its straight edge | gas bubble in a stepped rectangular channel full of liquid |
| Source | none | Geile et al., NIP29 (2013), figures 8 to 10 (S6) |
| Length scale L | cube root of the drop volume | half the lower channel width |
| Bo | (drop - gas density) g L^2 / sigma | (liquid - gas density) g L^2 / sigma |
| phi = 0 | gravity presses the drop on the face | gravity points down the channel |
| phi > 0 | gravity turns towards the edge, +x | gravity turns towards +x, so buoyancy pushes the bubble under the ledge |
| Contact | angle theta on the face; pinned where the line touches the edge | perfectly wetting liquid; walls are one-sided |
| Corner support | sharp edge, held for theta <= psi <= theta + 90 | solid edges rounded with radius rc |
| Searched | Bo at a fixed volume | bubble volume at a fixed Bo |
| Measured event | largest edge angle psi reaches theta + 90 | volume centroid rises above the ledge |
| Check | `check-edge-drop.py` | `check-junction-bubble.py` |

Both hold one half of a surface that is symmetric in y.

Not supported:
- What happens after either event. The side face of the drop's solid is not modelled.
- A sharp solid edge under the bubble: rc must be positive and the edge mesh at most rc/3.
- Contact angles other than 0 for the bubble, and contact angle hysteresis in both.
- The Design workspace has no stepped channel, so these are datafiles, not Design documents, and
  Limit search and Study family (Screens 04 to 06) cannot run them. The checks write the same
  `family.csv` columns as Study family.
