# VarioWin Reborn — Leave-One-Out Cross-Validation Design

## Background

Ranked-#5 in the whole-codebase improvement-ideation review. Classic geostatistical LOOCV: for
each data point, remove it, use ordinary kriging (OK) — the fitted `vw::VariogramModel` plus the
remaining points — to estimate a value at the removed point's location, then compare the kriged
estimate to the actual removed value. This produces per-point error statistics (error, kriging
variance, standardized error) and summary statistics (mean error, mean squared error, mean/stddev
of standardized error) that tell a user whether their fitted model is any good at actually
predicting unseen values, not just fitting the experimental variogram curve.

## Feasibility investigation (done first, before any design)

**Does kriging exist anywhere in this codebase already?** No. `Grep` for `krig`/`Krig`/`KRIG`
across `VarioWinReborn/src/` returns zero matches. `Glob` over `VarioWinReborn/src/core/` shows
four modules (`vw_geometry`, `vw_model`, `vw_types`, `vw_variogram`) and no kriging module of any
kind. Confirmed via direct source inspection, not just a name-search miss.

**Does the original 1996 DOS VarioWin package (`ZZ_Dos/VARIOWIN`) have a "Cross Validation" tool,
as the ideation item's framing assumed?** No — checked directly, not assumed. `HISTORY.TXT` in
that folder describes exactly four programs across all versions: Prevar2D (declustering/
preprocessing), Vario2D+PCF (experimental variogram), Model (model fitting), and Grid Display —
no fifth cross-validation program is ever mentioned, in any version 1.0 through 2.21. ASCII strings
were extracted directly from the four `.EXE` binaries (`PREVAR2D.EXE`, `VARIO2DP.EXE`, `MODEL.EXE`,
`GDISPLAY.EXE`) and the `.HLP` help file to check for any hidden cross-validation feature inside an
existing program. Every "CROSS"-prefixed string found (`CROSS VARIOGRAM CLOUD`, `CROSS VARIOGRAM
SURFACE`, `Cross Directional Variogram`, `All selected (cross) variograms must relate to the same
variable(s)`, ...) is about **bivariate cross-variography** (two-variable co-regionalization
modeling — the `CROSS.VAR`/`CROSS.MOD`/`CROSS.GRD` files scattered through `ZZ_Dos/zz_old/RÉGI/`
are this same feature's output files from real historical use, not cross-validation output). No
"valid" or "krig" string appears anywhere in any of the four executables.

**Conclusion:** this is a genuinely new capability for VarioWinReborn, not a port of an existing
1996 feature. Its design is grounded in the standard geostatistical definition of LOOCV via
ordinary kriging (as used by GSLIB's `kt3d`/`xvalid`-style tools and every modern geostatistics
textbook), not in original-software behavior — there is no original behavior to match here.

**Does this codebase have a reusable Gaussian-elimination linear solver?**
`VarioWinReborn/src/core/vw_model/src/auto_fit.cpp` has `solveLinearSystem(A, b)` (partial-pivot
Gaussian elimination, throws on near-singular pivot) — but it lives in an anonymous namespace
private to that translation unit, not declared in `auto_fit.hpp`. It cannot be called from new code
without either exporting it (a change to an already-shipped, tested module, adding risk for no
benefit) or writing a fresh copy. Given its small size (~35 lines) and this project's established
pattern of keeping such helpers as file-local anonymous-namespace details (matching how
`auto_fit.cpp` itself does it), the plan below writes a fresh copy inside the new kriging module
rather than modifying `auto_fit.cpp`'s module boundary.

**Scope assessment: how large is "basic ordinary kriging, single point at a time, brute-force
use-all-points"?** Small. It needs: (1) a kriging-matrix builder using
`VariogramModel::evaluate(dx, dy)` (already exists, anisotropy-aware, from Plan 11) for every pair
of remaining points plus one Lagrange-multiplier row/column, (2) the same Gaussian-elimination
solve pattern already proven correct in `auto_fit.cpp`, (3) a thin per-point estimate/variance
computation from the solved weights. No kriging *grid*, no search neighborhood, no octant search,
no k-nearest-neighbor filtering — every one of those is explicitly out of scope for LOOCV's narrow
use case (validate the model against the exact points already in hand, not paint a surface).
Verdict: fold it into this plan as Task 1, a prerequisite that Task 2 (LOOCV itself) depends on,
rather than a separate blocking plan.

## Goal

A "Cross-Validate" button in the Model tab that runs LOOCV against the project's current dataset
and fitted model, producing a per-point results table (location, actual, estimate, error, kriging
variance, standardized error) and summary statistics (mean error, MSE, mean/stddev of standardized
error).

## Scope

**In scope:**
- `vw::model::ordinaryKrigingEstimate` — a single-point OK solver: given a list of neighbor
  points, a target location, a variable index, and a `VariogramModel`, returns the OK estimate and
  kriging variance. Brute-force (uses every passed-in neighbor, no search-neighborhood filtering).
- `vw::model::leaveOneOutCrossValidate` — for each point in a `Dataset`, removes it, calls
  `ordinaryKrigingEstimate` against every other point, and records per-point + summary statistics.
  A single point's numerically singular OK system (e.g. two neighbors at the exact same location)
  is caught and marked as a skipped/failed point, not allowed to abort the whole run.
- Model tab GUI: a "Cross-Validate" button, a results table, and a summary label.
- Ground-truth numerical test: a hand-computed 3-point spherical-model OK example (worked out in
  full below), not just an internal-consistency check.

**Out of scope (explicitly deferred, not silently dropped):**
- Kriging *grids* / surfaces (a full Grid Display-style "krige the whole study area" feature) —
  LOOCV only ever kriges at the dataset's own point locations, one at a time. A general kriging-grid
  engine (with search neighborhoods, octant search, block kriging, etc.) is a much larger separate
  feature, not needed here and not built here.
- Search-neighborhood optimization (k-nearest, radius search, octant search) — brute-force
  use-all-remaining-points is used throughout, matching the ideation item's own framing of what a
  minimal, correct LOOCV needs. Left as a possible future performance follow-up (see Performance
  note below), not attempted now.
- Cokriging / cross-validation of cross-variograms (bivariate) — out of scope; `Project` is
  univariate-only today (`computeVariogram` always uses `variableIndex = 0`), and this plan matches
  that scope exactly.
- Declustering weights are **not** used in the kriging system. `DataPoint::weight` is a
  declustering weight used only for pair-weighting in experimental variogram estimation (see
  `vw::variogram::computeExperimentalVariogram`); ordinary kriging's own weights (`λ_i`) are solved
  fresh from the variogram model and locations, independent of any declustering weight, matching
  standard OK theory (weighted/declustered kriging is a distinct, more advanced technique, not
  requested here).

## Kriging math: matrix formulation (the correctness-critical part)

**Formulation choice: semivariance-direct, not covariance-converted.**

The two standard ways to write the ordinary kriging system are algebraically equivalent for a
model with a finite total sill:
- **Covariance form:** `C_total = nugget + Σ sill_k`, `C(h) = C_total - γ(h)`, solve `C·λ = c₀`.
- **Semivariance-direct form:** solve `Γ·λ = γ₀` directly, no conversion.

This codebase's `VariogramModel` supports `ModelType::Power`, which is **unbounded** — its
variogram is `sill · h^exponent` with no finite sill/range (see `variogram_model.cpp`'s
`evaluateStructure`, the `Power` case, and its header comment: "Power: no meaningful anisotropy...
rangeMajor reused as the exponent"). A model containing a Power structure has no well-defined
`C_total`, so the covariance-form conversion is not generally valid for every model this app can
express. The semivariance-direct form has no such requirement — it is the more general, always-
correct formulation regardless of whether the model is bounded — so **this design uses the
semivariance-direct form** throughout. (For a purely bounded model the two forms agree exactly;
this choice costs nothing in the common case and is strictly more correct in the uncommon one.)

**The system.** For `n` neighbor points remaining after removing the target point `x₀`, with
weights `λ₁..λₙ` and Lagrange multiplier `μ`:

```
Σⱼ λⱼ·γ(xᵢ, xⱼ) + μ = γ(xᵢ, x₀)   for each i = 1..n
Σᵢ λᵢ = 1
```

In matrix form, an `(n+1) × (n+1)` symmetric system:

```
[ γ₁₁  γ₁₂  ...  γ₁ₙ   1 ] [λ₁]   [γ₁₀]
[ γ₂₁  γ₂₂  ...  γ₂ₙ   1 ] [λ₂]   [γ₂₀]
[  ⋮                    ] [⋮ ] = [ ⋮ ]
[ γₙ₁  γₙ₂  ...  γₙₙ   1 ] [λₙ]   [γₙ₀]
[  1    1   ...   1    0 ] [μ ]   [ 1 ]
```

where `γᵢⱼ = model.evaluate(xᵢ.x - xⱼ.x, xᵢ.y - xⱼ.y)` — the existing anisotropy-aware overload
from Plan 11, so an anisotropic fitted model is honored correctly by kriging (not silently
downgraded to isotropic, the exact bug class Plan 11's final review caught and fixed in
`rasterizeModelToGrid`). Diagonal terms `γᵢᵢ = model.evaluate(0, 0) = 0` by
`VariogramModel::evaluate`'s own existing zero-distance convention (nugget does not apply at
`h = 0`) — this is correct and required for a valid OK matrix; no special-casing needed since it
falls out of code that already exists.

**Estimate and kriging variance**, after solving for `λ` and `μ`:

```
Z*(x₀) = Σᵢ λᵢ · Z(xᵢ)
σ²_OK(x₀) = Σᵢ λᵢ · γ(xᵢ, x₀) + μ
```

**Worked hand-computed example (used as the ground-truth test)**, spherical model, sill = 1,
range = 10, nugget = 0, `γ(h) = sill·(1.5·h/a − 0.5·(h/a)³)` for `h < a`:

Three collinear points: target `T = (0,0)`, neighbor `P1 = (4,0)` value `10`, neighbor
`P2 = (9,0)` value `20`. Distances: `h(T,P1) = 4`, `h(T,P2) = 9`, `h(P1,P2) = 5`.

```
γ(4) = 1.5·0.4 − 0.5·0.4³ = 0.6 − 0.032   = 0.568
γ(9) = 1.5·0.9 − 0.5·0.9³ = 1.35 − 0.3645 = 0.9855
γ(5) = 1.5·0.5 − 0.5·0.5³ = 0.75 − 0.0625 = 0.6875
```

System (`γ₁₁ = γ₂₂ = 0`):

```
0.6875·λ₂ + μ = 0.568    (row 1)
0.6875·λ₁ + μ = 0.9855   (row 2)
λ₁ + λ₂ = 1               (row 3)
```

Subtracting rows: `0.6875·(λ₂ − λ₁) = −0.4175` → `λ₂ − λ₁ = −167/275`. Combined with
`λ₁ + λ₂ = 1`: **`λ₁ = 221/275 = 0.8036363636...`**, **`λ₂ = 54/275 = 0.1963636364...`**.
Back-substituting into row 2 (exactly, via fractions: `(11/16)·(221/275) = 221/400 = 0.5525`
exactly): **`μ = 0.9855 − 0.5525 = 0.4330`** exactly.

Estimate: `Z* = 0.8036363636·10 + 0.1963636364·20 = 11.9636363636...`

Kriging variance: `σ²_OK = 0.8036363636·0.568 + 0.1963636364·0.9855 + 0.4330 = 1.0829818182...`

This exact example (points, model params, and both expected outputs to 9 decimal places) is used
verbatim as Task 1's ground-truth test — not just an internal-consistency check.

## Module placement

New code goes in the existing `vw_model` module (`VarioWinReborn/src/core/vw_model/`), which
already depends on `vw_types` (for `Dataset`, `DataPoint`, `VariogramModel`) — no new CMake target,
no new dependency. Two new files, following `auto_fit.hpp`/`.cpp`'s existing naming convention:
- `include/vw/model/ordinary_kriging.hpp` / `src/ordinary_kriging.cpp` — single-point OK solve.
- `include/vw/model/cross_validation.hpp` / `src/cross_validation.cpp` — the LOOCV loop, depends
  on `ordinary_kriging.hpp`.

## GUI integration: Model tab

`ModelTabWidget` (`VarioWinReborn/src/gui/ModelTabWidget.hpp`/`.cpp`) is the natural home — LOOCV
validates a fitted model against the loaded dataset, exactly like `runAutoFit()` already fits a
model against the computed experimental variogram in the same tab. New: a "Cross-Validate" button,
a `QTableWidget` (columns: X, Y, Actual, Estimate, Error, Kriging Variance, Standardized Error),
and a summary label (mean error / MSE / mean & stddev of standardized error). Requires
`project_->hasDataset()`, `project_->dataset()->pointCount() >= 2`, and `project_->hasModel()`
with at least one structure — mirrors `runAutoFit()`'s existing precondition-check-then-
`statusLabel_` pattern exactly.

**Performance note (accepted limitation, not a blocker).** Brute-force LOOCV is `O(n)` OK solves,
each `O(n³)` (Gaussian elimination on the `(n-1+1)×(n-1+1)` system) — `O(n⁴)` total. For the
project's largest existing fixture (`GOSSAN.DAT`, 546 points) this is on the order of tens of
seconds of single-threaded CPU work. This is consistent with the task's own framing (brute-force,
no search-neighborhood optimization is the deliberately narrow, small scope for this feature) and
with every other compute in this codebase (auto-fit, variogram computation, declustering) already
running synchronously on the GUI thread with no background-threading infrastructure anywhere in
the app. No `QThread`/progress-dialog machinery is introduced here to stay consistent with that
established pattern; a status label simply reports "Running..." is not attempted (synchronous call
blocks the event loop by construction) — the button click will visibly block the UI for large
datasets, which is acceptable for a research tool used interactively rather than in a hot loop.
Parallelizing the per-point loop (each point's OK solve is fully independent — an easy `O(n)`-way
speedup on a many-core machine) is a reasonable future follow-up, explicitly not attempted here to
keep this plan's scope matching the task's "narrow use case" framing.

## Error handling

- `ordinaryKrigingEstimate` throws `std::runtime_error` if the kriging system is numerically
  singular (e.g. two neighbor points at the exact same location) — matches `auto_fit.cpp`'s own
  `solveLinearSystem` throwing convention.
- `leaveOneOutCrossValidate` catches that per-point exception internally and marks the point
  `ok = false` (excluded from summary statistics, but still listed in the results table with a
  "skipped" indicator) rather than letting one degenerate point abort the whole run — a dataset
  with a handful of duplicate/near-duplicate coincident locations (common in real survey data)
  should still produce a usable cross-validation for every other point.
- `leaveOneOutCrossValidate` throws `std::invalid_argument` if `dataset.pointCount() < 2` (need at
  least one neighbor remaining after removing the target). `ModelTabWidget`'s button click guards
  this same precondition before calling in, exactly like `runAutoFit()` already guards its own
  preconditions with an early `statusLabel_` message instead of letting an exception reach the UI.

## Testing approach

Task 1 (`ordinaryKrigingEstimate`): the hand-computed 3-point example above (estimate and variance
matched to a tight tolerance, e.g. `1e-9`); an "exact interpolator" sanity check (target coincident
with a single neighbor's location → estimate equals that neighbor's value exactly, variance zero);
a uniform-field check (every neighbor has the same value → estimate equals that value regardless of
weights, for any model); a singular-system throw check (two neighbors at the exact same location).

Task 2 (`leaveOneOutCrossValidate`): a uniform-field dataset (every point same value) → every
successful point's error is ~0; a check that the wrapper's per-point estimate for one specific
point matches a direct `ordinaryKrigingEstimate` call against the same "all other points" set
(proves the wrapper is just repeated application of Task 1, not a different, undocumented
algorithm); a degenerate-duplicate-point dataset → the duplicate is marked `ok = false` and
excluded from summary stats, but every other point still succeeds; a too-small-dataset throw check.

Task 3 (GUI): `ModelTabWidget` cross-validate button populates the results table and summary label
correctly from a known small dataset + model set directly on `Project` (not through the button) —
matching this codebase's established "regression test: must react without the widget itself being
touched" testing convention already used for `variogramChanged`/`refreshFromProject`.

## Open questions for the user

None identified as blocking. The kriging-prerequisite scope turned out small enough to fold into
this same plan (see Feasibility investigation above) rather than needing a separate go/no-go
decision. One judgment call made without asking, flagged here for visibility: declustering weights
are excluded from the kriging system itself (see Scope, above) — this is standard OK theory, not a
shortcut, but a maintainer coming from a declustering-heavy workflow could reasonably expect
weights to matter here and should be told they don't (documented in code comments and this doc, not
silently omitted).
