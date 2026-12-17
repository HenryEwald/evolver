# Stabilization on main

On 2026-12-16 main merged stabilization 09770005 at d565cf32.
The merged tree matches the stabilization commit. Source A103D474160A312C
matches the final event probes. The S13 results below predate those probes.
Architecture integration and release certification remain separate. Use the [ledger](../gui/fix-ledger.md)
for individual states and the [plan](REMAINING-ISSUES.md) for acceptance criteria.
[Session evidence](../gui/validation/stabilization-s01-s02/checks.txt) includes
the incomplete wrapper run and the corrected test assumptions.

| Card | State | Result or next scope |
|---|---|---|
| S01 | Verified | FIX-026/027 already corrected in c3464bdc. Added real-window and enabled registry tests. D-226 excludes advanced actions from attachment. U2 owns nested waits. |
| S02 | Verified | FIX-032/033/034 already corrected in c3464bdc. Sentinel, autosave and two-owner recovery passed. I4 owns publication. |
| S03 | Verified scope | FIX-037 queued drains and late markers. FIX-061 partial, restart advice and fresh consent verified. Reconnect needs a decision. |
| S04 | Verified recognition | FIX-009 complete thin arc walls and tangent planes. FIX-069 CAD picking still fails under R2. |
| S05 | Verified | FIX-099 D-269 visible receipts, evolution and evolve-history passed twice. |
| S06 | Verified | FIX-098 minimized fixture now sets both wide widths and invokes folded View at 1024 px. |
| S07 | Not reproduced | FIX-101 remains open. Six fresh Settings runs passed with focus diagnostics. [S06 and S07 evidence](../gui/validation/stabilization-s06-s07/checks.txt) |
| S08 | Verified | FIX-050 warning and camera button contrast at DPR 1.5 and 2.25. Picks preserved. |
| S09 | Verified locally | FIX-102 matches a78bd330. Undo restored 35/35 and refused 69/201 parameters. Integrated on main at d565cf32. |
| S10 | Verified locally | FIX-108 requires an explicit boundary. Open loop preserved topology. Triangle 25 has edges 37,38,-39. |
| S11 | Verified locally | FIX-109 through FIX-120 verified locally. [Eight passing routes, 439/439](../gui/validation/stabilization-s11/checks.txt). The isolated pair preserves numeric values on error 6003. FIX-121/122/132/133 verified locally with 192/192 checks on six routes and 14,020 unit checks. Undeclared tags are diagnosed and declared tags retain their value. FIX-123 through FIX-127 verified locally with 304/304 checks on ten routes and 14,028 passing unit checks. Variable writes, point flags and wetfoam2 now match 2.70a. FIX-128 through FIX-131 passed 185/185 checks on five routes, including 34 integrand probes and 234 method comparisons. Final units passed 14,032 checks in 424 suites. S11 is verified locally for all 25 issues. |
| S12 | 8 verified locally, 1 intermittent | S12 verified FIX-103 and FIX-134 through FIX-139 locally. Action search no longer sends settings while typing. Section angles follow the slider and Design faces take priority over origin guides. FIX-105 verified locally with the documented bounds-centre pivot. FIX-107 passed grouped replays with tracing but remains open after S13. R2 owns the remaining Design layout failures under FIX-140. [S12 evidence](../gui/validation/stabilization-s12/checks.txt) |
| S13 | Handoff ready | [All 49 planned routes exercised](../gui/validation/stabilization-s13/checks.txt) across 11 stable runs. 47 passed. R2 failures remain in CAD conversion (FIX-069) and Design layout (FIX-140). Apply focus passed this time (FIX-106). FIX-101 and FIX-107 remain intermittent. R3 needs fresh certification. |

[Ledger comparison](../gui/validation/stabilization-events/ledger-titles.csv) pairs the 27 conflicting IDs by number for disambiguation only. Architecture 2ce99366 contains FIX-102 and T3. Main includes the FIX-102 change. T3 remains separate. The local ownership review found 45 verified, FIX-061 partial and FIX-101/107 open.

[Event traces](../gui/validation/stabilization-events/checks.txt) matched all 54 popup samples and all three History completions by request. Both issues remain open pending a traced recurrence.

[Timing follow-up](../gui/validation/stabilization-timing/checks.txt) on 2026-12-16 left FIX-101 and FIX-107 open. Six Settings windows and two History probes passed. The group still failed R2 FIX-069. Architecture records the History failure as FIX-125. Reconcile divergent ledger IDs FIX-103 through FIX-129 by branch and title before integration.

[S08 and S09 evidence](../gui/validation/stabilization-s08-s09/checks.txt)
includes the S04 dome correction and 13,985 passing unit checks. S13 grouped Evolve History passed 19/19 with tracing. R2 has the Apply focus report FIX-106.

New FIX-104 corrected locally and verified. The in-session PowerShell observer
now records route digests. No application regressions found in seven selected
routes for S01 and S02. [S03 through S05 evidence](../gui/validation/stabilization-s03-s05/checks.txt)
records 239 passing unit checks and seven passing routes across builds.
CAD conversion still fails 5 of 51 checks. Architecture R2 owns FIX-069
and selection FIX-003. See [next session](NEXT-SESSION.md).

[B1 integration review](../gui/validation/stabilization-events/checks.txt) on 2026-12-16 confirmed architecture committed slice 1 at ccc7a0ee. Its History pilot passed 19/19. B1 integration remains pending. No new traced FIX-101 or FIX-107 failure surfaced. All 27 ledger title conflicts remain.
