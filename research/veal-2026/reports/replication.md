# Replication: Veal 2026 gravity-gradient thesis

| Target | Status | Gate |
| --- | --- | --- |
| R2.1 | not_started | rel |
| R2.2 | not_started | rel |
| RA.5 | not_started | rel |
| R3.1 | not_started | topology_class |
| R3.2 | not_started | interval_overlap |
| R3.3 | not_started | rel |
| R3.4 | not_started | review |
| R3.5 | not_started | topology_class |
| R3.6 | not_started | abs |
| R3.7 | not_started | review |
| R3.8 | not_started | interval_overlap |
| R3.9 | not_started | review |
| R4.1 | not_started | abs |
| R4.2 | not_started | overlay_approved |
| R4.3 | not_started | abs |
| R4.4 | not_started | rel |
| R4.5 | not_started | rel |
| R4.6 | not_started | rel |
| R5.1 | not_started | overlay_approved |
| R5.2 | not_started | review |
| R5.3 | not_started | abs |
| R5.4 | not_started | overlay_approved |
| R5.5 | not_started | abs |
| R5.6 | not_started | review |
| R5.7 | not_started | abs |
| RA.6 | not_started | review |
| RA.7 | not_started | rel |

## R2.1

Bo_gg(L) for LOX at 320 km; L* where Bo_gg = 1

Published:
```json
{
    "kind": "text",
    "text": "Bo_gg(L) for LOX at 320 km; L* where Bo_gg = 1"
}
```
Gate:
```json
{
    "criteria": "`rel` 1e-9 against the closed form",
    "fixed_at": null,
    "kind": "rel",
    "tolerance": 1e-09
}
```
Replicated evidence:
NOT RUN: result file absent.

## R2.2

ω = 0.00115, 0.0012, 9.26e-4, 9.93e-4 rad/s

Published:
```json
{
    "kind": "text",
    "text": "ω = 0.00115, 0.0012, 9.26e-4, 9.93e-4 rad/s"
}
```
Gate:
```json
{
    "criteria": "`rel` 1e-3 (thesis rounding)",
    "fixed_at": null,
    "kind": "rel",
    "tolerance": 0.001
}
```
Replicated evidence:
NOT RUN: result file absent.

## RA.5

T ≈ 0.019 N

Published:
```json
{
    "kind": "value",
    "text": "T ≈ 0.019 N",
    "unit": "N",
    "value": 0.019
}
```
Gate:
```json
{
    "criteria": "`rel` 1e-2",
    "fixed_at": null,
    "kind": "rel",
    "tolerance": 0.01
}
```
Replicated evidence:
NOT RUN: result file absent.

## R3.1

0.1 m: centred bubble, one liquid region; 4.5 m: gas disk, severed

Published:
```json
{
    "kind": "text",
    "text": "0.1 m: centred bubble, one liquid region; 4.5 m: gas disk, severed"
}
```
Gate:
```json
{
    "criteria": "`topology_class`",
    "fixed_at": null,
    "kind": "topology_class",
    "tolerance": null
}
```
Replicated evidence:
NOT RUN: result file absent.

## R3.2

9 m: severed at 0.69, clear at 0.70

Published:
```json
{
    "high": 0.7,
    "kind": "interval",
    "low": 0.69,
    "text": "9 m: severed at 0.69, clear at 0.70"
}
```
Gate:
```json
{
    "criteria": "`interval_overlap`",
    "fixed_at": null,
    "kind": "interval_overlap",
    "tolerance": null
}
```
Replicated evidence:
NOT RUN: result file absent.

## R3.3

target gas volume 946.7 m³, difference about 1e-13 %

Published:
```json
{
    "kind": "value",
    "text": "target gas volume 946.7 m³, difference about 1e-13 %",
    "unit": "m^3",
    "value": 946.7
}
```
Gate:
```json
{
    "criteria": "`rel` < 1e-10",
    "fixed_at": null,
    "kind": "rel",
    "tolerance": 1e-10
}
```
Replicated evidence:
NOT RUN: result file absent.

## R3.4

capsule 4.5 m vertical at 45 %: disk reaches about sphere height

Published:
```json
{
    "kind": "text",
    "text": "capsule 4.5 m vertical at 45 %: disk reaches about sphere height"
}
```
Gate:
```json
{
    "criteria": "`review`",
    "fixed_at": null,
    "kind": "review",
    "tolerance": null
}
```
Replicated evidence:
NOT RUN: result file absent.

## R3.5

horizontal capsule at 45 % stays connected; zero-g severs at 0.59

Published:
```json
{
    "kind": "text",
    "text": "horizontal capsule at 45 % stays connected; zero-g severs at 0.59"
}
```
Gate:
```json
{
    "additional": [
        {
            "fixed_at": null,
            "kind": "interval_overlap",
            "tolerance": null
        }
    ],
    "criteria": "`topology_class`, `interval_overlap`",
    "fixed_at": null,
    "kind": "topology_class",
    "tolerance": null
}
```
Replicated evidence:
NOT RUN: result file absent.

## R3.6

zero-g moments about 1e-14 m⁴, V_gas 206.12 m³, centroid 0

Published:
```json
{
    "kind": "text",
    "text": "zero-g moments about 1e-14 m⁴, V_gas 206.12 m³, centroid 0"
}
```
Gate:
```json
{
    "criteria": "`abs` |M|/(V·R) < 1e-10; D-03 for V",
    "fixed_at": null,
    "kind": "abs",
    "tolerance": 1e-10
}
```
Replicated evidence:
NOT RUN: result file absent.

## R3.7

gg: bubble returns to centre; zero-g: stays; CM +0.85 m: bubble moves up

Published:
```json
{
    "kind": "text",
    "text": "gg: bubble returns to centre; zero-g: stays; CM +0.85 m: bubble moves up"
}
```
Gate:
```json
{
    "criteria": "sign of centroid shift + `review`",
    "fixed_at": null,
    "kind": "review",
    "tolerance": null
}
```
Replicated evidence:
NOT RUN: result file absent.

## R3.8

capsule critical 0.78 (39 % trapped); four vanes give 0.45; full vane 0.025 residual

Published:
```json
{
    "kind": "text",
    "text": "capsule critical 0.78 (39 % trapped); four vanes give 0.45; full vane 0.025 residual"
}
```
Gate:
```json
{
    "additional": [
        {
            "fixed_at": null,
            "kind": "review",
            "tolerance": null
        }
    ],
    "criteria": "`interval_overlap` + `review`",
    "fixed_at": null,
    "kind": "interval_overlap",
    "tolerance": null
}
```
Replicated evidence:
NOT RUN: result file absent.

## R3.9

horizontal, asymmetric vanes: contact at 0.90 and 0.55

Published:
```json
{
    "kind": "text",
    "text": "horizontal, asymmetric vanes: contact at 0.90 and 0.55"
}
```
Gate:
```json
{
    "criteria": "`review`",
    "fixed_at": null,
    "kind": "review",
    "tolerance": null
}
```
Replicated evidence:
NOT RUN: result file absent.

## R4.1

MAPE 12.35 %, RMSE 0.8292, R_up(1 in) = 4.971 in, digitization error 0.79 %

Published:
```json
{
    "kind": "text",
    "text": "MAPE 12.35 %, RMSE 0.8292, R_up(1 in) = 4.971 in, digitization error 0.79 %"
}
```
Gate:
```json
{
    "criteria": "`abs`: 0.5 MAPE points, 0.01 in",
    "fixed_at": null,
    "kind": "abs",
    "tolerance": {
        "length_in": 0.01,
        "mape_points": 0.5
    }
}
```
Replicated evidence:
NOT RUN: result file absent.

## R4.2

20-point jagged curve

Published:
```json
{
    "kind": "text",
    "text": "20-point jagged curve"
}
```
Gate:
```json
{
    "criteria": "`overlay_approved`",
    "fixed_at": null,
    "kind": "overlay_approved",
    "tolerance": null
}
```
Replicated evidence:
NOT RUN: result file absent.

## R4.3

Min R_up 2.135, 2.563, 2.479 in for the three property sets

Published:
```json
{
    "kind": "text",
    "text": "Min R_up 2.135, 2.563, 2.479 in for the three property sets"
}
```
Gate:
```json
{
    "criteria": "`abs` 0.005 in",
    "fixed_at": null,
    "kind": "abs",
    "tolerance": 0.005
}
```
Replicated evidence:
NOT RUN: result file absent.

## R4.4

uniform/gg ratio about 6,450; gg choking R_down ≈ 43 in

Published:
```json
{
    "kind": "text",
    "text": "uniform/gg ratio about 6,450; gg choking R_down ≈ 43 in"
}
```
Gate:
```json
{
    "criteria": "`rel` 2e-2",
    "fixed_at": null,
    "kind": "rel",
    "tolerance": 0.02
}
```
Replicated evidence:
NOT RUN: result file absent.

## R4.5

scaled 4.5 m: choking R_down ≈ 64 in

Published:
```json
{
    "kind": "text",
    "text": "scaled 4.5 m: choking R_down ≈ 64 in"
}
```
Gate:
```json
{
    "criteria": "`rel` 2e-2",
    "fixed_at": null,
    "kind": "rel",
    "tolerance": 0.02
}
```
Replicated evidence:
NOT RUN: result file absent.

## R4.6

max R_down 545.9 in at 47.22 in

Published:
```json
{
    "kind": "text",
    "text": "max R_down 545.9 in at 47.22 in"
}
```
Gate:
```json
{
    "criteria": "`rel` 1e-3",
    "fixed_at": null,
    "kind": "rel",
    "tolerance": 0.001
}
```
Replicated evidence:
NOT RUN: result file absent.

## R5.1

steady profiles; R0 = 0.57 in stops near x = 105 in

Published:
```json
{
    "kind": "text",
    "text": "steady profiles; R0 = 0.57 in stops near x = 105 in"
}
```
Gate:
```json
{
    "criteria": "`overlay_approved`",
    "fixed_at": null,
    "kind": "overlay_approved",
    "tolerance": null
}
```
Replicated evidence:
NOT RUN: result file absent.

## R5.2

gg 15 in: shallow negative dR/dx

Published:
```json
{
    "kind": "text",
    "text": "gg 15 in: shallow negative dR/dx"
}
```
Gate:
```json
{
    "criteria": "`review`",
    "fixed_at": null,
    "kind": "review",
    "tolerance": null
}
```
Replicated evidence:
NOT RUN: result file absent.

## R5.3

4.5 m choking: before post end below 0.84 in, partial at 0.95 in, full above 1 in

Published:
```json
{
    "kind": "text",
    "text": "4.5 m choking: before post end below 0.84 in, partial at 0.95 in, full above 1 in"
}
```
Gate:
```json
{
    "criteria": "`abs` 0.02 in",
    "fixed_at": null,
    "kind": "abs",
    "tolerance": 0.02
}
```
Replicated evidence:
NOT RUN: result file absent.

## R5.4

Lax-Wendroff transient, F_mult 2.5

Published:
```json
{
    "kind": "text",
    "text": "Lax-Wendroff transient, F_mult 2.5"
}
```
Gate:
```json
{
    "criteria": "`overlay_approved`",
    "fixed_at": null,
    "kind": "overlay_approved",
    "tolerance": null
}
```
Replicated evidence:
NOT RUN: result file absent.

## R5.5

gg transient; uniform case loses about 20 % volume

Published:
```json
{
    "kind": "text",
    "text": "gg transient; uniform case loses about 20 % volume"
}
```
Gate:
```json
{
    "criteria": "`abs` 2 points",
    "fixed_at": null,
    "kind": "abs",
    "tolerance": 2
}
```
Replicated evidence:
NOT RUN: result file absent.

## R5.6

4.5 m, R0 = 23.6 in, 2000 s

Published:
```json
{
    "kind": "text",
    "text": "4.5 m, R0 = 23.6 in, 2000 s"
}
```
Gate:
```json
{
    "criteria": "`review`",
    "fixed_at": null,
    "kind": "review",
    "tolerance": null
}
```
Replicated evidence:
NOT RUN: result file absent.

## R5.7

LLO a_gg about 42 % weaker than LEO; LMO 15 % stronger than LLO; fillet +6.5 %

Published:
```json
{
    "kind": "text",
    "text": "LLO a_gg about 42 % weaker than LEO; LMO 15 % stronger than LLO; fillet +6.5 %"
}
```
Gate:
```json
{
    "criteria": "`abs` 1 point",
    "fixed_at": null,
    "kind": "abs",
    "tolerance": 1
}
```
Replicated evidence:
NOT RUN: result file absent.

## RA.6

0.8σ raises R_up(1 in) by about 5,000 %

Published:
```json
{
    "kind": "text",
    "text": "0.8σ raises R_up(1 in) by about 5,000 %"
}
```
Gate:
```json
{
    "criteria": "`review`",
    "fixed_at": null,
    "kind": "review",
    "tolerance": null
}
```
Replicated evidence:
NOT RUN: result file absent.

## RA.7

9 m choking R_down ≈ 16 in

Published:
```json
{
    "kind": "text",
    "text": "9 m choking R_down ≈ 16 in"
}
```
Gate:
```json
{
    "criteria": "`rel` 5e-2",
    "fixed_at": null,
    "kind": "rel",
    "tolerance": 0.05
}
```
Replicated evidence:
NOT RUN: result file absent.

## Assumptions
```json
[
    {
        "affects": [
            "R3.1",
            "R3.2",
            "R3.3",
            "R3.4",
            "R3.5",
            "R3.6",
            "R3.7",
            "R3.8",
            "R3.9"
        ],
        "id": "A-01",
        "text": "The fluid is LOX at 320 km: density 1141 kg/m^3 (thesis section 2.3.2), surface tension 0.0132 N/m (Table 5.3); gas density 0."
    },
    {
        "affects": [
            "R3.1",
            "R3.2",
            "R3.3",
            "R3.4",
            "R3.5",
            "R3.6",
            "R3.7",
            "R3.8",
            "R3.9"
        ],
        "id": "A-02",
        "text": "Contact angle 0 on the tank wall; the gas is the evolved body; the tank wall is a one-sided constraint (the zero-vane conventions)."
    },
    {
        "affects": [
            "R3.1",
            "R3.2",
            "R3.3",
            "R3.4",
            "R3.5",
            "R3.6",
            "R3.7",
            "R3.8",
            "R3.9"
        ],
        "id": "A-03",
        "text": "Mesh refined until the critical fill moves less than its tolerance between two refinement levels."
    },
    {
        "affects": [
            "R3.1",
            "R3.2",
            "R3.3",
            "R3.4",
            "R3.5",
            "R3.6",
            "R3.7",
            "R3.8",
            "R3.9"
        ],
        "id": "A-04",
        "text": "Task46 preliminary spherical design inputs use a centred spherical gas seed and liquid fill 0.5 solely as a starting document, not a critical fill result. Units are SI metres/N per metre/kg per cubic metre; LOX density1141 and tension0.0132 follow A-01,gas density0. Base coefficient hydrostatic; campaign must run both coefficients. Mesh length0.4R,one refinement,2000 iterations and1e-7 absolute energy-change tolerance are initial schedules,not certified mesh convergence. Thesis PDF still required for capsule/vane reconstruction."
    }
]
```

## Discrepancies
```json
[
    {
        "evidence": [
            "G-GG2 real engine, Task29: B=1.5588457268119895, L=1; hydrostatic rise 0.20110808086205512 vs oracle 0.20111774791850137; published rise 0.45093248315396384 vs oracle 0.45104087280627464. Both converged without degenerate facets and replayed exactly in fresh CLI at 1e-12. Hydrostatic follows B and published follows 2B. See planning/agent/validation/checkpoint-B/checks.txt. G-GG0 and all four required G-GG1 wall cases also pass after D-218/D-219, with maximum wall parity relative error 9.822690645101072e-16 at fixed 1e-10. Checkpoint B awaits user approval; no Chapter3 replication claimed."
        ],
        "finding": "Eqs. 3.5-3.10 (and Collicott Ch. 18) use energy density 3*rho*omega^2*z^2 (q3 = rho*omega^2*z^3). Integrating a = 3*omega^2*z gives potential (3/2)*omega^2*z^2, consistent with thesis Eq. 2.12. Chapter 3 may therefore use twice the hydrostatic gravity gradient.",
        "id": "D-01",
        "plan": "G-GG2 determines the pressure law for each coefficient; run and report every Chapter 3 target with published and hydrostatic coefficients.",
        "status": "open",
        "title": "Gravity-gradient energy coefficient"
    },
    {
        "evidence": [
        ],
        "finding": "Listing A.1 uses quarter-circle area (pi/4)*R^2; Eqs. 4.2-4.3 use spandrel area R^2*(1-pi/4).",
        "id": "D-02",
        "plan": "Run both and record which reproduces Table 4.2.",
        "status": "open",
        "title": "Vane cross-sectional area"
    },
    {
        "evidence": [
        ],
        "finding": "Table 3.1 gas volume 206.12 m^3 in a 4.5 m sphere (381.70 m^3) is 54.0% gas and 46.0% liquid, rather than 45% liquid.",
        "id": "D-03",
        "plan": "Check tank discretization and the fill definition.",
        "status": "open",
        "title": "Gas volume and liquid fill"
    },
    {
        "evidence": [
        ],
        "finding": "Chapter 3 does not state density, surface tension, mesh size or tolerances.",
        "id": "D-04",
        "plan": "Use assumptions A-01 to A-03 and run surface-tension and density sensitivity sweeps.",
        "status": "open",
        "title": "Missing Chapter 3 parameters"
    }
]
```

## Run provenance (latest 200; full ledger linked)
```json
[
]
```
