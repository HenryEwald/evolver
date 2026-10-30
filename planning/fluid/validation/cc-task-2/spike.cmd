// Run separately against each channel-*.fe with a 300 second timeout.
// Set th before loading a seed; changing ar after load does not rebuild it.
print ellipticE(0.5)
printf "CC_POLYGON %.17g %.17g %.17g %.17g\n",total_energy,body[1].volume,2*apoly-cos(th*pi/180)*ppoly*ell,apoly*ell
// hessian implicitly converts first. Convert explicitly before switching
// gap off, otherwise its conversion recreates the convex gap method.
convert_to_quantities
gap_constant := 0
if is_defined("gap_quant") then exec "set gap_quant info_only"
recalc
printf "CC_NO_GAP_LOAD %.17g %.17g %.17g %.17g\n",total_energy,body[1].volume,2*apoly-cos(th*pi/180)*ppoly*ell,apoly*ell
printf "CC_SEAM_BEFORE %d\n",sum(vertex where on_constraint 1 and abs(x)>lf,1)
r
g 50
r
g 100
hessian
hessian
// Additional bounded polishing; the card's two Hessians above are not a
// convergence certificate. Compare the last two energies at fixed 1e-10.
hessian
hessian
hessian
hessian
hessian
hessian
hessian
hessian
cc_prior_energy := total_energy
hessian
printf "CC_POLISH %.17g %.17g\n",total_energy,abs(total_energy-cc_prior_energy)
printf "CC_SOLVE %.17g %.17g\n",total_energy,body[1].volume
printf "CC_SEAM_AFTER %d\n",sum(vertex where on_constraint 1 and abs(x)>lf,1)
printf "CC_FLAT_TO_CAP %d\n",sum(vertex where id<=2*ring_count and cc_seed_flat and abs(x)>lf,1)
eigenprobe 0
ritz(-1e-3,6)
printf "CC_EIG %.17g %.17g %.17g %.17g %.17g %.17g\n",eigenvalues[1],eigenvalues[2],eigenvalues[3],eigenvalues[4],eigenvalues[5],eigenvalues[6]
q
q

// The main CLI has exited before the optional blocks below. Extract one
// with scripts/channel-spike.py --commands <this-file> --mode <name>.
// @begin gap-matrix
printf "CC_MATRIX %g %g %.17g %.17g %.17g\n",ring_count,th,total_energy,2*pi*a_e*b_e-cos(th*pi/180)*4*a_e*ellipticE(1-1/ar^2)*ell,body[1].volume
q
q
// @end

// @begin seam-cross
th := 30
set vertex x lf+re/1000 where id==1
set vertex y re*sqrt(1-1/1000^2) where id==1
recalc
printf "CC_SEAM_START %.17g %.17g\n",vertex[1].x,lf
g 50
printf "CC_SEAM_CROSS %.17g %.17g %d\n",vertex[1].x,lf,sum(vertex where id==1 and abs(x)<lf-1e-8,1)
hessian
hessian
eigenprobe 0
ritz(-1e-3,6)
printf "CC_EIG %.17g %.17g %.17g %.17g %.17g %.17g\n",eigenvalues[1],eigenvalues[2],eigenvalues[3],eigenvalues[4],eigenvalues[5],eigenvalues[6]
q
q
// @end

// @begin gap-hessian-error
g 1
hessian
q
q
// @end

// @begin gap-quantity-before
print gap_energy.value
q
q
// @end

// @begin gap-quantity-after
convert_to_quantities
printf "CC_GAP_TERM %.17g\n",gap_energy.value
q
q
// @end

// @begin gap-cycle
printf "CC_GAP_LOAD %.17g %.17g\n",total_energy,body[1].volume
g 100
printf "CC_GAP_ON %.17g %.17g\n",total_energy,body[1].volume
convert_to_quantities
printf "CC_GAP_TERM %.17g\n",gap_energy.value
gap_constant := 0
set gap_quant info_only
g 5
hessian
eigenprobe 0
ritz(-1e-3,6)
printf "CC_GAP_OFF %.17g %.17g\n",total_energy,body[1].volume
printf "CC_GAP_OFF_EIG %.17g %.17g %.17g %.17g %.17g %.17g\n",eigenvalues[1],eigenvalues[2],eigenvalues[3],eigenvalues[4],eigenvalues[5],eigenvalues[6]
set gap_quant energy
gap_constant := 1
g 5
printf "CC_GAP_RESTORED %.17g %.17g\n",total_energy,body[1].volume
q
q
// @end

// @begin guard
refine facet where id>2*ring_count
refine facet ff where avg(ff.vertex,z)>2
g 50
printf "CC_GUARD %.17g %.17g\n",body[2].volume,min(vertex where z>2,re-sqrt((x-maximum(minimum(x,lf),-lf))^2+y^2+eps2))
body[2].target := 0.004
g 50
printf "CC_GUARD %.17g %.17g\n",body[2].volume,min(vertex where z>2,re-sqrt((x-maximum(minimum(x,lf),-lf))^2+y^2+eps2))
body[2].target := 0.012
g 50
printf "CC_GUARD %.17g %.17g\n",body[2].volume,min(vertex where z>2,re-sqrt((x-maximum(minimum(x,lf),-lf))^2+y^2+eps2))
body[2].target := 0.036
g 50
printf "CC_GUARD %.17g %.17g\n",body[2].volume,min(vertex where z>2,re-sqrt((x-maximum(minimum(x,lf),-lf))^2+y^2+eps2))
body[2].target := 0.108
g 50
printf "CC_GUARD %.17g %.17g\n",body[2].volume,min(vertex where z>2,re-sqrt((x-maximum(minimum(x,lf),-lf))^2+y^2+eps2))
q
q
// @end
