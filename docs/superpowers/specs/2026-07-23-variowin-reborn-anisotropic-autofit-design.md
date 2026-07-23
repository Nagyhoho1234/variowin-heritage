# VarioWin Reborn — Multi-Direction Auto-Fit for Anisotropy Estimation Design

## Background

Explicitly deferred follow-on from Plan 11 (Anisotropic Model Fitting). Plan 11 added
`VariogramModel::evaluate(dx, dy)` (geometric-anisotropy-aware evaluation: each `NestedStructure`
gets its own `rangeMajor`/`rangeMinor`/`angleDeg`) and GUI controls (`ModelTabWidget`'s structure
table already has Minor Range and Angle columns) that let a user set anisotropy parameters by hand
while watching the multi-direction overlay chart. Plan 8 added Levenberg-Marquardt auto-fit
(`autoFitUnivariate`), but it only ever fits an **isotropic** model (`rangeMajor == rangeMinor`,
`angleDeg == 0`) against a **single** direction's experimental variogram. There is no way today to
auto-fit the anisotropy parameters themselves — a user who wants a real anisotropic model still has
to eyeball-tune minor range and angle by hand.

**Why one direction can't do this.** A single direction's experimental variogram constrains only
the *reduced* range along that one bearing — it cannot separate "the ellipse is small in this
direction because it's actually a small isotropic circle" from "the ellipse is large but this
bearing cuts across its short axis." Recovering a real, non-arbitrary 2D anisotropy ellipse
(major range, minor range, rotation angle — 3 geometric degrees of freedom) requires experimental
variograms computed in multiple directions spanning enough of the compass to constrain all three.
This is standard geostatistical practice (the same reasoning behind GSLIB/GS+ style multi-direction
anisotropy diagnosis), not something this codebase needs to invent from scratch — this design just
needs to wire it into the existing LM optimizer and multi-direction data this app already computes
(Plan 5).

## Goal

Extend the Model tab's existing "Auto-fit" flow so that, when the project's computed variogram has
enough directions, it fits nugget + each structure's `(sill, rangeMajor, rangeMinor, angleDeg)`
jointly against **all** configured directions' experimental data simultaneously — not just
`rangeMajor` against one direction, as today. When there aren't enough directions, the existing
isotropic single-direction behavior is preserved unchanged.

## Scope

**In scope:**
- `vw::model::autoFitAnisotropic` — Levenberg-Marquardt fit of nugget + per-structure
  `(sill, rangeMajor, rangeMinor, angleDeg)` against an `ExperimentalVariogram`'s directions
  (`Power` structures excluded from anisotropy per their existing physical-meaninglessness there —
  see below).
- A `countUsableDirections` helper so both the new optimizer's own validation and
  `ModelTabWidget` can decide, before calling, which fit path is applicable.
- `ModelTabWidget::runAutoFit()` extended to call the new anisotropic path automatically when the
  project has enough usable directions, otherwise falling back to the existing
  `autoFitUnivariate` path unchanged.
- A synthetic-recovery test against a known, deliberately non-trivial anisotropic model
  (non-equal ranges, non-zero, non-90°-aligned angle), matching this project's established
  auto-fit correctness pattern (Plan 8).

**Out of scope (explicitly deferred, not silently dropped):**
- Any change to `VariogramModel::evaluate` — Plan 11 already built the anisotropy-aware evaluator
  this design consumes as-is.
- Any change to how directions are computed or stored (`vw::variogram::computeExperimentalVariogram`,
  `ExperimentalVariogram`/`DirectionalVariogram`) — this plan only reads what Plan 5 already
  produces.
- A user-facing toggle to force isotropic-only fitting even when 3+ directions are configured
  (flagged as an open question below, not built here without user confirmation).
- Anisotropic fitting for `ModelType::Power` structures — Power's `rangeMajor` slot is reused as
  the exponent (0 < exponent < 2, no distance meaning at all, per the existing header comment on
  `NestedStructure`), so it has no anisotropy to fit; `evaluateStructureAnisotropic` already
  special-cases Power to fall back to the isotropic formula regardless of `rangeMinor`/`angleDeg`.
  This design's fit keeps that: Power structures are fit exactly as `autoFitUnivariate` fits them
  today (sill + bounded-logistic exponent, no minor-range/angle parameters at all), even inside an
  otherwise-anisotropic multi-structure model.
- Cokriging / bivariate anisotropy — out of scope, matches every other auto-fit/kriging feature in
  this codebase (univariate-only, `Project` always uses `variableIndex = 0`).

## Design: parameterization

### Reused from `autoFitUnivariate` (Plan 8), unchanged

- **Square reparameterization** for nugget, sill, and rangeMajor/rangeMinor: `physical = raw²`,
  guaranteeing non-negativity without a constrained optimizer. Same `1e-6` floor on initial raw
  seeds as `autoFitUnivariate` already applies, for the same reason (Plan 8's final review found
  and fixed the exact-zero-seed vanishing-gradient bug; this design reuses that fix rather than
  reintroducing the class of bug).
- **Bounded logistic transform** for Power's exponent slot (`range = 2/(1+exp(-raw))`), unchanged,
  reused verbatim for any Power structure in an otherwise-anisotropic model.
- **Central-difference numerical Jacobian**, **Gaussian-elimination LM solve with damping
  (λ, ν=2)**, and the **overall LM loop structure** (accept/reject step, λ up/down, tiny-improvement
  convergence flag) — all reused unchanged. This design is additive to `auto_fit.cpp`'s existing
  machinery, not a rewrite of it.

### New: angle parameterization

**The problem.** `angleDeg` is periodic with period **180°**, not 360° — rotating a structure's
axes by 180° maps `(dMajor, dMinor) -> (-dMajor, -dMinor)`, and `evaluateStructureAnisotropic` only
ever uses `dMajor`/`dMinor` squared (via `ratio*ratio + ratioMinor*ratioMinor`), so the model value
is invariant under `angleDeg -> angleDeg + 180`. A direct `angleDeg` parameter, optimized like any
other raw value, has two problems: (1) it needs an artificial bound/wrap (e.g. clamp to `[0,180)`)
that creates a discontinuity exactly where the optimizer is likely to need to cross (an LM step
that would naturally walk through 180°→0° gets clipped or has to jump the long way around), and (2)
unlike sill/range, there is no natural non-negativity constraint to reparameterize against — squaring
an angle doesn't mean anything physically.

**The decision: optimize `(cos 2θ, sin 2θ)` as two unconstrained raw parameters, recover `θ` via
`atan2`.** Let `a = cos(2·angleDeg·π/180)`, `b = sin(2·angleDeg·π/180)` be the two raw theta slots
for a structure's angle. To go from theta back to a physical angle:

```
angleRad = 0.5 * atan2(b, a)              // in (-pi/2, pi/2]
angleDeg = angleRad * 180/pi
if (angleDeg < 0) angleDeg += 180.0        // canonicalize to [0, 180)
```

This is the standard "double-angle" trick for periodic quantities and is mathematically cleaner
than direct-angle-with-bounds for three reasons:
1. **No boundary at all.** `(a, b)` ranges freely over all of ℝ²; `atan2` is well-defined (and
   `C^∞`) everywhere except the single point `(0, 0)`. There is no seam the optimizer can get stuck
   at or need special-cased wrap-around logic for — a 180°-crossing physical step is just an
   ordinary smooth step through `(a, b)`-space near the negative-`a` axis.
2. **The period-180° symmetry is automatically satisfied**, not layered on afterward: doubling the
   angle before taking cos/sin means `angleDeg` and `angleDeg + 180` map to the *same* `(a, b)`
   representation up to no ambiguity (`2·(angleDeg+180) = 2·angleDeg + 360`, and cos/sin are
   360°-periodic) — there is exactly one physical angle (mod 180°) per direction in `(a,b)`-space
   (excluding the origin), so the optimizer never has two different theta values fighting over
   the same physical result the way a naive `angleDeg mod 180` clamp could produce discontinuous
   gradients at the clamp boundary.
3. **No extra floor/epsilon logic is needed to avoid a degenerate zero-gradient seed** (the same
   class of bug Plan 8's final review found in the square reparameterization at a zero seed): as
   long as the initial angle guess is a real angle (which it always is — GUI spin boxes default to
   `0.0`, not NaN), `(a, b) = (cos 0, sin 0) = (1, 0)` is never `(0, 0)`, so the Jacobian is
   well-defined at every realistic starting point without special-casing.

**The only singular point, `(a, b) = (0, 0)`,** corresponds to no physical angle at all and is
never used as a seed (every seed comes from a real `angleDeg`). It is reachable in principle mid-
optimization if a damped LM step overshoots through the origin, but at that point the physical
angle is maximally sensitive to `(a, b)` (infinite in the exact limit), meaning the numerical
Jacobian there is enormous and pushes the cost up sharply — LM's own damping (increase λ, shrink
the step, reject if cost doesn't improve) naturally steers away from it as a byproduct of the
existing accept/reject loop, with no additional code needed. This is analogous to the already-
accepted, already-documented ill-conditioned-stall characteristic noted in the progress ledger for
Power's sill/exponent collinearity (Plans 8/10) — a known property of this unconstrained LM
implementation on certain geometries, not something this design claims to solve globally, and not
blocking for the realistic seeds this feature will actually be given (a user's current hand-set
angle value, defaulting to `0.0`).

**Alternative considered and rejected: direct `angleDeg` with clamping/wrapping.** Rejected because
it reintroduces exactly the boundary-discontinuity problem the `(cos 2θ, sin 2θ)` trick avoids for
free, for no benefit — the double-angle approach costs one extra raw parameter per anisotropic
structure and is a well-established technique for periodic optimization variables.

### Theta layout

```
theta[0] = nugget_raw

For each structure s (in order), if type == Power:
    theta[k]   = sill_raw
    theta[k+1] = exponent_raw   (bounded logistic, as in autoFitUnivariate)
    // 2 raw params, no minor-range/angle -- matches evaluateStructureAnisotropic's own Power
    // fallback to isotropic

For each structure s, if type != Power:
    theta[k]   = sill_raw
    theta[k+1] = rangeMajor_raw
    theta[k+2] = rangeMinor_raw
    theta[k+3] = angle_a   (= cos 2*angleDeg, unconstrained)
    theta[k+4] = angle_b   (= sin 2*angleDeg, unconstrained)
    // 5 raw params
```

`buildModel(theta, types)` walks this layout in order, producing a `vw::VariogramModel` exactly as
`autoFitUnivariate`'s own `buildModel` does today, just with the richer per-structure fields for
non-Power types.

## Design: residual construction across multiple directions

**Concatenate all directions' usable lag bins into one residual vector**, each residual using
`VariogramModel::evaluate(dx, dy)` — never the isotropic `evaluate(lag)` — with `(dx, dy)` computed
from that bin's own direction and lag distance:

```
dirRad = direction.directionDeg * pi / 180
dx = bin.meanDistance * cos(dirRad)
dy = bin.meanDistance * sin(dirRad)
residual = sqrt(bin.pairCount) * (model.evaluate(dx, dy) - bin.variogramValue)
```

This is a direct generalization of `autoFitUnivariate`'s existing per-lag residual (which uses
`model.evaluate(lag)`, the isotropic overload, because it only ever sees one direction and doesn't
need to distinguish `dx`/`dy`) — same `sqrt(pairCount)` weighting convention, same
`bin.pairCount == 0` skip, same `maxLag` filter, applied per-direction instead of to a single list.

**Per-direction weighting: none beyond the existing per-lag `pairCount` weight.** A direction is
not given any additional multiplier for "being a direction" — its lags simply appear in the same
concatenated list as every other direction's lags, each weighted by its own `pairCount` exactly as
`autoFitUnivariate` already weights lags today. This means a direction with more lag bins or higher
pair counts naturally contributes more to the total cost than a sparser direction, which is the
same behavior this optimizer already has for the single-direction case (a lag with more pairs is
already trusted more) — extending it unchanged to multiple directions is the simplest choice
consistent with existing convention, not a new decision requiring extra design.

## Design: minimum-directions requirement

**A 2D anisotropy ellipse has 3 geometric degrees of freedom per structure: `rangeMajor`,
`rangeMinor`, `angleDeg`** (sill and nugget are separate, already recoverable from a single
direction). A single direction constrains only one reduced-range number along its own bearing —
mathematically insufficient to separate ellipse size from ellipse orientation (see Background).
**Two directions** add a second reduced-range constraint but, with the rotation angle also free,
the system is still underdetermined in the fully general case (two range measurements, three
unknowns) — this only becomes solvable with two directions if the axis orientation is assumed
known in advance (e.g., locked to one of the measured bearings), which this design does not assume.
**Three or more directions**, spanning distinct bearings, is the standard minimum used in
geostatistical practice (e.g., variogram maps / rose diagrams typically sample 4+ directions at
regular angular intervals specifically so the ellipse is over-determined, not just barely
determined) to reliably fix all three geometric parameters. This design requires **at least 3
usable directions**.

**"Usable" direction:** at least one lag bin with `pairCount > 0` (and within `maxLag`, if set).
Directions configured in the Variogram tab but with zero usable lags (e.g. an empty direction, or
one entirely filtered out by `maxLag`) do not count.

**Validation, matching this codebase's established convention** (`autoFitUnivariate`'s existing
`std::invalid_argument` for "not enough usable experimental lags"):
- Throws `std::invalid_argument` if `params.structures` is empty (same as `autoFitUnivariate`).
- Throws `std::invalid_argument` if fewer than 3 usable directions exist, with a message naming the
  actual count found (e.g. `"autoFitAnisotropic: at least 3 directions with usable lags are
  required to constrain a 2D anisotropy ellipse (found 2)"`).
- Throws `std::invalid_argument` if the total number of usable lags (summed across all directions)
  is fewer than the number of free parameters (`1 + Σ (2 for Power, 5 otherwise)`), mirroring
  `autoFitUnivariate`'s existing lags-vs-params check.

**Not attempted here:** a rigorous angular-spread / conditioning check (e.g. rejecting 3 directions
that are nearly collinear, such as 0°, 1°, and 179°, which technically satisfy "3 distinct
directions" but leave the system severely ill-conditioned). This is a known, documented limitation
— the same category of accepted numeric caveat as this codebase's existing Power
sill/exponent-collinearity stall note (Plans 8/10) — not fixed in this design; a user who spaces
their configured directions reasonably (which the existing Variogram tab UI already encourages via
its per-direction angle input) will not hit it in practice, and a future robustness pass could add
a minimum-angular-spread check if it proves necessary.

## `countUsableDirections` helper

Exposed in `auto_fit.hpp` so both `autoFitAnisotropic`'s own validation and `ModelTabWidget` (which
needs to decide *before* calling which of the two auto-fit functions to invoke, not by catching an
exception and retrying) share one definition of "usable":

```cpp
// Counts how many of `experimental`'s directions have at least one usable lag
// bin (pairCount > 0, and within maxLag if maxLag > 0). "Usable" here matches
// autoFitAnisotropic's own internal filtering exactly, so a caller (e.g. the
// GUI) can decide whether autoFitAnisotropic is applicable (>=
// kMinDirectionsForAnisotropicFit) before calling it, without needing to
// catch-and-fall-back on its std::invalid_argument.
int countUsableDirections(const vw::ExperimentalVariogram& experimental, double maxLag);

inline constexpr int kMinDirectionsForAnisotropicFit = 3;
```

## GUI placement

**Decision: extend the existing single "Auto-fit" button — no new button, no new toggle.** When
`countUsableDirections(*project_->variogram(), maxLagSpin_->value()) >= kMinDirectionsForAnisotropicFit`,
`ModelTabWidget::runAutoFit()` calls the new `autoFitAnisotropic` against the full
`ExperimentalVariogram` and writes sill/rangeMajor/rangeMinor/angleDeg back into all four of the
structure table's existing columns (the Minor Range and Angle columns Plan 11 already added).
Otherwise it falls back to the existing `autoFitUnivariate` call against `directions()[0]`,
unchanged from today, writing only sill/rangeMajor (Minor Range/Angle columns untouched, exactly as
now). The status label distinguishes which path ran (e.g. "Auto-fit (anisotropic, 3 directions)
converged..." vs "Auto-fit converged...") so the user always knows which happened.

**Why this over a distinct "Auto-Fit Anisotropic" action or a mode toggle:** this mirrors how the
chart and fit-score table already behave in this same tab — both already automatically expand to
show every configured direction with zero extra user action once more than one direction exists
(see `refreshChart()`'s existing loop over `project_->variogram()->directions()`). A second button
or a checkbox would be a second decision point duplicating information the app already has (how
many directions are configured) and the existing UI already surfaces (the chart itself). One
button whose behavior scales naturally with how much directional data is available is the simplest
option and the most consistent with this tab's existing design, not a speculative addition.

## Testing approach

**`autoFitAnisotropic`, synthetic recovery (the correctness-critical test):** build a known
anisotropic model — nugget, one Spherical structure with **non-equal** `rangeMajor`/`rangeMinor`
and a **non-trivial, non-axis-aligned** angle (not `0`, not `90`) — generate noiseless synthetic
`DirectionalVariogram`s at, e.g., 4 directions (`0°, 45°, 90°, 135°`) each with several lags, each
lag's `variogramValue` computed via `trueModel.evaluate(dx, dy)` at that direction/lag (mirroring
`test_auto_fit.cpp`'s existing `syntheticFrom` helper, extended to iterate directions and use the
anisotropic evaluator). Run `autoFitAnisotropic` from a deliberately wrong initial guess (isotropic
seed, wrong sill/range, angle seeded at `0`) and assert the fitted `nugget`, `sill`, `rangeMajor`,
`rangeMinor`, and `angleDeg` all recover the true values to a tight tolerance — this project's
established auto-fit correctness pattern (Plan 8's `recoversKnownSingleStructureParameters` et
al.), extended from isotropic/single-direction to anisotropic/multi-direction.

**Other `autoFitAnisotropic` tests:** two-structure recovery (one Spherical anisotropic + one
Power, confirming Power stays isotropic-fit inside an otherwise-anisotropic model);
too-few-directions throw (2 directions → `std::invalid_argument`); empty-structures throw
(mirrors `autoFitUnivariate`'s existing test); `maxLag` filtering reduces usable directions below
the minimum → throw.

**`countUsableDirections`:** a direct unit test with directions of varying usable-lag-counts
(including a direction with only `pairCount == 0` bins, and a `maxLag` that filters out an entire
direction), confirming the count matches expectation.

**GUI (`ModelTabWidget::runAutoFit`):** two tests mirroring the module's own
`autoFitUpdatesSpinBoxesTowardBetterFit` — one with only 1-2 directions configured (confirms the
Minor Range/Angle columns are untouched, isotropic fallback path, matches today's existing
behavior/test exactly), one with 3+ directions configured (confirms Minor Range/Angle columns
change from their pre-fit values), following this codebase's established "set Project state
directly via `computeVariogram`, not by driving spin-box UI, then call `runAutoFit()` and inspect
the table" test convention (see `test_model_tab_widget.cpp`'s existing `autoFitUpdatesSpinBoxes...`
test).

## Module placement

Same file, `VarioWinReborn/src/core/vw_model/src/auto_fit.cpp` /
`VarioWinReborn/src/core/vw_model/include/vw/model/auto_fit.hpp` — `autoFitAnisotropic` is added
alongside `autoFitUnivariate`, not a new module. It shares that file's existing anonymous-namespace
`solveLinearSystem` (already file-local, reusable within the same translation unit — no export
needed, unlike LOOCV's situation which was a different file). No new CMake target; no new
dependency.

## Error handling

Matches `autoFitUnivariate`'s existing convention exactly: all precondition failures throw
`std::invalid_argument` with a specific, actionable message (empty structures, too few directions,
too few usable lags for the parameter count). `ModelTabWidget::runAutoFit()` catches
`std::exception` and reports it via `statusLabel_`, unchanged from its existing try/catch — no new
GUI-level error-handling pattern needed.

## Open questions for the user

**None identified as strictly blocking**, but one judgment call is flagged for visibility rather
than silently decided:

- **Should there be a way to force isotropic-only fitting even when 3+ directions are configured?**
  This design's default (automatic: use every configured direction once there are enough) means a
  user who has, say, 4 directions computed but has independent reason to believe the field is
  actually isotropic (and wants a simpler, more robust 2-parameter fit rather than risking the
  5-parameters-per-structure anisotropic fit's extra degrees of freedom on sparse data) has no way
  to opt out short of temporarily deleting directions in the Variogram tab. This was judged
  out-of-scope/YAGNI per the task's own instruction to ground the GUI decision in "what's simplest
  and most consistent," but a maintainer with a specific noisy-data use case in mind may want a
  toggle added — flagging so the human reviewing this design can confirm before implementation
  rather than have it added speculatively.
