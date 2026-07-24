# VarioWinReborn 3D Support — Phase 2: GUI Wiring — Design Spec

**Goal:** Wire the 3D core library from Plan 19 (Phase 1) into the actual GUI, so a user can build/edit
a 3D anisotropic model, pick 3D (azimuth, dip) directions, run 3D cell declustering, and persist all
of it through `.vwproj` — entirely through existing widgets, no new windows/dialogs.

**Architecture:** Extend each of `ModelTabWidget`, `VariogramTabWidget`, and `DataTabWidget` in place,
following this codebase's existing per-widget-owns-its-Qt-state pattern — no new abstraction layer, no
new `Project` signals (the existing `datasetChanged`/`modelChanged`/`declusterChanged` already fire at
the right points). 3D-only controls are shown/hidden based on `dataset->is3D()` — a new convention for
this codebase, but required by the core library's own semantics: an unset `std::optional<double>` dip
and a dip of exactly `0.0` are different, rejected-if-mismatched states, so a 3D control cannot simply
sit visible-but-defaulted-to-zero for 2D data the way the Z-column picker does.

**Tech Stack:** Same as the rest of the codebase — C++20, Qt6 Widgets, no new dependencies.

## Global Constraints

- Dual-platform: every task verified on both Windows (vcpkg) and Linux (WSL/apt) via a clean rebuild +
  full `ctest` run, per this codebase's established convention.
- No manual launching of the GUI executable under any circumstances — `ctest` only. Since this plan is
  GUI-heavy, tests must exercise widgets exactly the way this codebase's existing GUI tests already do
  (constructing the widget under test, driving it via its public Qt API/signals, and asserting on its
  state/child-widget values — see `test_data_tab_widget.cpp`'s existing Z-column-picker tests for the
  established pattern to follow for every new control in this plan).
- Every existing 2D GUI test and behavior must continue to pass/behave unchanged — this plan adds 3D
  capability, it does not modify or reinterpret any 2D behavior. In particular: for a 2D dataset (or no
  dataset loaded), the GUI must be pixel-for-pixel behaviorally identical to before this plan (all new
  controls hidden, all new dispatch branches unreachable).
- The optional-vs-zero distinction is load-bearing throughout: GUI code must never conflate "dip
  control was hidden/unused" with "dip is 0.0" — the former must always translate to
  `std::nullopt`/unset, never to a stored `0.0`.
- `.vwproj` backward compatibility: every new persisted field must default, on read, to exactly the
  value that makes an old (pre-Phase-2) file's model/directions/decluster-params reproduce their
  original 2D behavior unchanged — matching the established `cols.value("z").toInt(-1)` convention.

---

## ModelTabWidget

`structureTable_` gains 3 columns after the existing 5 (`kColumnRangeVert`, `kColumnAng2`,
`kColumnAng3`), each a `QDoubleSpinBox` wired identically to the existing 5 columns
(`setCellWidget` + `valueChanged` → `rebuildModel()`). `rangeVert`'s spin box is initialized to the
row's current `rangeMajor` value when a row is added while the dataset is 3D (mirrors
`NestedStructure`'s own default-member-initializer semantics); `ang2`/`ang3` initialize to `0.0`. All
three columns are hidden via `structureTable_->setColumnHidden(col, true)` whenever
`project_->dataset()` is null or `!dataset->is3D()`, shown otherwise.

A new private slot `refreshDimensionality()` performs this show/hide (for these 3 columns and for
`isotropicOnlyCheckBox_`, see below) and is called from: `refreshFromProject()` (existing, project-load
path) and a new connection to `Project::datasetChanged` (this widget does not currently listen to that
signal — it must start).

`isotropicOnlyCheckBox_` is hidden (not merely disabled) whenever the dataset is 3D, since "isotropic"
has no corresponding fit mode in `autoFit3D` (which always fits `rangeMajor`/`rangeMinor`/`rangeVert`
as 3 independent parameters).

`runAutoFit()` gains a 3D-first branch: if `project_->dataset()->is3D()`, build `AutoFitParams3D` with
one `FitStructureSpec3D` per table row — `initialSill`/`initialRangeMajor`/`initialRangeMinor`/
`initialRangeVert` taken from that row's spin boxes as fit starting points, `fixedAngleDeg`/
`fixedAng2`/`fixedAng3` taken from that row's Angle/ang2/ang3 spin boxes and passed through as *fixed*
inputs (never fit) — then call `autoFit3D`. Before calling, check
`vw::model::countUsableDirections(*project_->variogram(), maxLag) >= vw::model::kMinDirectionsForFit3D`
(mirroring the existing 2D anisotropic pre-check) and, if insufficient, write
`"Need at least 3 usable 3D directions to fit (currently have N)."` to `statusLabel_` without calling
`autoFit3D`. If the dataset is 2D, fall through to the existing isotropic/anisotropic logic completely
unchanged. Result write-back reuses the existing pattern (fitted values written into the row's spin
boxes, which re-triggers `rebuildModel()` via the already-existing per-cell connections); `converged`/
`stalled`/`stopped` status text is unchanged text, now also reachable via the 3D path since
`autoFit3D` returns the same `AutoFitResult` type.

## VariogramTabWidget

A new `dipSpin_` (`QDoubleSpinBox`, range −90 to 90, label `"Dip (deg, +up)"`) is added beside the
existing `directionSpin_`/`toleranceSpin_` staging fields. It is shown/hidden by the same
`is3D()`-driven convention (`refreshDimensionality()`-style, triggered off `datasetChanged`, which this
widget already listens to via `handleUpstreamDataChanged`).

`directionList_` items store their `Qt::UserRole` payload as `{dir, tol, dip}` where `dip` is an
invalid `QVariant()` when unset (2D-style direction) — never `0.0`. Item display text appends
`", dip=X°"` only when dip is present, so a user can distinguish entry types at a glance.

`addDirection()` reads `dipSpin_->value()` into the stored payload only when `dipSpin_` is currently
visible (i.e., `dataset->is3D()`); otherwise it stores an invalid `QVariant`, never `0.0`. The "list
empty, fall back to the single staging direction" path in `compute()` applies the same rule to the
staging fields.

`compute()`'s direction-building loop reads dip back the same way, setting `DirectionalParams::dipDeg`
only when the stored payload is valid.

**Error-messaging improvement (in scope, not a separate task):** `Project::computeVariogram`'s `false`
return currently surfaces a single generic `"Compute failed: no data loaded."` regardless of cause.
Since a 3D-dimensionality mismatch (e.g. a 3D dataset with a leftover 2D-style direction in the list)
is now reachable through ordinary GUI use, `compute()` gains a pre-check before calling
`computeVariogram`: if `dataset->is3D()`, confirm every direction in `directionList_`/the staging
fallback has dip set (or, for a 2D dataset, that none do); on mismatch, write a specific
`statusLabel_`-style message ("Direction N has no dip set, but the loaded dataset is 3D — every
direction needs a dip.", or the converse) instead of attempting the compute and falling back to the
generic failure text.

## DataTabWidget (declustering)

Two new `QDoubleSpinBox` fields in `declusterGroup`: `anisotropyYSpin_` (range 0.01–100, default `1.0`,
label `"Y anisotropy"`) and `anisotropyZSpin_` (same range/default, label `"Z anisotropy"`).
`anisotropyYSpin_` is always visible — `Project.cpp` already persists `CellDeclusterParams::anisotropyY`
(confirmed: `Project.cpp:430,566`), it simply had no GUI control until now, so this closes a real
pre-existing 2D gap, not a 3D-specific one. `anisotropyZSpin_` follows the `is3D()` show/hide
convention. `runDeclustering()` reads both into `CellDeclusterParams::anisotropyY`/`anisotropyZ` instead
of leaving either at its struct default.

`declusterMethodCombo_`'s "Polygonal" entry is disabled (grayed out, standard Qt technique: fetch the
item via the combo's backing `QStandardItemModel`, clear `Qt::ItemIsEnabled` on its flags) whenever the
loaded dataset is 3D, since polygonal (GEOS Voronoi) declustering is a hard 2D wall per Plan 19's own
design. If a 3D dataset is loaded while "Polygonal" was already selected (carried over from a prior 2D
session), the combo is reset to "Cell" and `declusterStatsLabel_` gets a one-line explanatory message:
`"Polygonal declustering is 2D-only; switched to Cell."`.

## Project Persistence

- `structureToJson`/model-load: read+write `rangeVert`/`ang2`/`ang3`. On read, default each to exactly
  `NestedStructure`'s own default-member-initializer value when the key is absent (old file) —
  `rangeVert` defaults to that structure's own `rangeMajor` (already-read value, same self-referencing
  semantics as the C++ struct default), `ang2`/`ang3` default to `0.0`.
- `directionToJson`/direction-load: read+write `dipDeg` as present-or-absent (`QJsonObject::contains`
  check on read, not `value(...).toDouble(sentinel)`, since `0.0` is a valid dip and must round-trip
  distinctly from "absent").
- Decluster `cellObj`: read+write `anisotropyZ` (new), defaulting to `1.0` on absence for old files —
  mirrors the already-existing `anisotropyY` persistence exactly.

## Testing Strategy

Every new control gets a widget-level test following `test_data_tab_widget.cpp`'s existing Z-column-
picker precedent: construct the widget, load/attach a 3D `Project`/`Dataset` fixture, drive the new
control via its Qt API, assert on the resulting `Project` state (not on rendered pixels). Specifically:

- `ModelTabWidget`: a test confirming the 3 new columns are hidden for a 2D project and shown for a 3D
  one; a test confirming `runAutoFit()` dispatches to `autoFit3D` (not the 2D functions) when
  `dataset->is3D()`, using a synthetic 3D dataset with a known model (same "build synthetic data from a
  known model, recover it" pattern Plan 19's Task 5 core-library tests already established); a test
  confirming the "fewer than 3 usable directions" pre-check message fires instead of calling
  `autoFit3D` with insufficient data; a test confirming `isotropicOnlyCheckBox_` is hidden for 3D
  projects.
- `VariogramTabWidget`: a test confirming `dipSpin_` visibility toggles with dataset dimensionality; a
  test confirming a direction added while 3D stores a real dip value and one added while 2D stores no
  dip (inspect the `Qt::UserRole` payload directly); a test confirming `compute()`'s pre-check message
  fires for a dimensionality mismatch without invoking `computeVariogram`.
- `DataTabWidget`: a test confirming `anisotropyYSpin_`'s value flows into
  `CellDeclusterParams::anisotropyY` for both 2D and 3D projects; a test confirming
  `anisotropyZSpin_`'s visibility and value-flow for a 3D project; a test confirming "Polygonal" is
  disabled and the combo resets to "Cell" when a 3D dataset is loaded while "Polygonal" was selected.
- `Project`: round-trip tests for each newly-persisted field (save a 3D model/direction/decluster
  config, reload, assert exact equality) and explicit backward-compatibility tests (hand-build a
  pre-Phase-2 `.vwproj` JSON missing each new key, load it, assert the resulting values match the
  struct defaults) — following the exact pattern already established for the Z-column's
  `loadFromFileDefaultsToNoZColumnWhenZKeyIsAbsent` test from Plan 19 Task 2.

Every existing GUI/`Project` test must continue passing with unchanged expected values, confirmed by
the full suite on both platforms at the end of every task.

## Explicitly Out of Scope (this plan)

- Any new core-library function (e.g. an "isotropic 3D fit" mode) — this plan wires up exactly what
  Plan 19 already built.
- 3D support for GDAL-loaded vector datasets (Plan 19's Z-column picker only covers the GeoEAS loader;
  GDAL vector files remain 2D-only, unchanged by this plan).
- 3D grid/voxel visualization, free-rotation 3D auto-fit, 3D polygonal declustering, Surfer `.GRD` 3D
  export — all explicitly out of scope per Plan 19's own design spec, still out of scope here.
- Displaying the decluster `curve` (cell-size vs. declustered-mean) in the GUI — this data already
  exists in `CellDeclusterResult` for both 2D and 3D but has never been surfaced in any GUI widget; a
  pre-existing 2D gap, not something this 3D-focused plan should absorb.
