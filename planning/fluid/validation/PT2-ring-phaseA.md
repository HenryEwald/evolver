# PT2 ring -- Phase A CLI results (2026-10-15)

**Outcome, 2026-10-16:** Phase A was accepted by user decision on the V25c
model with several seeds (D-205): see [the V25 results](PT2-ring-phaseA-V25-results.md).
The V16/V17 ring-only results below remain failed history.

Later CLI investigation: [V18–V24 mesh/stability follow-up](PT2-ring-phaseA-V18-followup.md).
It preserves the failed histories below and does not accept Phase A.

**FAIL / NOT ACCEPTED.** Experimental hand reference only. No Phase B/C,
GUI/src/bridge changes or commit. All centroid spans below include failed
meshes and are observations, **not accepted equilibrium ranges**.

Source geometry: [Adobe Scan Oct 11, 2026.pdf](<C:/Users/Henry/Downloads/Adobe Scan Oct 11, 2026.pdf>),
p. 1: vent vanes occupy the topmost 30% of a 2:1 elliptic dome. Thus BB=0.5,
UVH=(1-0.30)*BB=0.35 and HC+UVH=0.95. This is a geometric inference, not
an observed class parameter declaration. The PDF is not copied into the repo.
PDF SHA256: `5cd111f7c6ff36f39340d08e6330ac510b8dfe4add7f160af97ec34e3a4eb779`.

Model: [vanetank-zero-thickness.fe](../../../fe/vanetank-zero-thickness.fe).
RD=1, HC=0.6, BB=0.5, VW=0.15, VTANK=5.86430628670095.
Initial diamond radii a=0.3, b=0.9, half-height=0.40724349213201;
gas volume=1.17286125734019 (fill 0.8), 32 fluid vertices/96 edges/64 facets.
All 64 seed triangle normals outward; zero directed-edge or loop failures;
Euler characteristic 0 (genus 1); zero seed constraint/space/degeneracy failures.
Outline vertices are fixed and excluded from all fluid counts and spreads.

Settings fixed before execution: [V16](PT2-ring-phaseA-V16-settings.md),
[V17](PT2-ring-phaseA-V17-settings.md). V17 changes are documented against
V16's convergence/mesh-quality failure. All runs use the existing native CLI,
`-x -f <command> <model>` at the repository root, EVOLVERPATH=repo/fe;repo/doc,
with an external 900s per-process budget. No tolerances were loosened.
Constraint tolerance remains the default 1e-12; target_tolerance = 1e-7 and
volgrads_every on. Model/command hashes are below; raw logs/dumps stay in .sdd.

Energy stop column C uses the reference's normalized ten-step change
`abs(Enew-Eold)/(1+abs(Enew)) < 1e-7`, after any scheduled u; cap 600.
This is the existing reference normalization, not exactly abs(dE)/abs(E).
Steps count the final relax only; fill/Bond ramps and gomesh are additional.
Every main-sweep row has 4096 facets; mesh study has 16384 after refinement.
Audit B/M/D = violating vertices / vertices with no space / facets area<=1e-12.
Proposed bounds: B/M/D=0/0/0; edge spread<=10; area spread<=100;
relative physical volume residual<=1e-7; Bo = 0 liquid |x|,|y|<1e-3 RD;
Bo = 0.3 gas y>0 and liquid y<0; energy/centroid mesh changes<=0.5%/0.01 RD.
Area is also checked against the analytic free-sphere area (existing 0.2%
discretization allowance). A zero minimum makes a spread infinite (1e300
sentinel); it always fails. Passing the energy stop alone does not accept a row.

## V17 Bo = 0 sweep

| Fill | Steps/C | Area | Energy | Gas centroid (x,y,z) | Liquid centroid (x,y,z) | B/M/D | Edge spread | Area spread | Rel.volume error |
|---|---|---|---|---|---|---|---|---|---|
| 0.80 | 430/1 | 6.29515014 | 6.29515014 | 9.530706e-05, 0.001167305, 6.038283e-05 | -2.382676e-05, -0.0002918261, -1.509571e-05 | 0/0/0 | 268.346681 | 200.136549 | 6.74675162e-12 |
| 0.75 | 130/1 | 7.23893847 | 7.23893847 | 0.0002461752, 0.002859212, 0.0001277357 | -8.205841e-05, -0.0009530708, -4.257856e-05 | 0/0/0 | 8.45011059 | 3128.90426 | 0 |
| 0.70 | 120/1 | 8.11638423 | 8.11638423 | 0.0005348616, 0.006566466, 0.0001461984 | -0.0002292264, -0.0028142, -6.265646e-05 | 0/0/0 | 10.1545737 | 34540.5339 | 1.26212487e-16 |
| 0.65 | 140/1 | 8.9422326 | 8.9422326 | 0.001459395, 0.01578636, 0.0001850616 | -0.0007858278, -0.00850035, -9.964855e-05 | 0/0/0 | 8.38249919 | 3766.27222 | 2.16364264e-16 |
| 0.60 | 300/1 | 9.72618389 | 9.72618389 | 0.003456394, 0.03701513, 0.01458346 | -0.002304263, -0.02467675, -0.009722309 | 0/0/0 | 9.69573716 | 7454.66528 | 7.15624803e-14 |
| 0.55 | 600/0 | 10.4639568 | 10.4639568 | 0.01167035, 0.1206497, 0.06292816 | -0.009548466, -0.09871333, -0.05148665 | 0/0/0 | 44.6493945 | 3565.19684 | 2.45828194e-07 |
| 0.50 | 170/1 | 11.1947818 | 11.1947818 | 0.007733011, 0.08659774, 0.09203239 | -0.007733011, -0.08659774, -0.09203239 | 0/0/0 | 10.5898045 | 1773.64661 | 2.77162622e-14 |
| 0.45 | 190/1 | 11.8950529 | 11.8950529 | 0.002427041, 0.0315297, 0.1135837 | -0.002966384, -0.0385363, -0.1388246 | 0/0/0 | 12.1250175 | 220.655727 | 6.56386628e-11 |
| 0.40 | 90/1 | 12.5738835 | 12.5738835 | 5.727168e-05, 0.0004455885, 0.1363694 | -8.590752e-05, -0.0006683828, -0.204554 | 0/0/0 | 9.19663833 | 756.200716 | 2.23396103e-13 |
| 0.35 | 200/1 | 13.2526908 | 13.2526908 | 1.546829e-05, -5.846016e-06, 0.1736127 | -2.872682e-05, 1.085689e-05, -0.3224237 | 0/0/0 | 9.80023356 | 6684.47098 | 1.16503834e-16 |
| 0.30 | 120/1 | 13.9655923 | 13.9655923 | -1.726052e-05, -5.850656e-05, 0.1747277 | 4.027455e-05, 0.0001365153, -0.4076979 | 0/0/0 | 9.11683107 | 62296.8334 | 0 |
| 0.25 | 230/1 | 14.7325145 | 14.7325145 | 1.994443e-06, -5.580214e-05, 0.1739019 | -5.98333e-06, 0.0001674064, -0.5217056 | 0/0/0 | 11.1731649 | 3698.99982 | 4.60827034e-13 |
| 0.20 | 320/1 | 15.5921601 | 15.5921601 | 5.155455e-06, -7.70441e-06, 0.1481856 | -2.062182e-05, 3.081764e-05, -0.5927422 | 0/0/0 | 19.1405115 | 41322.2338 | 0 |

Completed rows 13/13; energy stop before cap 12/13; all physical/mesh audit bounds 0/13. Process: `{"exit": 0, "timeout": false, "seconds": 386.1600787639618}`.

Bo = 0 liquid symmetry passes 7/13; maximum transverse liquid coordinate 0.0987133262 RD.

Area bound passes 13/13. At fill 0.8 the analytic sphere area is5.37834369340; the handoff's5.3806 was a finite-mesh comparison, not the analytic value. All available fill 0.8 ring areas exceed both values, so this distinction changes no pass/fail.

## V17 Bo = 0.3 (+y) sweep

| Fill | Steps/C | Area | Energy | Gas centroid (x,y,z) | Liquid centroid (x,y,z) | B/M/D | Edge spread | Area spread | Rel.volume error |
|---|---|---|---|---|---|---|---|---|---|
| 0.80 | 200/1 | 5.63790248 | 5.46672282 | 2.927209e-05, 0.4865016, 0.03462887 | -7.318021e-06, -0.1216254, -0.008657217 | 0/0/21 | 63602077.4 | 8.39327132e+11 | 5.11160574e-15 |
| 0.75 | 140/1 | 6.63913402 | 6.4254392 | 0.0001007348, 0.4858655, 0.06650729 | -3.357825e-05, -0.1619552, -0.0221691 | 0/0/11 | 3829535.63 | 3.32928494e+12 | 2.75057398e-12 |
| 0.70 | 200/1 | 7.62764724 | 7.37665452 | 0.0001643164, 0.4755563, 0.1218004 | -7.042133e-05, -0.2038099, -0.05220019 | 0/0/29 | 460892429 | 2.57223995e+12 | 1.473657e-12 |
| 0.65 | 220/1 | 8.63465187 | 8.35696769 | 6.919117e-05, 0.4509674, 0.1337225 | -3.725679e-05, -0.2428286, -0.07200443 | 0/0/34 | 98088706.3 | 3.24240841e+12 | 2.78021588e-11 |
| 0.60 | 410/1 | 9.56529356 | 9.28131264 | -0.0001544039, 0.4035443, 0.1265952 | 0.0001029359, -0.2690296, -0.08439679 | 0/0/45 | 3.65520738e+09 | 8.72846552e+14 | 0 |
| 0.55 | 180/1 | 10.5319954 | 10.2444417 | -1.133502e-05, 0.3632191, 0.125904 | 9.274107e-06, -0.2971792, -0.1030124 | 0/0/37 | 29665041.2 | 1.56585216e+13 | 8.41416582e-16 |
| 0.50 | 270/1 | 11.5062934 | 11.2231452 | 2.110598e-05, 0.3218888, 0.125979 | -2.110598e-05, -0.3218888, -0.125979 | 0/0/33 | 12241788 | 3.68223916e+12 | 2.64925059e-12 |
| 0.45 | 230/1 | 12.4901359 | 12.2223944 | 1.027443e-06, 0.2767038, 0.1247856 | -1.255764e-06, -0.3381936, -0.1525158 | 0/0/9 | 8723138.38 | 1.34134039e+11 | 2.753727e-16 |
| 0.40 | 310/1 | 13.4845454 | 13.2418212 | 0.0001825222, 0.229945, 0.1243025 | -0.0002737833, -0.3449175, -0.1864538 | 0/0/26 | 10783551.4 | 2.42594722e+13 | 0 |
| 0.35 | 210/1 | 14.4716692 | 14.2650526 | 0.0004427031, 0.1806816, 0.127163 | -0.0008221628, -0.3355515, -0.2361599 | 0/0/30 | 27520912.5 | 1.0804095e+13 | 6.51128281e-12 |
| 0.30 | 140/1 | 15.4648092 | 15.2982008 | 0.0004954221, 0.1352885, 0.1282002 | -0.001155985, -0.3156732, -0.2991339 | 0/0/31 | 2.01792234e+09 | 1.83148237e+13 | 1.02773025e-13 |
| 0.25 | 220/1 | 16.5088272 | 16.3751364 | 0.0001462863, 0.1013216, 0.117641 | -0.0004388589, -0.3039649, -0.352923 | 0/0/41 | 5138190.81 | 6.95625149e+12 | 2.0193998e-16 |
| 0.20 | 140/1 | 17.6160051 | 17.5076511 | 3.304529e-05, 0.07698694, 0.09373021 | -0.0001321812, -0.3079477, -0.3749208 | 0/0/48 | 308724576 | 3.89102419e+12 | 1.5622203e-11 |

Completed rows 13/13; energy stop before cap 13/13; all physical/mesh audit bounds 0/13. Process: `{"exit": 0, "timeout": false, "seconds": 421.9758448600769}`.

Buoyancy sign passes 13/13 rows.

Area bound passes 13/13. At fill 0.8 the analytic sphere area is5.37834369340; the handoff's5.3806 was a finite-mesh comparison, not the analytic value. All available fill 0.8 ring areas exceed both values, so this distinction changes no pass/fail.

## Axial exploration, independent starts

Each push reloads the corresponding saved continuation equilibrium at the same
fill/Bond, with KICK=1. Seed is the unpushed continuation row. Vent and outflow
therefore do not inherit each other's final states. Their command files call
kickrelax directly rather than chaining the interactive explore macro.
Original audit ERROR1258 histories are retained; reporting-only retries use
identical starting dumps and solver commands with guarded spread divisions.

| Bo | Fill | Start | Steps/C | Energy | Gas centroid (x,y,z) | Liquid centroid (x,y,z) | B/M/D | Edge / area spread | Rel.volume error |
|---|---|---|---|---|---|---|---|---|---|
| 0.0 | 0.80 | seed | 430/1 | 6.29515014 | 9.530706e-05, 0.001167305, 6.038283e-05 | -2.382676e-05, -0.0002918261, -1.509571e-05 | 0/0/0 | 268.346681 / 200.136549 | 6.74675162e-12 |
| 0.0 | 0.80 | vent | 600/0 | 5.70023998 | 0.03188815, 0.4635507, 0.3579828 | -0.007972033, -0.1158876, -0.08949565 | 0/0/0 | 158457.783 / 598794971 | 4.16778396e-07 |
| 0.0 | 0.80 | outflow | 600/0 | 5.96581388 | 0.0574199, 0.4139913, -0.05359735 | -0.0143541, -0.1034915, 0.01339852 | 0/0/0 | 230.37567 / 1751.1488 | 4.88883863e-05 |
| 0.0 | 0.50 | seed | 170/1 | 11.1947818 | 0.007733011, 0.08659774, 0.09203239 | -0.007733011, -0.08659774, -0.09203239 | 0/0/0 | 10.5898045 / 1773.64661 | 2.77162622e-14 |
| 0.0 | 0.50 | vent | 600/0 | 11.2129409 | 0.0004236374, 0.005075808, 0.3217146 | -0.0004236374, -0.005075808, -0.3217146 | 0/0/0 | 5564.3337 / 30548.4176 | 9.70826453e-14 |
| 0.0 | 0.50 | outflow | 550/1 | 11.1994839 | 0.0009133383, -0.001565393, 0.06392691 | -0.0009133383, 0.001565393, -0.06392691 | 0/0/0 | 2739.65844 / 1488.58357 | 1.51454985e-16 |
| 0.3 | 0.80 | seed | 200/1 | 5.46672282 | 2.927209e-05, 0.4865016, 0.03462887 | -7.318021e-06, -0.1216254, -0.008657217 | 0/0/21 | 63602077.4 / 8.39327132e+11 | 5.11160574e-15 |
| 0.3 | 0.80 | vent | 10/1 | 5.46670891 | 2.927013e-05, 0.4865032, 0.0346325 | -7.317533e-06, -0.1216258, -0.008658125 | 0/0/202 | 1.26243037e+11 / 1e+300 | 0 |
| 0.3 | 0.80 | outflow | 10/1 | 5.4696826 | 3.619349e-05, 0.4862212, -0.0003688929 | -9.048372e-06, -0.1215553, 9.222323e-05 | 0/0/199 | 9.74986525e+11 / 1e+300 | 0 |
| 0.3 | 0.50 | seed | 270/1 | 11.2231452 | 2.110598e-05, 0.3218888, 0.125979 | -2.110598e-05, -0.3218888, -0.125979 | 0/0/33 | 12241788 / 3.68223916e+12 | 2.64925059e-12 |
| 0.3 | 0.50 | vent | 350/1 | 11.2473929 | 2.374968e-06, 0.2890449, 0.1770378 | -2.374968e-06, -0.2890449, -0.1770378 | 0/0/15 | 137498133 / 1.99425509e+12 | 1.51454985e-16 |
| 0.3 | 0.50 | outflow | 10/1 | 11.2322147 | 9.414763e-05, 0.3139118, 0.1026347 | -9.414763e-05, -0.3139118, -0.1026347 | 0/0/7 | 395959988 / 9.75791558e+10 | 1.95976692e-11 |

| Bo | Fill | Observed min liquid z | Observed max liquid z | Available starts |
|---|---|---|---|---|
| 0 | 0.80 | -0.0894956458 | 0.0133985197 | 3/3 |
| 0 | 0.50 | -0.321714574 | -0.0639269081 | 3/3 |
| 0.3 | 0.80 | -0.00865812458 | 9.2223231e-05 | 3/3 |
| 0.3 | 0.50 | -0.177037771 | -0.102634663 | 3/3 |

These spans are not physically accepted ranges: convergence, mesh-quality,
volume and symmetry failures must be resolved first.

## Mesh study, fill 0.5, Bo = 0

| Facets | Steps/C | Energy | Liquid z | B/M/D | Edge / area spread |
|---|---|---|---|---|---|
| 4096 | 170/1 | 11.1947818 | -0.092032387 | 0/0/0 | 10.5898045 / 1773.64661 |
| 16384 | 90/1 | 11.1861569 | -0.0923405697 | 0/0/0 | 25.4030275 / 6394.81691 |

Relative energy change 0.000770435402 (0.0770435402%); absolute liquid z change 0.000308182723 RD; relative liquid z change 0.00334863338. Maximum liquid coordinate change 0.000308182723 RD.

Both proposed comparison limits are met numerically, but both meshes fail
quality/symmetry bounds. This alone cannot justify accepting the reference.

## Extreme-fill diagnostic (not acceptance)

| Mode | Fill | Steps/C | Energy | Liquid z | B/M/D | Edge / area spread | Rel.volume error | Crossings/depth |
|---|---|---|---|---|---|---|---|
| locked | 0.10 | 600/0 | 17.7634597 | -0.555029281 | 0/0/0 | 8537.59367 / 16938.8449 | 1.36366693e-07 | 0 / 0 |
| locked | 0.90 | 70/1 | 4.09321539 | -1.14922517e-07 | 0/0/0 | 13.5221033 / 9.51642628 | 1.04707268e-09 | 0 / 0 |
| no sector locks | 0.10 | 600/0 | 17.7625408 | -0.554520237 | 4/1920/0 | 1363.05865 / 19618.5767 | 5.14620381e-07 | 4 / 0.000967963679 |

No-lock run unsets only xpos/xneg/ypos/yneg on vertices/edges/facets; seam
equalities/windows and tank containment remain. Its missing-space count is
expected. Four edges penetrate vanes; the matched locked run has none.
Both start from the same Bo = 0 preparation dump, with setfill 0.1 and relax600.

## Retained failed V16 histories

| Run | Fill | Steps/C | Energy | Liquid z | B/M/D | Edge / area spread |
|---|---|---|---|---|---|---|
| bo0 | 0.80 | 400/0 | 6.29671523 | -9.94027334e-18 | 0/0/0 | 8.32877212 / 31.7061411 |
| bo0 | 0.80 | 400/0 | 6.29671523 | -9.94027334e-18 | 0/0/0 | 8.32877212 / 31.7061411 |
| bo0 | 0.80 | 600/0 | 6.29629964 | -1.51229083e-15 | 0/0/0 | 12.4411487 / 45.45276 |
| bo0 | 0.75 | 600/0 | 7.24053402 | 4.25227619e-16 | 0/0/0 | 19.6243208 / 29.8409131 |
| bo0 | 0.70 | 600/0 | 8.12021425 | 9.92285815e-16 | 0/0/0 | 29.5849455 / 41.1710293 |
| bo0 | 0.65 | 600/0 | 8.95023766 | 2.02203555e-15 | 0/0/0 | 44.1538028 / 71.3778802 |
| bo0 | 0.60 | 600/0 | 9.74049515 | 3.51999109e-15 | 0/0/0 | 62.6948126 / 91.4620446 |
| bo0 | 0.55 | 600/0 | 10.4998441 | -0.00159156421 | 0/0/0 | 82.0095515 / 70.0435287 |
| bo0 | 0.50 | 600/0 | 11.2364462 | -0.00551219584 | 0/0/0 | 138.581089 / 101.424203 |
| bo0 | 0.45 | 600/0 | 11.9501182 | -0.0194412443 | 0/0/0 | 89.8230363 / 59.7484149 |
| bo0 | 0.40 | 600/0 | 12.6084272 | -0.113324402 | 0/0/0 | 21.3575737 / 59.0607557 |
| bo0 | 0.35 | 600/0 | 13.2787424 | -0.241435228 | 0/0/0 | 90.858174 / 116.017437 |
| bo0 | 0.30 | 600/0 | 13.9794398 | -0.372110164 | 0/0/0 | 44.86763 / 174.794805 |
| bo0 | 0.25 | 600/0 | 14.7423046 | -0.520074471 | 0/0/0 | 27.9220998 / 87.4324674 |
| bo0 | 0.20 | 600/0 | 15.6049413 | -0.587795354 | 0/0/0 | 77.0902989 / 156.788933 |

bo0 process: `{"exit": 0, "timeout": false, "seconds": 735.7457332611084}`.

| bo03 | 0.80 | 400/0 | 6.29671523 | -9.94027334e-18 | 0/0/0 | 8.32877212 / 31.7061411 |
| bo03 | 0.80 | 600/0 | 6.00699147 | 4.74749622e-15 | 0/0/0 | 21.511869 / 212.494646 |
| bo03 | 0.80 | 600/0 | 5.68556231 | -0.00347225654 | 0/0/0 | 979118.052 / 1.72277511e+09 |
| bo03 | 0.75 | 600/0 | 6.61723073 | -0.00804160868 | 0/0/0 | 275522.748 / 587293708 |
| bo03 | 0.70 | 600/0 | 7.60769866 | -0.0162206542 | 0/0/0 | 5581051.34 / 1.0585001e+10 |
| bo03 | 0.65 | 600/0 | 8.62534139 | -0.0273211835 | 0/0/1 | 3972999.32 / 2.44490094e+11 |
| bo03 | 0.60 | 600/0 | 9.70433225 | -0.0285838247 | 0/0/1 | 12485299.4 / 2.22448141e+13 |
| bo03 | 0.55 | 600/0 | 10.8523415 | -0.0245261575 | 0/0/1 | 9796834.72 / 1.34640305e+12 |
| bo03 | 0.50 | 120/1 | 12.079251 | -0.00882337705 | 0/0/4 | 246560949 / 1.66631559e+15 |

bo03 process: `{"exit": 1258, "timeout": false, "seconds": 438.7865221500397}`.

V16 V3/u3 alone moved no vertex. Adding containment to fluid edges/facets
then V3/u3 gave edge spread8.32877->4.96406, area spread31.7061->8.29659,
zero geometric audit failures, and transient relative volume error2.21766e-5.
This is why V17 carries constraint1 on those elements and restores volume by g.
The separate V17 trim probe t 0.015/u3/V3/g10 reduced facets4096->4020 and
spreads268.347/200.137->12.3085/28.5451; it still fails the edge-spread bound,
so trimming was not added to the production schedule. No V18 schedule had
run at this checkpoint; the later follow-up is linked above.

## Checks, limitations and open decisions

CLI smoke PASS: cube energy6 ->4.90465376266204. No executable rebuild needed
for datafile/reporting changes. The existing two hand reference files have no
diff. All starts use the source-derived UVH0.35; no off-axis box case run.
GUI orientation capture and all GUI routes NOT RUN by the user's CLI-only
restriction. Phase B records, Phase C generator/GUI, Phase D gates, Phase E
Task15/16, packaging and commits NOT STARTED.

Open: reference mesh quality and degenerate facets, Bo = 0 transverse symmetry,
cap/volume failures and axial equilibrium ranges. Proposed bounds remain
unapproved and unchanged. Small mesh-study deltas do not override failures.
No equilibrium acceptance or Phase B/C approval is inferred from this run.

## Process and warning counts

| Version/run | Exit / timeout | Seconds | Completed report rows | Numbered warnings | Zero-area warning lines |
|---|---|---|---|---|---|
| V16/average-with-tank | 0 / False | 0.413596153 | 2 | {} | 0 |
| V16/average | 0 / False | 0.370825529 | 2 | {} | 0 |
| V16/bo0 | 0 / False | 735.745733 | 15 | {} | 0 |
| V16/bo03 | 1258 / False | 438.786522 | 9 | {'1792': 352, '1055': 45} | 84 |
| V17/bo0-f0.50-outflow | 0 / False | 110.885112 | 1 | {} | 0 |
| V17/bo0-f0.50-vent | 0 / False | 111.579407 | 1 | {} | 0 |
| V17/bo0-f0.80-outflow | 0 / False | 105.248617 | 1 | {} | 0 |
| V17/bo0-f0.80-vent | 0 / False | 98.5550191 | 1 | {} | 2 |
| V17/bo0 | 0 / False | 386.160079 | 15 | {} | 0 |
| V17/bo03-f0.50-outflow | 0 / False | 88.110476 | 1 | {'1055': 4, '1792': 44} | 34 |
| V17/bo03-f0.50-vent | 0 / False | 105.312619 | 1 | {'1055': 2, '1792': 328} | 1003 |
| V17/bo03-f0.80-outflow-retry | 0 / False | 101.354797 | 1 | {} | 10481 |
| V17/bo03-f0.80-outflow | 1258 / False | 121.669351 | 0 | {} | 10481 |
| V17/bo03-f0.80-vent-retry | 0 / False | 155.593551 | 1 | {} | 39385 |
| V17/bo03-f0.80-vent | 1258 / False | 189.159411 | 0 | {} | 39385 |
| V17/bo03 | 0 / False | 421.975845 | 15 | {'1792': 1099} | 1 |
| V17/extreme01 | 0 / False | 63.7618415 | 1 | {'1055': 45, '1792': 249} | 0 |
| V17/extreme09 | 0 / False | 14.8572416 | 1 | {} | 0 |
| V17/mesh-study | 0 / False | 33.857511 | 2 | {} | 0 |
| V17/trim-probe | 0 / False | 1.51739597 | 2 | {} | 0 |
| V17/unlocked01 | 0 / False | 65.4767561 | 1 | {'1055': 63, '1792': 825} | 0 |

Original ERROR1258 cases are failures, even when a reporting-only retry exits0.
Zero-area warnings and transient1792 warnings are retained, not waived.

## Independent mesh orientation/sector/crossing audit

Counts exclude fixed outline geometry. All dumped fluid edges must have one
positive and one negative incident facet use, all triangle loops close, and
Euler characteristic must remain0. Face constraints and vertex sectors are
checked independently from the dump; non-seam edge locks must match facets.
Crossings use line/plane intersection and the analytic vane window with1e-8
penetration threshold. This is not a general triangle self-intersection test.

| Snapshot | V/E/F | Euler | Edge/loop errors | Facet tag/sector errors | Edge tag errors | Vane crossings | Signed volume |
|---|---|---|---|---|---|---|---|
| phaseA-source/load.dmp | 32/96/64 | 0 | 0/0 | 0/0 | 0 | 0 | 1.17286126 |
| phaseA-v17/bo0-f0.20.dmp | 2048/6144/4096 | 0 | 0/0 | 0/0 | 0 | 0 | 4.69144503 |
| phaseA-v17/bo0-f0.50-outflow.dmp | 2048/6144/4096 | 0 | 0/0 | 0/0 | 0 | 0 | 2.93215314 |
| phaseA-v17/bo0-f0.50-vent.dmp | 2048/6144/4096 | 0 | 0/0 | 0/0 | 0 | 0 | 2.93215314 |
| phaseA-v17/bo0-f0.50.dmp | 2048/6144/4096 | 0 | 0/0 | 0/0 | 0 | 0 | 2.93215314 |
| phaseA-v17/bo0-f0.80-outflow.dmp | 2048/6144/4096 | 0 | 0/0 | 0/0 | 0 | 0 | 1.17280392 |
| phaseA-v17/bo0-f0.80-vent.dmp | 2048/6144/4096 | 0 | 0/0 | 0/0 | 0 | 0 | 1.17286077 |
| phaseA-v17/bo0-f0.80.dmp | 2048/6144/4096 | 0 | 0/0 | 0/0 | 0 | 0 | 1.17286126 |
| phaseA-v17/bo0-mesh.dmp | 2048/6144/4096 | 0 | 0/0 | 0/0 | 0 | 0 | 1.17286126 |
| phaseA-v17/bo03-f0.20.dmp | 2048/6144/4096 | 0 | 0/0 | 0/0 | 0 | 0 | 4.69144503 |
| phaseA-v17/bo03-f0.50-outflow.dmp | 2048/6144/4096 | 0 | 0/0 | 0/0 | 0 | 0 | 2.93215314 |
| phaseA-v17/bo03-f0.50-vent.dmp | 2048/6144/4096 | 0 | 0/0 | 0/0 | 0 | 0 | 2.93215314 |
| phaseA-v17/bo03-f0.50.dmp | 2048/6144/4096 | 0 | 0/0 | 0/0 | 0 | 0 | 2.93215314 |
| phaseA-v17/bo03-f0.80-outflow-retry.dmp | 2048/6144/4096 | 0 | 0/0 | 0/0 | 0 | 0 | 1.17286126 |
| phaseA-v17/bo03-f0.80-vent-retry.dmp | 2048/6144/4096 | 0 | 0/0 | 0/0 | 0 | 0 | 1.17286126 |
| phaseA-v17/bo03-f0.80.dmp | 2048/6144/4096 | 0 | 0/0 | 0/0 | 0 | 0 | 1.17286126 |
| phaseA-v17/bo03-mesh.dmp | 2048/6144/4096 | 0 | 0/0 | 0/0 | 0 | 0 | 1.17286126 |
| phaseA-v17/extreme01.dmp | 2048/6144/4096 | 0 | 0/0 | 0/0 | 0 | 0 | 5.27787494 |
| phaseA-v17/extreme09.dmp | 2048/6144/4096 | 0 | 0/0 | 0/0 | 0 | 0 | 0.586430628 |
| phaseA-v17/mesh-study.dmp | 8192/24576/16384 | 0 | 0/0 | 0/0 | 0 | 0 | 2.93215314 |
| phaseA-v17/trim-probe.dmp | 2010/6030/4020 | 0 | 0/0 | 0/0 | 0 | 0 | 1.17286126 |
| phaseA-v17/unlocked01.dmp | 2048/6144/4096 | 0 | 0/0 | 4096/0 | 0 | 4 | 5.27787294 |

The unlocked snapshot intentionally has 4096 missing facet-sector tags.

## SHA256 receipts

Frozen V16/V17 numerical model copies and raw histories remain local in `.sdd/tank/phaseA-v16/` and `.sdd/tank/phaseA-v17/`. V17a differs only in guarded audit ratios and CSV COUNTS placement, with unchanged solver/geometry.

| File | SHA256 |
|---|---|
| `fe/vanetank-zero-thickness.fe` | `d17f4a02a172330017664cdcbcff65b6ce6df5ca6c59f6d86f0ef4b67b0679b1` |
| `.sdd/tank/phaseA-v16/model.fe` | `ca6b3cf6a3b7606502ba572f4cae63be4760867372b195e42efe1c13c020ad8f` |
| `.sdd/tank/phaseA-v17/model.fe` | `7d4ef54e30f8114db8e7660420c7e93120c32a1e9e3f6dd29be7c081e1fb27d2` |
| `build-native/bin/evolver.exe` | `daf9ae5825002d7fee299303710dee1c1849282af00750097d171dce0376d03d` |
| `planning/fluid/validation/PT2-ring-phaseA-V16-average-with-tank.cmd` | `87b47dfeaefbb325dd6a66ca5cd71665028490fe2cacfc91dcd66aeeb780a7c3` |
| `planning/fluid/validation/PT2-ring-phaseA-V16-average.cmd` | `b88f821f3140a18cd1b38e1cafa78d340c7c8e3f22a83460017c51971c3113e5` |
| `planning/fluid/validation/PT2-ring-phaseA-V16-bo0.cmd` | `a0355ee43b9319fe46ecfc16ddc7da6b5249aa679d8231ce657181e7906f4ed6` |
| `planning/fluid/validation/PT2-ring-phaseA-V16-bo03.cmd` | `4b3023bdf58a7cbaec6f15de6dc8639ca84db6312dce57316b520dab656e5764` |
| `planning/fluid/validation/PT2-ring-phaseA-V17-bo0-f0.50-outflow.cmd` | `e269085310943c266c5e6dcdc374e48a7e85da7d1c848a773a58c1cc80869d25` |
| `planning/fluid/validation/PT2-ring-phaseA-V17-bo0-f0.50-vent.cmd` | `2aac697790be2053249e6d362d1118289e66c56652297df0e551522a14ddc7e2` |
| `planning/fluid/validation/PT2-ring-phaseA-V17-bo0-f0.80-outflow.cmd` | `45d4c0c77dc595d27ae913867a056a58b3907003e9b5d1b99fa31d31caad122c` |
| `planning/fluid/validation/PT2-ring-phaseA-V17-bo0-f0.80-vent.cmd` | `b708b2e8bd9db781f47bb1289878b34252d97aea264b1565a017ef290d9c73e5` |
| `planning/fluid/validation/PT2-ring-phaseA-V17-bo0.cmd` | `632b2ebf484f43c6927c2160c72ffcc137bff69fe1fe73c119f29759912505df` |
| `planning/fluid/validation/PT2-ring-phaseA-V17-bo03-f0.50-outflow.cmd` | `28beb0fdf45ec74d457790d092a823a9d08d7cdeb4dae321cd01ef5d522b65e9` |
| `planning/fluid/validation/PT2-ring-phaseA-V17-bo03-f0.50-vent.cmd` | `fd9eab3d77dbc1f9e3a02ff0b6ff423ddd07810a7557a8220bc4a2c0ed25adf5` |
| `planning/fluid/validation/PT2-ring-phaseA-V17-bo03-f0.80-outflow-retry.cmd` | `a0d876e2d875996dbd352c5efd92a047a9e61525426f6a4c95d493c08ca3a709` |
| `planning/fluid/validation/PT2-ring-phaseA-V17-bo03-f0.80-outflow.cmd` | `0299c12e655ff25f5b8c954c25027369a24c431cd15c0b07b8be73e8f0cb174e` |
| `planning/fluid/validation/PT2-ring-phaseA-V17-bo03-f0.80-vent-retry.cmd` | `ce9037662c926e7d7cd2ba1b56f5152d9ef7586be9f36a8ee34f3cf1ad9de0e9` |
| `planning/fluid/validation/PT2-ring-phaseA-V17-bo03-f0.80-vent.cmd` | `49c4cf99ccca1801da9258ab9e5fd3ba32c42e9901e6927dd33eb567c24c0372` |
| `planning/fluid/validation/PT2-ring-phaseA-V17-bo03.cmd` | `b32ef53c525996ce77fdff26341fd9202494b36f233ac270256b64207b7a7890` |
| `planning/fluid/validation/PT2-ring-phaseA-V17-extreme01.cmd` | `687fcc01c3f3dd680d90f4955265a5a4905baed22f227f449df48c0b7d93bb84` |
| `planning/fluid/validation/PT2-ring-phaseA-V17-extreme09.cmd` | `47eedb94d92229197b90610beef706c4fc2ffab8ff5e3020d03d33527168fe4f` |
| `planning/fluid/validation/PT2-ring-phaseA-V17-mesh-study.cmd` | `e872443b86b96adaf64caf3f8933138fd111fd7a99cfd04aa549bee186c19921` |
| `planning/fluid/validation/PT2-ring-phaseA-V17-trim-probe.cmd` | `7650e12802708e574b138cc3dae44fccbcba13b35a76422d0569f2e5dff232df` |
| `planning/fluid/validation/PT2-ring-phaseA-V17-unlocked01.cmd` | `5c783203fd799599b479529315c3c93c1d09a86d455a3b1c1588a377e987be5d` |
| `.sdd/tank/phaseA-source/load.cmd` | `a637bbc3455cbdd228723cbb8c365ca4cf76865371983223408837eecf1dadcb` |
| `.sdd/tank/phaseA-source/final-report.cmd` | `f8d55ac4e6997718ce570658e3be46d1129c348beec4f09136db44977463ebe8` |
| `scripts/smoke.cmd` | `f7a5feb28c5ea2686de1865663a57eb4010795ea7edada9e5c03adfa59e8c161` |

File checks PASS: git diff --check; all new-file trailing-whitespace checks; every top-level Phase A command file ends in two q lines; relative report/settings links resolve. Final report CSV has exactly two lines (header/data), each with 17 columns. V17a changes outside sectorcheck/report are whitespace only. Existing user edits/staged reference notes are preserved.

## GUI opening follow-up (2026-10-15)

The later user-reported GUI failure was caused by the stale October 7 sibling
engine in build-21-gui/gui/bin, predating D-196 inspection budgeting. Replaced
that local artifact with the existing current build-native engine; no model
or source change. The real-window bridge route started with this new model
and passes 48/48. See [opening repair checks](../../gui/validation/pt2-zero-thickness-open/checks.txt).
The earlier CLI-only NOT RUN statement describes the Phase A run; this later
opening check does not accept the physics or start Phase B/C.
