# Project 5 math derivations: from the physics to the datafile

A reference for practicing the Team 5 presentation. Each section derives one piece of the
`.fe` files in [submission/](submission/) and ends with a one-line version you can say out loud.
Line numbers refer to [p5_AR1.5_th40_plug.fe](submission/p5_AR1.5_th40_plug.fe).

Problem: zero-gravity liquid in an infinite tube of elliptic cross-section
$x^2/a^2 + y^2/b^2 = 1$ (`aa`, `bb`), tube axis $z$, contact angle $\theta = 40^\circ$,
surface tension $\sigma = 1$.

---

## 1. Energy: why wetted area carries $-\cos\theta$

Three interfaces contribute energy: liquid–gas (free surface, area $A_f$), solid–liquid
(wetted wall, area $A_w$) and solid–gas (the rest of the wall). Wetting area $A_w$ replaces
solid–gas with solid–liquid, so up to a constant

$$E = \sigma_{LG} A_f + (\sigma_{SL} - \sigma_{SG})\,A_w .$$

Young's equation at the contact line gives $\sigma_{SG} - \sigma_{SL} = \sigma_{LG}\cos\theta$.
With $\sigma_{LG} = 1$:

$$\boxed{E = A_f - \cos\theta\, A_w}\quad(+\ \text{gap energy, section 6})$$

At $40^\circ$ the coefficient is $-\cos 40^\circ = -0.76604$: each unit of wet wall lowers the
energy, and each unit of free surface raises it. Evolver minimizes $E$ at fixed volume.

> **Say it:** "Free surface costs energy, wet wall pays energy back at cos θ per unit area, and the shape balances the two at fixed volume."

## 2. Tube size: perimeter $2\pi$ at every aspect ratio

All tubes have perimeter $2\pi$, so the wall length per unit tube length stays fixed while
AR changes. The ellipse perimeter is exact in terms of the complete elliptic integral of the
second kind:

$$P = 4a\,E(m),\qquad m = e^2 = 1 - \frac{b^2}{a^2} = 1 - \frac{1}{\mathrm{AR}^2}.$$

Setting $P = 2\pi$:

$$a = \frac{\pi}{2E(m)},\qquad b = \frac{a}{\mathrm{AR}}.$$

| AR | `aa` | `bb` | $L_\text{ref}=\sqrt{ab}$ | $A=\pi ab$ |
|---:|---:|---:|---:|---:|
| 1.1 | 1.047025 | 0.951841 | 0.998300 | 3.130918 |
| 1.5 | 1.188089 | 0.792059 | 0.970071 | 2.956355 |
| 3.0 | 1.410378 | 0.470126 | 0.814282 | 2.083051 |

These match lines 46–47 of each file to about $10^{-13}$.

> **Say it:** "We fixed the perimeter at 2π and solved the elliptic-integral perimeter formula for the semi-axes."

## 3. Scales: the starred quantities

The length scale is $L_\text{ref} = \sqrt{ab}$, so the cross-section area is $A = \pi L_\text{ref}^2$.
Every reported number is made dimensionless with it:

$$V^* = \frac{V}{L_\text{ref}^3},\qquad E^* = \frac{E}{L_\text{ref}^2},\qquad P^* = P\,L_\text{ref},\qquad A^* = \frac{A}{L_\text{ref}^2}.$$

$P$ has units of $\sigma/\text{length}$, hence the multiplication. The file sets the target from
$V^*$ when it loads (lines 7347–7349):

$$V = V^* L_\text{ref}^3 = 3 \times 0.970071^3 = 2.738618 \quad (\text{AR }1.5\text{ plug}).$$

> **Say it:** "Everything is scaled by the square root of a times b, so a V* of 3 is the same fill measure in every tube."

## 4. Wall geometry: level set and unit normal (lines 53–64)

Let $\rho = \sqrt{(x/a)^2 + (y/b)^2}$. The wall is the level set

$$f(x,y) = b\,(1 - \rho) = 0,$$

positive inside the tube and negative outside. The factor $b$ gives $f$ units of length.
`constraint 1` holds contact vertices exactly on $f = 0$. `constraint 2 nonnegative` uses the
same formula as $f \ge 0$, which keeps the free surface inside. Neither formula contains $z$,
so the contact line can slide along the tube.

The outward normal is the gradient of $x^2/a^2 + y^2/b^2$, normalized:

$$\nabla\!\left(\tfrac{x^2}{a^2} + \tfrac{y^2}{b^2}\right) \propto \left(\tfrac{x}{a^2}, \tfrac{y}{b^2}\right),\qquad
N = \sqrt{\left(\tfrac{x}{a^2}\right)^2 + \left(\tfrac{y}{b^2}\right)^2},\qquad
\hat n = \left(\tfrac{x/a^2}{N}, \tfrac{y/b^2}{N}, 0\right).$$

These are `NN`, `NX`, `NY`. The tiny constants inside the square roots
($\sim 10^{-24}$) only stop a divide-by-zero on the axis. The counterclockwise unit tangent
(viewed down $+z$) is $\hat t = (-n_y, n_x, 0)$.

> **Say it:** "The wall is never meshed. It is an exact level set, and its normal comes straight from the gradient of the ellipse equation."

## 5. Volume with an unmeshed wall (constraint 1 `content`)

**Divergence theorem.** For $\mathbf F = \mathbf r/3$, $\nabla\cdot\mathbf F = 1$, so for the
closed liquid region

$$V = \frac13\oint \mathbf r\cdot\hat n\,dA
= \underbrace{\frac13\sum_\text{facets}\int \mathbf r\cdot\hat n\,dA}_{\texttt{symmetric\_content}}
+ \underbrace{\frac13\iint_\text{wet wall} \mathbf r\cdot\hat n\,dA}_{\text{missing piece}} .$$

Evolver computes the first term from the free-surface facets. The wall is not meshed, so the
second term must come from an integral along the contact line.

**Collapse the wall integral to the rim.** On the wall $\hat n$ has no $z$ part, so
$p(s) = \mathbf r\cdot\hat n = n_x x + n_y y$ depends only on arc length $s$ around the
ellipse. The wall element is $dA = ds\,dz$. Integrate in $z$ from the plane $z=0$ up to the
contact line, using $\partial_z(z\,p) = p$:

$$\frac13\iint p\,dz\,ds = \oint \frac{z\,p}{3}\,ds
= \oint \frac{z\,p}{3}\,(\hat t\cdot d\mathbf r)
= \oint (-n_y H)\,dx + (n_x H)\,dy,\qquad H = \frac{z\,(n_x x + n_y y)}{3}.$$

That is exactly `c1 = -NY*H`, `c2 = NX*H`, `c3 = 0`. For a plug the two rims are traversed in
opposite directions, so the two contributions combine to $\int p\,(z_\text{top} - z_\text{bot})\,ds/3$.
For the end drop the rim is a closed loop on the wall, and the same formula is Green's theorem
in the unrolled $(s,z)$ plane.

**Sanity check (circular tube, radius $R$, plug of length $L$).** On the wall $p = R$, so the
wall term is $\tfrac13 R\cdot 2\pi R L = \tfrac23\pi R^2 L$. Each flat end disc at $z = \pm L/2$
gives $\tfrac13\cdot\tfrac L2\cdot\pi R^2$. Total $\pi R^2 L$, the correct volume.

**Sign rule.** Evolver adds a content integral along the edge's stored direction when the
edge is positive on a facet that is positive on the body. Every rim edge in all five files is
stored *reversed* relative to its facet (for example edge 1436 appears as `-1436` in face 919),
so the facet boundary direction is the one that matters here.

> **Say it:** "The divergence theorem gives volume as a flux. The facets carry their share, and the wall's share is turned into a line integral along the contact line."

## 6. Gap energy (`convex`, `gap_constant 1`)

A straight rim edge is a chord of the curved wall, so the free surface misses a thin sliver.
Without correction Evolver would lower the area by spreading vertices and widening the gaps.
For each edge on a `convex` constraint Evolver adds

$$E_\text{gap} = k\,\frac{\lVert \mathbf S \times \mathbf Q\rVert}{6},$$

where $\mathbf S$ is the edge vector, $\mathbf Q$ its projection onto the wall's tangent plane
at the tail vertex and $k$ = `gap_constant`.

**Why the 1/6.** For a chord of length $\ell$ on a wall of local radius $R$, the chord meets
the tangent at angle $\alpha \approx \ell/(2R)$, so $\lVert\mathbf S\times\mathbf Q\rVert \approx \ell^2\alpha = \ell^3/(2R)$
and $E_\text{gap} \approx \ell^3/(12R)$. The circular-segment area is
$\tfrac23\,\ell\cdot\text{sagitta} = \tfrac23\,\ell\cdot\ell^2/(8R) = \ell^3/(12R)$. So $k = 1$ gives the
true gap area. Halving $\ell$ divides each edge's term by 8 and doubles the edge count, so one
refinement cuts gap energy by 4. On the AR 1.5 plug seed it is about 0.0025.

> **Say it:** "Straight edges cut across the curved wall. The gap energy puts that missing sliver back, and it shrinks by four with each refinement."

## 7. Wetting energy and wetted area (lines 66–80)

Wetted area is the same wall integral as section 5 with $p/3$ replaced by 1:

$$A_w = \iint_\text{wet} dz\,ds = \oint z\,ds = \oint z\,(-n_y\,dx + n_x\,dy)\quad(\text{facet direction}).$$

`edge_vector_integral` follows the edge's *stored* direction, which is reversed on every rim
edge (section 5), so the file writes the negative: `q1 = NY*z`, `q2 = -NX*z`. Multiplying by
$-\cos\theta$ (with `th*pi/180` converting degrees to radians) gives the `wetting` energy:

$$E_\text{wet} = -\cos\theta\,A_w .$$

Check on the seed: `print wetting.value` and `print -cos(th*pi/180)*wetted_area.value`
both give $-4.457634$.

> **Say it:** "Wetted area is a line integral of height along the contact line, and the wetting energy is minus cos θ times that."

## 8. Pinning the axial position (`pin_axis`)

The tube is infinite, so sliding the liquid along $z$ changes nothing: a zero-energy mode that
makes the problem singular. Fix the first moment instead. Take $\mathbf G = (0, 0, z^2/2)$:

$$\nabla\cdot\mathbf G = z \quad\Rightarrow\quad \oint \mathbf G\cdot\hat n\,dA = \int_V z\,dV.$$

The wall normal has no $z$ component, so the wall adds nothing and the free facets alone give
the exact moment. A shift by $d$ changes the moment by $Vd$, so fixing it removes the
translation. After the volume ramp, `set pin_axis target pin_axis.value` locks in whatever
moment the ramp reached.

> **Say it:** "An infinite tube lets the liquid slide for free, so we fix its first moment, which is another flux integral."

## 9. The plug seed

Start from two flat discs at $z = \pm h$ spanning the cross-section. The enclosed volume is
$V = A\cdot 2h$, so

$$h = \frac{V}{2A} = \frac{2.738618}{2(2.956355)} = 0.463175,$$

which is the $z$ of vertex 1. The disc is a polygon slightly inside the ellipse, so the seed
volume is $2.737382$, a bit below the target. `fluid_solve` then ramps the target linearly in
ten steps,

$$V_k = V_\text{seed} + (V - V_\text{seed})\,\frac{k}{10},\qquad k = 1,\dots,10,$$

relaxing 5 iterations at each before refining.

> **Say it:** "The plug starts as two flat menisci a computed distance apart, and the driver walks the volume to the target before refining."

## 10. Pressure: what $P^*$ means and the prism law

Minimizing $E$ at fixed $V$ with a Lagrange multiplier,
$\delta\!\left[E - P(V - V_0)\right] = 0$, gives

$$P = \frac{dE}{dV},$$

which is what `body[1].pressure` reports. On the free surface the same condition is
Young–Laplace, $P = \sigma(\kappa_1 + \kappa_2)$. For $\theta < 90^\circ$ the menisci curve into
the liquid, so $P < 0$.

**Prism law (long plug).** Lengthen an ideal plug by $dz$ without changing its menisci. The
added volume is $A\,dz$, the added wet wall is $S\,dz$ with $S = 2\pi$, and the free area is
unchanged. So

$$P = \frac{dE}{dV} = \frac{-\cos\theta\,S\,dz}{A\,dz} = -\frac{\cos\theta\cdot 2\pi}{\pi ab} = -\frac{2\cos\theta}{L_\text{ref}^2},
\qquad \boxed{P^* = -\frac{2\cos\theta}{L_\text{ref}}}.$$

| AR | Prism-law $P^*$ | Measured $P^*$ (native replay) | Gap |
|---:|---:|---:|---:|
| 1.5 plug | $-1.57936$ | $-1.57757$ | 0.11% |
| 3.0 plug | $-1.88152$ | $-1.44683$ | about 23% |

The AR 3 disagreement is the evidence that the sharp ends are under-resolved.

**Pressure from two energies.** Continuing the AR 1.5 plug from $V^* = 3$ to $3.2$:
$\Delta E^*/\Delta V^* = (0.1639069 - 0.4796277)/0.2 = -1.5786$, between the end-point
pressures $-1.57757$ and $-1.57465$. That confirms $P = dE/dV$ numerically.

> **Say it:** "Pressure is the slope of energy with volume. For a long plug only the wet wall grows, so P* is minus two cos θ over L-ref, and AR 1.5 lands within 0.1%."

## 11. Stability check (optional slide)

At an equilibrium the first variation vanishes. Stability depends on the second variation,
the constrained Hessian. `eigenprobe 0` counts its negative, zero and positive eigenvalues, and
`ritz(-1e-3, 6)` estimates the lowest six. A negative eigenvalue means some deformation lowers
the energy. Gap energy has no second derivatives in Evolver, so the test runs with `k 0` and
restores `k 1` afterward. The submitted AR 1.5 plug showed no negative eigenvalues in that test.

> **Say it:** "No negative Hessian eigenvalues means the plug is a local minimum, not just a stationary shape."

---

### Quick reference

| Item | Formula |
|---|---|
| Energy | $E = A_f - \cos\theta\,A_w + E_\text{gap}$ |
| Semi-axes | $a = \pi/(2E(m))$, $m = 1 - 1/\mathrm{AR}^2$, $b = a/\mathrm{AR}$ |
| Scales | $L_\text{ref} = \sqrt{ab}$; $V^* = V/L_\text{ref}^3$, $E^* = E/L_\text{ref}^2$, $P^* = PL_\text{ref}$ |
| Wall normal | $\hat n \propto (x/a^2,\ y/b^2,\ 0)$ |
| Wall volume | $\oint c\cdot d\mathbf r$, $c = H(-n_y, n_x, 0)$, $H = z(n_x x + n_y y)/3$ |
| Wetted area | $\oint z\,ds$ |
| Gap energy | $k\lVert\mathbf S\times\mathbf Q\rVert/6 \approx \ell^3/(12R)$ |
| Moment pin | flux of $(0,0,z^2/2)$ $= \int z\,dV$ |
| Plug seed | $h = V/(2\pi ab)$ |
| Prism law | $P^* = -2\cos\theta/L_\text{ref}$ |
