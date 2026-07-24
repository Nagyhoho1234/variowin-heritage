# Kriged Grid — Design Spec

**Goal:** Give VarioWinReborn a genuine data-driven interpolated map — kriging the actual dataset
onto a regular grid — which does not exist today in 2D or 3D. Extend the kriging solver and the new
grid-filling driver to be dimension-agnostic from the start (matching every other 3D-aware core
function in this codebase), ship a 2D "Kriged Map" panel in the existing Grid tab, and leave a
tested, ready-to-consume `Grid3D` type and 3D driver for a future 3D-visualization design pass —
3D display UI is explicitly out of scope here, same boundary the original 3D core/GUI plans drew.

**Architecture:** Three core-library additions plus one GUI addition, all following established
codebase conventions:
- `ordinaryKrigingEstimate` (2D, existing, unchanged) gets a 3D sibling `ordinaryKrigingEstimate3D`
  (new `targetZ` parameter, uses `VariogramModel::evaluate(dx,dy,dz)`), matching the `-3D`-suffix
  sibling-function convention already used by `autoFit3D`, `computeExperimentalVariogram3D`,
  `cellWeightsForSize3D`.
- A new grid-filling driver, `krigGrid` (2D → `Grid2D`) and `krigGrid3D` (3D → new `Grid3D` type),
  loops target cells and calls the matching kriging solver per cell, reusing the ENTIRE dataset as
  the kriging neighborhood — the same brute-force, no-neighborhood-search approach
  `leaveOneOutCrossValidate` already uses (see Performance below), not a new nearest-neighbor
  subsystem.
- `Grid3D` (new type, `vw_types`) mirrors `Grid2D`'s shape with a Z axis added.
- `GridTabWidget` gains a fourth panel, "Kriged Map", alongside the existing Loaded/Modeled/
  Experimental panels, reusing `PixelMapWidget` exactly as the other three already do.

**Tech Stack:** C++20, Qt6 Widgets, no new dependencies — this is pure core-library math plus GUI
wiring in the same style as the rest of the app.

## Core: Dimension-Agnostic Kriging

`ordinaryKrigingEstimate3D(neighbors, variableIndex, targetX, targetY, targetZ, model)` is a direct
3D generalization: identical Gaussian-elimination kriging-system solve, `model.evaluate(dx,dy,dz)`
in place of `evaluate(dx,dy)`, same brute-force "every neighbor" convention, same exception
contract (`std::invalid_argument` on empty neighbors, `std::runtime_error` on a singular system).
Every `neighbors` point must have `z` set — callers are responsible for only calling this against a
3D dataset, exactly the same contract `cellWeightsForSize3D` already imposes on its callers.

## Core: Grid-Filling Driver

`krigGrid(const Dataset& dataset, int variableIndex, const VariogramModel& model, int gridSize) ->
Grid2D`. Unlike `rasterizeModelToGrid` (pure model evaluation, no data, so it needs a user-chosen
half-extent since there's nothing to bound it by) or `computeVariogramSurface` (an h-scatter map,
also extent-free), a kriged map is inherently data-bounded: `krigGrid` derives its grid's X/Y bounds
automatically from the dataset's own point extent (min/max X and Y, padded by a small fixed
fraction of the extent — 5%, matching this codebase's existing "pad slightly past the data" pattern
already used by `cell_declustering.cpp`'s `xo1 = xmin - 0.01` convention, generalized to a
percentage since absolute padding doesn't scale across datasets of wildly different extent). Only
`gridSize` (cells per axis) is a user parameter — no half-extent input needed, unlike the Modeled/
Experimental panels. Throws `std::invalid_argument` if `dataset.is3D()` (use `krigGrid3D` instead)
or if the dataset has fewer than 2 points (kriging needs at least 2 neighbors to form a
non-degenerate system, same floor the existing solver already effectively requires). Loops every
grid cell, calls `ordinaryKrigingEstimate` with every dataset point as a neighbor, writes
`.estimate` into the `Grid2D` cell (kriging failures on a specific cell, e.g. a singular system from
duplicate-location neighbors, propagate as an exception out of `krigGrid` — this is a genuine
computation failure the GUI should surface, not silently paper over with a blank cell).

`krigGrid3D(dataset, variableIndex, model, gridSize) -> Grid3D` is the direct analogue: requires
`dataset.is3D()`, derives X/Y/Z bounds the same way, calls `ordinaryKrigingEstimate3D` per voxel.
Core-library only in this plan — no GUI consumer, exactly like `Grid3D` itself.

## Core: `Grid3D` Type

Mirrors `Grid2D`'s existing shape and conventions exactly, with a Z axis added: constructor takes
`(nx, ny, nz, xmin, ymin, zmin, xsize, ysize, zsize)`, `at(ix,iy,iz)`/`set(ix,iy,iz)`, its own
`blankValue()` sentinel (matching `Grid2D`'s existing Surfer-DSAA-derived no-data convention). No
GDAL/Surfer/PixelMapWidget consumer for `Grid3D` in this plan — those are exactly the kind of
"genuine open design question" (2D slice viewer? something else?) the original 3D plans deferred,
and stay deferred here.

## Performance (a known, accepted characteristic, not a new problem introduced here)

`krigGrid`'s cost is `O(gridSize² × N³)` (`N` = dataset point count) — each of `gridSize²` cells
solves its own dense `N×N` kriging system, no neighborhood-search filtering, same brute-force
approach `ordinaryKrigingEstimate` already uses for `leaveOneOutCrossValidate`. For a real dataset
(e.g. the 546-point `GOSSAN.DAT` fixture) at a modest `gridSize` (21, matching the existing Modeled/
Experimental panels' own default), this is roughly the same order of magnitude as one full
leave-one-out cross-validation run — which this codebase's own `ModelTabWidget::runAutoFit`/
`runCrossValidation` comments already document as "can block this GUI thread for a minute or more"
on this exact fixture, mitigated only by a wait-cursor (no background-threading infrastructure
exists in this app). `krigGridSizeSpin_` gets the same self-imposed range cap
`experimentalGridSizeSpin_` already uses for its own O(n²)-cost concern (`2..200`, default `21`),
and `GridTabWidget`'s new "Krige from Data" action shows the same synchronous wait-cursor + status
text pattern `ModelTabWidget`'s auto-fit/cross-validation actions already establish, rather than
inventing a new mitigation. This is an accepted, pre-existing tradeoff in this app's architecture,
not a defect this plan introduces or is expected to fix.

## GUI: Kriged Map Panel

A fourth `QGroupBox("Kriged Map", this)` in `GridTabWidget`, laid out identically to the existing
three panels (form with the single `gridSize` spinbox, action button, `PixelMapWidget`, export
button): `krigGridSizeSpin_` (range `2..200`, default `21`, no half-extent input per the
auto-derived-bounds design above), `krigButton_` ("Krige Data"), `kriggedGridView_`
(`PixelMapWidget`, reusing its existing min→blue/max→red ramp unchanged), `exportKriggedButton_`
("Export Kriged (JPG/PNG/GeoTIFF)..." — same `isGeoTiffPath`-branching export logic the other three
panels already share). `krigData()` requires both `project_->hasDataset()` and `project_->hasModel()`
(kriging needs both real data and a fitted model), with a specific message for whichever is missing,
matching `showModelSurface()`'s existing "no model" message style. Also requires `!dataset->is3D()`
— for a 3D dataset, `krigData()` reports a clear "3D kriged-map display isn't implemented yet" message
rather than attempting `krigGrid` (which would throw) or silently doing nothing.

Invalidation: the kriged grid depends on BOTH dataset and model, unlike the existing three panels
(each depends on at most one of dataset/model). `handleDatasetChanged()` and `handleModelChanged()`
both gain a call to invalidate the kriged grid (`hasKriggedGrid_ = false;
kriggedGridView_->setGrid(nullptr);`), alongside their existing per-panel invalidation logic.

## Testing Strategy

- `ordinaryKrigingEstimate3D`: a hand-derivable test mirroring the existing 2D kriging test's
  ground-truth style (a small, exactly-solvable neighbor configuration — e.g. 2-3 points at
  symmetric 3D positions around a known target, an isotropic spherical model simple enough to
  hand-compute the kriging weights) — not a fitted-model round-trip test, a genuinely independent
  hand-worked number, matching this codebase's established rigor for new math.
- `krigGrid`/`krigGrid3D`: a small synthetic dataset (handful of points, known model) where the
  kriged estimate at a grid cell coinciding with an actual data point should recover that point's
  own value closely (ordinary kriging's exact-interpolation property at zero nugget) — a real,
  checkable invariant, not just "didn't crash."
- `Grid3D`: construction/accessor tests mirroring `Grid2D`'s own existing test file's structure.
- `GridTabWidget`: `krigData()` tests for the missing-dataset, missing-model, and 3D-dataset
  rejection paths, plus a happy-path test asserting `kriggedGridView_`'s grid pointer becomes
  non-null and the exact-interpolation property above holds through the full GUI call path (not
  just the core function in isolation).

## Explicitly Out of Scope

- 3D voxel/grid visualization UI (slice viewer or otherwise) — `Grid3D`/`krigGrid3D` exist and are
  tested, ready for a future dedicated design pass.
- Kriging search-neighborhood filtering (GSLIB's typical "N nearest points within radius R"
  optimization) — out of scope; this plan keeps the existing brute-force-all-neighbors convention
  `ordinaryKrigingEstimate` already established for cross-validation, accepting its cost
  characteristics as already-accepted by this codebase.
- Background/async computation — this app has no threading infrastructure; the existing
  synchronous-with-wait-cursor pattern is reused unchanged, not replaced.
- Kriging variance display (`KrigingResult::variance` exists and is computed but not surfaced as a
  second grid/map in this plan) — the estimate map is the deliverable; a variance map would be a
  natural, small follow-up but isn't requested here.
