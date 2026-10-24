# Chapter 3 source context

The local supplied thesis PDF matches the manifest SHA-256. These are published
references and intake notes; they are not new simulation results. Source pages
and renders remain ignored.

Section 3.3.2, pages 34–35, explicitly describes the larger sphere as having
radius 9 m, twice the 4.5 m radius. Figure 3.3 on page 36 labels 70% and 69%
liquid fill and describes gas contact with the wall as the transition.

Section 3.3.3 on page 35 gives an approximate gas target volume of 946.7 m³.
It does not print the unrounded value used in its precision claim. Keep the
comparison with that printed reference separate from the solver's residual
against its own prescribed target. The existing tolerances remain unchanged.

Table 3.1 and Equation 3.15 on page 40 describe a **zero-gravity baseline** with
gas volume 206.12 m³ and moments near zero in the sphere centred at the origin.
That page does not identify the baseline as the 45% liquid-fill gradient case.
D-03's historical comparison between this volume and the earlier 45% figures
therefore remains a question about distinct input cases, rather than established
evidence of a fill error in the thesis. Preserve the published baseline volume
and the gradient-case fill definitions separately in later runs.

The [certified probe observations](R3.1-certified-probes.json) record both
coefficient variants separately, with engine/CLI identity and source hashes.
They do not resolve the remaining Chapter 3 comparisons or replace the earlier
G-GG2 coefficient calibration. D-01 and D-03 remain open while the campaign is
incomplete.
