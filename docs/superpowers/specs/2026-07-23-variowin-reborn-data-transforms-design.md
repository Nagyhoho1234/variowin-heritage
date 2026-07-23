# VarioWin Reborn — Data Transforms Design

## Background

Variograms computed on raw, skewed data (typical of assay grades — gold, silver, metal
concentrations) are notoriously unstable and prone to the "proportional effect" (variance scales
with the local mean), producing noisy experimental variograms that are hard to model. Standard
geostatistical practice is to transform the data before computing the variogram: either a **log
transform** (simple, works well for roughly log-normal data) or a **normal-score transform**
(rank-based, works for any distribution shape, guarantees the transformed values are exactly
standard normal). This is ranked-#4 in the whole-codebase improvement-ideation review.

`Project` (`VarioWinReborn/src/gui/Project.hpp`/`.cpp`) is the app's shared document model: a
loaded `vw::Dataset`, an optional decluster result, an optional computed `vw::ExperimentalVariogram`,
and an optional fitted `vw::VariogramModel`. This doc designs where a transform step fits into that
pipeline and exactly what it does.

## Goal

Let a user apply **None / Log / Normal-Score** to the loaded dataset's value column from the Data
tab, before computing an experimental variogram. The choice should be a `Project`-level "recipe"
setting (like decluster method and variogram compute params already are, per Plan 12), so it is
part of `.vwproj` save/load and so downstream tabs (Variogram, Model, Grid Display) automatically
see transformed values with zero extra wiring, via `Project`'s existing `datasetChanged` signal.

## Scope

**In scope:**
- `vw::transform::applyLogTransform` / `vw::transform::applyNormalScoreTransform` — pure,
  Project-independent functions in a new small core library (`vw_transform`, alongside
  `vw_geometry`/`vw_variogram`/`vw_model`), operating on plain `std::vector<double>` so they're
  testable with hand-verified fixtures independent of `Project`/GUI plumbing.
- `Project::applyTransform(kind, logShift)` — applies the chosen transform to the dataset's value
  column **in place**, invalidates the computed variogram (values changed), and reuses the
  existing `datasetChanged`/`variogramChanged` signals (no new signal, no new tab wiring needed
  beyond the Data tab's own new controls — every tab that already reacts to `datasetChanged`
  reacts correctly to a transform too, since from their point of view it looks exactly like the
  same in-place mutation pattern `declusterCell` already uses for weights).
- `DataTabWidget` gets a new "Transform" group box: a `None/Log/Normal Score` combo, a log-shift
  spin box (enabled only for Log), an "Apply Transform" button, and a status label — placed after
  the existing "Cell Declustering" group box, matching the natural pipeline order (Load → Decluster
  → Transform → switch to Variogram tab → Compute).
- The chosen transform (kind + log shift) becomes part of the `.vwproj` recipe (Plan 12), replayed
  on load exactly like decluster method/variogram compute params already are.
- Re-running declustering after a transform has been applied resets the transform back to `None`
  (see "Declustering interaction" below) — a real, deliberate invalidation, not an oversight.

**Out of scope (explicitly deferred, not silently dropped):**
- Back-transformation / kriging. This codebase has no estimation (kriging) step yet — it stops at
  variogram modeling (see "Forward-only, no back-transform bookkeeping needed today" below). The
  normal-score transform's forward mapping is still stored (see below) so a future kriging plan
  doesn't have to re-derive it, but nothing today consumes it.
- Transforming multiple value columns / multivariate transforms — this codebase's `Dataset` and
  every existing pipeline stage (decluster, compute, model) already work off a single value column
  (`variableIndex` hardcoded to `0` throughout `Project`); this feature doesn't change that.
- A user-supplied arbitrary transform expression — only Log and Normal-Score, matching the two
  named in the ideation item.

## Where the transform inserts into the pipeline

Today: `loadGeoEas`/`loadVectorFile` → `declusterCell`/`declusterPolygon` (optional) →
`computeVariogram` → `setModel`.

New: `loadGeoEas`/`loadVectorFile` → `declusterCell`/`declusterPolygon` (optional) →
**`applyTransform`** (optional) → `computeVariogram` → `setModel`.

Transform sits **after** declustering, not before, for a specific, investigated reason (not a
guess) — see the next section.

## Declustering interaction: transform must run AFTER decluster, using its weights

Checked `vw::geometry::declusterCell`/`cellWeightsForSize`
(`VarioWinReborn/src/core/vw_geometry/src/cell_declustering.cpp`): cell declustering's weights
depend **only on point (x, y) positions and cell occupancy counts** — the `variableIndex` parameter
threaded through `declusterCell(dataset, variableIndex, params)` is accepted but never read inside
`cellWeightsForSize` or the size-selection loop. So declustering is unaffected by which values (raw
or transformed) a point carries — decluster first, transform second, with no risk of a circular
dependency either way, purely on principle.

But the reverse dependency is real and matters: standard geostatistical practice computes a
normal-score transform using **declustered weights** when available, precisely to avoid the
transform itself inheriting sample-clustering bias (a cluster of dense samples in a high-grade zone
would otherwise pull the empirical CDF — and therefore every point's normal-score value — toward
that zone's values, exactly the effect declustering exists to correct for). `vw::Dataset::points()`
already carries a per-point `weight` field, defaulting to `1.0` and overwritten in place by
`declusterCell`/`declusterPolygon`. `Project::applyTransform` reads each point's **current**
`weight` when it builds the normal-score mapping — so if declustering has already run, the
transform automatically uses those weights; if not, every weight is `1.0` and the weighted formula
below reduces exactly to the standard unweighted case. No separate "use declustered weights?"
toggle is needed — it falls out for free from reading whatever weight the dataset already carries
at the moment `applyTransform` is called.

**Consequence:** if a user re-runs declustering (different method or parameters) *after* already
applying a normal-score transform, the previously-computed mapping was built from stale weights.
`Project::declusterCell`/`declusterPolygon` therefore reset `dataTransform_` back to `None`
(restoring the untransformed values) exactly like they already reset `variogram_` — this is a
direct, deliberate extension of the invalidation cascade Plan 12 already established (dataset
reload resets decluster+variogram; decluster resets variogram), not new machinery. The user must
explicitly re-click "Apply Transform" after changing declustering, which is the correct behavior:
silently re-applying it automatically would hide from the user that their normal-score-transformed
values just silently changed underneath a variogram they may already be looking at.

## Log transform: `ln(value + shift)`

- `shift` is a user-supplied constant (default `0.0`), needed because assay/geochemical values are
  occasionally zero or negative (e.g. a below-detection-limit value coded as `0` or a background-
  subtracted measurement), for which plain `ln(value)` is undefined.
- **Guard, not silent clamp:** if `value + shift <= 0` for *any* point, `applyTransform` fails
  cleanly (returns `false`, fills `errorMessage` naming the offending point and value) and leaves
  `Project`'s state completely untouched — no partial transform is ever applied. A silently-clamped
  or skipped point would corrupt the resulting variogram without any visible sign, which is worse
  than an explicit failure the user can act on (raise the shift, or use Normal-Score instead, which
  has no domain restriction).
- Back-transform (`exp(x)`) is a trivial closed form and needs **no stored state** — deliberately
  not implemented now since nothing in this codebase consumes it yet (see below), but it's a
  one-line addition whenever it's needed.

## Normal-score transform: algorithm, tie-breaking, and stored mapping

**Algorithm** (matches GSLIB's `nscore.f` convention, the de facto standard):
1. Sort points by (current) value ascending.
2. Assign each point a **weighted Hazen plotting position**:
   `p_i = (cumWeightThroughPointI - 0.5 * w_i) / totalWeight`
   — the weighted generalization of the classic unweighted `(rank - 0.5) / n` formula, recovered
   exactly when every weight is `1.0` (i.e. no declustering was run).
3. **Ties** (points with exactly equal current values — common in assay data with detection-limit
   censoring or coarse rounding): the whole tied group is treated as a single combined weight mass
   and assigned **one shared plotting position at its midpoint** — equivalent to averaging each
   tied point's individual `p_i`. This is the standard "average rank" tie-breaking convention; it
   keeps the transform well-defined (a point's transformed value never depends on its arbitrary
   position within a tied group) and gives every tied point an identical transformed value, matching
   what a user would expect ("these two measurements are the same value, they should transform to
   the same value").
4. `transformedValue_i = Φ⁻¹(p_i)`, the standard normal inverse CDF (probit function), evaluated
   via **Acklam's rational approximation** (public-domain, well below 1e-7 error across the full
   `(0,1)` domain) — avoids pulling in a statistics library for one function, matching this
   codebase's existing minimize-dependencies bias.

**Stored forward mapping:** unlike the log transform, a normal-score transform has no closed-form
inverse — reversing it means looking up (or interpolating between) the original values that
produced a given transformed value. `Project` stores the sorted, de-duplicated
`(originalValue, transformedValue)` pairs (`vw::transform::NormalScoreLookupEntry`, one entry per
*unique* original value — tied points collapse to one entry since they share a transformed value)
as a simple sorted `std::vector`, enabling linear interpolation for a future back-transform. This
is the simplest correct structure: no interval tree or spline needed for a monotonic 1-D mapping,
and the vector is cheap to rebuild from scratch every time `applyTransform` runs (same
"recompute-from-recipe, don't persist derived state" philosophy Plan 12 already established for
decluster/variogram results) — so `.vwproj` does **not** persist this table, only the transform
*kind* and *log shift* (the recipe), exactly like decluster/variogram compute params.

## Forward-only, no back-transform bookkeeping needed today

Checked `VarioWinReborn/src/io/gslib/src/variogram_export.cpp`
(`vw::io::gslib::formatVariogramModel`) — the *only* GSLIB export path in this codebase. It exports
a **fitted variogram model's structure parameters** (nugget/sill/range/angle as a GSLIB `.par`-style
block) — it does **not** export raw or transformed data values at all. Also checked
`GridTabWidget`/`ModelTabWidget` for any other export path (`Grep` for `export`/`Export` across
`src/gui`) — the only other export is Grid Display's GeoTIFF export of a *rasterized model surface*
(fitted-model values on a grid), again not raw dataset values. And this codebase has **no kriging /
estimation step** — it is a variogram-computation-and-modeling tool, full stop, through all 12 prior
plans.

Conclusion: a transform's effect is entirely internal to variogram computation (and, downstream,
whatever chart/table displays a variogram or a model fit to it) — it is a **forward-only, display-
time concern** for this codebase as it exists today. Nothing needs an inverse-transform applied to
it before export, because nothing currently exports raw/estimated point values. This is *why* the
normal-score lookup table above is worth storing cheaply (a future kriging plan will want it) but
not worth wiring into any export path *now* — there is no export path that would consume it.

## `Project` state changes

New fields (mirroring Plan 12's recipe-tracking pattern exactly):
- `std::vector<double> originalValues_` — the raw, as-loaded value column, parallel to
  `dataset_->points()`, captured once at load time. `applyTransform` always transforms **from**
  this, never from the dataset's current (possibly already-transformed) values — so switching
  between `None`/`Log`/`Normal-Score`, or changing the log shift, is always a clean re-derivation,
  never a compounding double-transform bug (e.g. `ln(ln(x))`).
- `vw::transform::TransformKind dataTransform_` (`None`/`Log`/`NormalScore`) + `double
  dataTransformLogShift_` — the recipe, persisted in `.vwproj`.
- `std::vector<vw::transform::NormalScoreLookupEntry> normalScoreLookupTable_` — derived, not
  persisted (see above).

`applyTransform(kind, logShift, errorMessage)`:
- Returns `false` without effect if `hasDataset()` is false, or (Log only) if any
  `originalValues_[i] + logShift <= 0` (see Log transform guard above) — no partial mutation either
  way, computed into a local buffer first and only written into `dataset_` on success.
- On success: overwrites `dataset_->points()[i].values[0]` for every point from the freshly
  computed transformed values, records the recipe, rebuilds `normalScoreLookupTable_` (empty
  unless `kind == NormalScore`), resets `variogram_`/`lastComputeParams_` (values changed, so any
  previously computed variogram is stale — same reasoning `declusterCell` already uses for
  invalidating `variogram_`), and emits the **existing** `datasetChanged()` + `variogramChanged()`
  signals — no new signal is introduced.
- `loadGeoEas`/`loadVectorFile` reset `dataTransform_` to `None` and repopulate `originalValues_`
  from the freshly loaded dataset, exactly like they already reset decluster/variogram state.
- `declusterCell`/`declusterPolygon` reset `dataTransform_` to `None` (restoring
  `dataset_`'s values from `originalValues_`) for the reason explained above.

## GUI placement

`DataTabWidget` gains a "Transform" `QGroupBox` (mirroring the existing "Cell Declustering" group's
structure exactly), placed immediately after it:
- `transformCombo_` (`None`/`Log`/`Normal Score`)
- `logShiftSpin_` (enabled only when `Log` is selected, default `0.0`, wide range to accommodate
  any dataset's magnitude)
- `applyTransformButton_`
- `transformStatusLabel_` (success message, or the guard-failure error message verbatim)

Clicking "Apply Transform" calls `project_->applyTransform(...)` and refreshes the data table (same
explicit-`refreshTable()`-after-mutation pattern `runDeclustering` already uses — `DataTabWidget`
doesn't otherwise listen to `datasetChanged` broadly, matching its existing, deliberate design).
`refreshFromProject()` (added by Plan 12 for toolbar-driven project loads) is extended to also
restore `transformCombo_`/`logShiftSpin_` from `Project::dataTransform()`/
`dataTransformLogShift()`, exactly like it already restores the decluster controls.

## `.vwproj` recipe format addition

```json
"transform": { "kind": "log", "logShift": 1.0 }
```

`kind` is `"none"` (or the section omitted entirely — matching the existing convention that a
never-touched recipe field's section is simply absent), `"log"`, or `"normalScore"`. `logShift`
present only for `"log"`. Replayed in `Project::loadFromFile` between the decluster-replay and
variogram-replay steps (mirroring the pipeline order above) via `applyTransform` — no parallel
compute path, matching Plan 12's established replay philosophy exactly.

## Testing approach

- **Core algorithm** (`vw_transform`, standalone, no `Project`/GUI dependency): hand-verified
  fixtures chosen so expected values are either exact mathematical identities (median plotting
  position `p=0.5` maps to `z=0` exactly; `ln(e^k) = k` exactly for integer `k` via
  `std::exp(k)`-constructed inputs) or well-known, widely-tabulated standard-normal quantiles
  (`Φ⁻¹(0.1) ≈ -1.2816`, `Φ⁻¹(0.9) ≈ 1.2816`, `Φ⁻¹(0.7) ≈ 0.5244`) with a deliberately generous
  tolerance (not tight 6-decimal matching) so the test targets genuine implementation bugs (sign
  errors, wrong plotting-position formula, wrong tie handling) rather than accumulated
  floating-point/approximation noise. Plus structural/property checks that don't depend on
  memorized constants at all: tied inputs produce identical outputs, outputs are monotonic in
  input order, and — for a symmetric unweighted 5-point fixture — outputs are anti-symmetric
  pairwise and their sum is ~0 (an exact consequence of `Φ⁻¹`'s symmetry about `p=0.5`, independent
  of the approximation's absolute accuracy).
- **`Project` wiring**: recipe getters after `applyTransform`; guard-failure leaves state untouched;
  re-declustering after a transform resets it to `None`; save/load round-trips the recipe (kind +
  log shift) and the reloaded dataset's values match a fresh `applyTransform` call on the
  freshly-reloaded data. Does **not** re-verify the transform math itself (already covered at the
  `vw_transform` level) — matches this codebase's existing layering (e.g. `ProjectTest` doesn't
  re-verify GSLIB declustering math either, `CellDeclusteringTest` does).
- **GUI**: `DataTabWidget`'s new controls exist with the right object names, clicking "Apply
  Transform" calls through to `Project` and updates the table/status label, `refreshFromProject()`
  restores the combo/spin from a `Project` set up directly (not through the widget) — same
  convention as every other `refreshFromProject()` test from Plan 12.

## Open question for the user

None identified. The two genuine judgment calls — normal-score tie-breaking convention (average
rank) and declustering-before-transform ordering (using current, possibly-declustered weights,
with re-decluster invalidating a stale transform) — are both standard, well-established
geostatistical practice, directly analogous to GSLIB's own `nscore.f` convention, and are resolved
above with the reasoning that led to each choice, not left for the user to arbitrate.
