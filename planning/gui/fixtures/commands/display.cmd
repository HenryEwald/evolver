clip_coeff[1][1] := 1;
clip_coeff[1][4] := 0.5;
clip_view on;
printf "CLIP %.17g %.17g VIEW %g\n", clip_coeff[1][1], clip_coeff[1][4], clip_view;
clip_view off;
slice_coeff[1] := 1; slice_coeff[4] := 0.5; slice_view on;
printf "SLICE %.17g %.17g VIEW %g\n", slice_coeff[1], slice_coeff[4], slice_view;
slice_view off;
show_trans "e";
show_trans "e";
labelflag on;
printf "LABELFLAG %g\n", labelflag;
labelflag off;
facet_colors off;
printf "FACET_COLORS %g\n", facet_colors;
facet_colors on;
backcull on; printf "BACKCULL %g\n", backcull; backcull off;
transforms on; printf "TRANSFORMS %g COUNT %g\n", transforms, transform_count; transforms off;
string_curve_tolerance := 20;
printf "TOLERANCE %.17g\n", string_curve_tolerance;
thickness := 0.002; printf "THICKNESS %.17g\n", thickness;
q
q
