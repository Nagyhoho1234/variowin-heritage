# VarioWin Reborn — Project Save/Load Design

## Background

`Project` (`VarioWinReborn/src/gui/Project.hpp`/`.cpp`) is the app's shared document model: a
loaded `vw::Dataset`, an optional decluster result, an optional computed `vw::ExperimentalVariogram`,
and an optional fitted `vw::VariogramModel`. Building a session today means repeating, by hand,
every time the app is reopened: browse to the data file, pick X/Y/value columns, choose and run a
declustering method, pick lag spacing/directions/tolerances and compute the variogram, then add
structures and (auto-)fit a model. This is ranked-#2 in the whole-codebase improvement-ideation
review. This doc designs "Project save/load" — persist the *recipe* that produced a session and
replay it on load, rather than persisting derived results.

## Goal

A "Save Project" / "Open Project" pair, wired into `MainWindow`'s toolbar, that captures enough
of a session to reconstruct it exactly: which data file was loaded and how, which decluster method
and parameters were applied, which variogram compute parameters were used, and the fitted model
(all structures + nugget). Reopening a saved project should leave the app in the same state as
if the user had just clicked through the whole workflow again.

## Scope

**In scope:**
- A single project file (JSON) capturing: dataset source (path + loader kind + GeoEAS column
  indices, when relevant), decluster method + cell-decluster parameters (when cell method used),
  variogram compute parameters (lag spacing/tolerance/count + all directions), and the full fitted
  model (nugget + every nested structure's type/sill/rangeMajor/rangeMinor/angleDeg).
- Replay-on-load: re-run `loadGeoEas`/`loadVectorFile` → `declusterCell`/`declusterPolygon` →
  `computeVariogram` → `setModel` against the freshly-reloaded dataset, using `Project`'s own
  existing public API. No new compute code paths.
- Graceful, non-crashing failure when the original data file has moved or been deleted, with an
  actionable message — a partial session (e.g. dataset only) is an acceptable degraded outcome as
  long as the user is told exactly what didn't come back and why.
- Toolbar "Save Project..." / "Open Project..." actions in `MainWindow`, following the existing
  "Open Data..." action's `QFileDialog` + `QStyle` standard-icon convention.
- Each tab widget gains a `refreshFromProject()` method so a project loaded via the toolbar (not
  through each tab's own buttons) is actually reflected on screen — see "GUI reflection gap" below.

**Out of scope (explicitly deferred, not silently dropped):**
- Persisting computed grids/surfaces (experimental or modeled) — these are cheap to regenerate
  from the stored recipe against the reloaded dataset and are not "session settings," they're
  derived artifacts; storing them would bloat the file and risk drifting out of sync with the
  recipe that (re)produces them. Grid Display's loaded/computed grids are not part of `Project`'s
  own state anyway (they live in `GridTabWidget`) and are out of scope for this feature.
- Persisting the Variogram tab's *display* measure selection (Variogram / Std. Variogram /
  Correlogram / Covariance / Madogram) — this is a `VariogramTabWidget`-local display choice, not
  `Project` state (all five measures are always computed for every lag bin regardless of which one
  is plotted), and isn't tracked by `Project` today. Adding it would mean either growing `Project`
  with pure-UI state or a separate GUI-state file — a reasonable future enhancement, not core to
  "don't redo your manual steps."
- Recent-files list / auto-save / multi-project workspace — not requested, adds scope.
- A `.PCF`-compatible format — the original spec already ruled this out ("not required since we
  own our own project file format").

## Serialization choice: Qt's `QJsonDocument`

Checked `VarioWinReborn/CMakeLists.txt`, `src/gui/CMakeLists.txt`, and the whole repo for
`vcpkg.json` — there is none (Qt6/GEOS/GDAL are resolved via `find_package` against a
system/vcpkg-classic install, not a manifest). No JSON library (`nlohmann::json` or otherwise) is
linked anywhere in the tree today. `Qt6::Core` (which ships `QJsonDocument`/`QJsonObject`/
`QJsonArray`) is already a transitive dependency of `Qt6::Widgets`, which every GUI target already
links. Using it adds **zero new dependencies**, is human-readable/diffable (helpful for a research
tool where a user might want to hand-edit or diff two saved sessions), and is available identically
on both platforms since it's Qt itself, not a platform-specific library. This matches the project's
established minimize-deps bias (see the ledger's GEOS/GDAL additions — both were added only because
no Qt-native equivalent existed; that's not the case here). Recommendation: use `QJsonDocument`.
File extension: `.vwproj`.

## File format

Top-level object, `formatVersion: 1`. Sections are present only when the corresponding `Project`
state exists (an empty/never-touched project saves as `{"formatVersion":1,"decluster":{"method":"none"}}`).

```json
{
  "formatVersion": 1,
  "dataset": {
    "sourcePath": "C:/data/GOSSAN.DAT",
    "loader": "geoeas",
    "geoEasColumns": { "x": 1, "y": 2, "value": 5 }
  },
  "decluster": {
    "method": "cell",
    "cellParams": {
      "numCellSizes": 10, "minCellSize": 1.0, "maxCellSize": 10.0,
      "numOffsets": 4, "anisotropyY": 1.0, "minimize": true
    }
  },
  "variogram": {
    "lagSpacing": 300.0, "lagTolerance": -1.0, "numLags": 10,
    "directions": [{ "directionDeg": 0.0, "angleToleranceDeg": 22.5 }]
  },
  "model": {
    "nugget": 0.5,
    "structures": [
      { "type": "spherical", "sill": 2.0, "rangeMajor": 100.0, "rangeMinor": 100.0, "angleDeg": 0.0 }
    ]
  }
}
```

`loader` is `"geoeas"` or `"vector"` (`geoEasColumns` omitted for `"vector"`, whose value column is
auto-detected on reload exactly as it was on the original load). `decluster.method` is `"none"`,
`"cell"`, or `"polygonal"` (`cellParams` present only for `"cell"` — polygonal declustering has no
tunable parameters to store). `model.structures[].type` is one of `spherical`/`exponential`/
`gaussian`/`power` (`nugget` as a structure type is never expected here — nugget is the separate
top-level scalar, matching `vw::gslibModelCode`'s existing convention).

## What `Project` needs to track (new state)

`Project` currently discards the *inputs* to `declusterCell`/`computeVariogram` once they've run —
only the *outputs* (`declusterResult_`, `variogram_`) are kept, and those are exactly what this
design deliberately does *not* persist (recomputed instead). So `Project` needs new lightweight
"recipe" fields, populated as a side effect of the same calls that already run today:

- `DatasetSourceKind` (`None`/`GeoEas`/`Vector`) + `datasetSourcePath_` + (for GeoEAS)
  `geoEasXColumn_`/`geoEasYColumn_`/`geoEasValueColumn_` — set in `loadGeoEas`/`loadVectorFile`.
- `DeclusterMethod` (`None`/`Cell`/`Polygonal`) + `lastCellDeclusterParams_` (only for `Cell`) —
  set in `declusterCell`/`declusterPolygon`.
- `lastComputeParams_` (`vw::variogram::ComputeParams`) — set in `computeVariogram`.

All three reset to their "none" state whenever a new dataset is loaded, exactly mirroring the
existing `declusterResult_.reset(); variogram_.reset();` invalidation already in `loadGeoEas`/
`loadVectorFile`. This is a natural, small extension of `Project`'s existing responsibility (it
already is the single owner of "what state describes this session"), not a new component.

## Load behavior / replay model

`Project::loadFromFile` parses the JSON, then replays each section strictly in dependency order
(dataset → decluster → variogram → model) by calling `Project`'s own existing public methods
(`loadGeoEas`/`loadVectorFile`, `declusterCell`/`declusterPolygon`, `computeVariogram`, `setModel`)
— no parallel/duplicate compute path is introduced.

**Missing/moved original data file:** checked explicitly (`QFile::exists`) before attempting to
read it, with a specific, actionable error message (not GDAL's/GeoEAS reader's generic I/O error)
naming the missing path and telling the user to either restore the file there or reload data
manually and re-save. `loadFromFile` returns `false` and leaves `Project` in whatever state it was
in before the call — this falls out for free from `loadGeoEas`/`loadVectorFile` already being
no-mutation-on-failure, so no new rollback machinery is needed.

**Partial failure after the dataset loads successfully** (e.g. a replayed decluster or variogram
compute step fails, which even in principle shouldn't happen since it succeeded once already, but
isn't guaranteed if the file's row count changed) is treated the same way `Project`'s API already
treats it elsewhere: stop, return `false`, report which step failed. This leaves a partially-loaded
project (e.g. dataset reloaded but no model) rather than crashing or rolling everything back — a
deliberate simplicity choice consistent with "no manual launching of the exe, ctest only" — no
snapshot/undo infrastructure exists in this codebase to roll back to, and building one just for
this edge case is out of proportion to how likely it is to trigger.

## GUI reflection gap (must be closed by this plan, not left as a surprise)

None of the four tab widgets currently listen broadly enough to reflect state that `Project`
acquires from *outside* their own buttons:
- `DataTabWidget` populates its column combos/table only from its own `openFile`/`confirmLoad`/
  `runDeclustering` slots — it has no connection to `Project::datasetChanged` at all.
- `VariogramTabWidget` connects to `datasetChanged`/`declusterChanged` only to *clear* its chart
  (staleness signal) — it never repopulates from an externally-computed `Project::variogram()`.
- `ModelTabWidget` connects to `variogramChanged` (to refresh the chart/fit-score table against
  whatever model is already set) but **not** to `modelChanged` — a model set via `Project::setModel`
  from outside its own `structureTable_` edits never appears in the table.

Without addressing this, "Open Project" would correctly repopulate `Project`'s in-memory state but
the GUI would look empty until the user manually re-triggers every tab — defeating the feature's
purpose. Fix: each of the three tabs gets a `refreshFromProject()` method (rebuild combos/table/
spin-boxes/chart directly from current `Project` state, no dialog involved, fully unit-testable —
same testability convention as `openFile`/`confirmLoad`), and `MainWindow` calls all three after a
successful `Project::loadFromFile`. `GridTabWidget` already reacts correctly via its existing
`datasetChanged`/`modelChanged` connections and needs no change.

## Error handling summary

- Malformed/unreadable project file (bad JSON, wrong `formatVersion`) → `loadFromFile` returns
  `false` with a specific message, no partial mutation.
- Missing original data file → explicit pre-check, specific message, no crash, no partial mutation.
- Unwritable save path → `saveToFile` returns `false` with the OS-reported reason (mirrors
  `ModelTabWidget::exportToGslibFile`'s existing `QFile::open` failure handling).
- All failures surfaced via `QMessageBox::warning` in `MainWindow` (new to this codebase, but
  standard Qt, no new dependency); successes via `statusBar()->showMessage(...)`.

## Testing approach

Ground truth here is round-trip correctness, not a fixed external file (there's no legacy VARIOWIN
project-file format to match against — this is a new capability). Tests: (1) full pipeline
(load → decluster → compute → model) saved then reloaded into a fresh `Project` reproduces every
field; (2) vector-loader + polygonal-decluster path (no `cellParams`, no manual column indices);
(3) missing-original-file failure is graceful and leaves the target `Project` untouched;
(4) malformed JSON failure is graceful; (5) each tab's `refreshFromProject()` correctly repopulates
its widgets from `Project` state set directly (not through the widget), matching the existing
`ModelTabWidget` "regression test: must react without the widget itself being touched" pattern
already used for `variogramChanged`.

## Open question for the user

None identified — GeoEAS's column-index-based replay inherits an existing limitation (if the file
at the saved path is edited to reorder columns before reload, the stored indices would silently
pick the wrong ones), but that's a pre-existing property of `loadGeoEas` itself, not something this
feature introduces or should try to fix.
