# Chapter 5 source reconstruction, Task 79

The MATLAB results remain partial. Neither tested perimeter interpretation
reproduces the thesis baseline. Numerical implementation checks are separate
from agreement with the source figures; no target match is established.

The local thesis is `source/REV-Don-Terry_Veal_Thesis.pdf`, SHA-256
`358685ee5f87ab82e598fe98bef4cdb18732d7cbe34177bfe09226406947486c`.

- Printed Eqs. 5.5 and 5.6 both give negative sine slopes. Figure 5.5 instead
  shows a negative first bend and a positive second bend. Both interpretations
  are retained in the diagnostic inputs.
- Eq. 5.3 specifies the perimeter expression; Eq. 5.4 labels a dimensionless
  corner-area factor under the perimeter symbol. Eq. 5.9 then uses that factor
  for the area derivative. This does not unambiguously specify the perimeter
  and flow allocation for a combined center-post section.
- Listing A.2 uses `A_core + k_A .* R.^2` in its transient loop, alongside a
  friction expression with `2*R`. The listing does not give the initialization
  of `A_core` or establish that the steady model uses the same area offset.
  No unreported core area has been introduced into the steady reconstruction.
- The R5.3 source descriptions give ranges and qualitative pumping outcomes;
  they do not define exact scalar threshold measurements. The existing
  0.02-inch scientific gate is unchanged, and no exact references were invented.

The [1991 Jaekle paper](https://pmdtechnology.com/pdfs/AIAA91-2172.pdf),
Section V and its example discussion, distinguishes total demand from flow on
each path. Its example assigns 0.15 cubic inches per second to each vane for
a total demand of 0.30. It describes adjusting the flow division until paths
meet at a common pool radius. These details make the thesis's flow convention
a material reconstruction question. They have not been substituted into the
thesis replication inputs. The paper also distinguishes denominator choking
from a singular point where numerator and denominator both vanish.

The thesis's [Figshare citation](https://doi.org/10.6084/m9.figshare.31876594)
was checked through the public API. Its single attachment is an MP4 animation,
not MATLAB source. No animation measurements were used. Raw metadata is in
`build-mcp-gui/task79/figshare-response.json`. Direct paper downloads returned
HTTP 520; the available indexed primary text was inspected, but no downloaded
paper or full-source review is claimed.

Results, solver settings, exact hashes, and independent integral checks are in
[task79-steady.json](task79-steady.json) and
[task79-source-diagnostic.json](task79-source-diagnostic.json).
The original inputs and results are preserved. Resolve the area, perimeter,
flow allocation, and any core-area convention with source evidence before
qualifying or replacing the steady target results. No author communication
has been authorized or sent.
