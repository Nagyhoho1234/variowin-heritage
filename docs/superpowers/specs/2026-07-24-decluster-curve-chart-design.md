# Decluster Curve Chart — Design Spec

**Goal:** Surface `vw::geometry::CellDeclusterResult::curve` (cell size vs. declustered mean, per
candidate cell size) — already computed by every cell-declustering run and currently discarded —
as a chart in `DataTabWidget`, so a user can judge whether the auto-picked cell size is sane
instead of trusting it blindly.

**Architecture:** Reuse the existing `LineChartWidget` exactly as `ModelTabWidget::refreshChart()`
already does: build a single `Series` (name, points, color) from `Project::declusterResult()->curve`
and call `setSeries()`. No new core-library work — `curve` already exists and is already populated
by both `declusterCell` paths (2D and 3D).

**Tech Stack:** Same as the rest of the codebase — C++20, Qt6 Widgets, no new dependencies.

## Details

- `DataTabWidget` gains a `LineChartWidget* declusterCurveChart_` member, added to `declusterGroup`
  below `declusterStatsLabel_`.
- `runDeclustering()` builds one `LineChartWidget::Series` from `project_->declusterResult()->curve`
  (`std::vector<std::pair<double,double>>`, `.first`=cellSize→X, `.second`=declusteredMean→Y) after a
  successful decluster call, and calls `declusterCurveChart_->setSeries({series})`.
- On decluster failure (the existing early-return path in `runDeclustering()`), the chart is cleared
  (`declusterCurveChart_->setSeries({})`), matching how `VariogramTabWidget::handleUpstreamDataChanged()`
  already clears its own chart on invalidation.
- No polygonal-declustering case to handle specially: `declusterPolygon()` doesn't populate a `curve`
  (it has no cell-size sweep), so the chart simply stays empty/cleared for that method — `runDeclustering()`
  already branches on method, and the polygonal branch's existing `ok = project_->declusterPolygon();`
  path is untouched; the curve-population code only runs in the cell-declustering branch.
- Both existing decluster tests continue to pass unchanged; a new test loads a 3D dataset, runs cell
  declustering with a known `numCellSizes`, and asserts the chart's series point count matches
  `numCellSizes + 1` (GSLIB's own "ncell+1 candidate sizes" convention, already documented on
  `CellDeclusterParams::numCellSizes`).

## Out of Scope

- No new chart interactivity (hover tooltips, log-scale toggle) beyond what `LineChartWidget` already
  provides.
- No change to how `bestCellSize`/`declusteredMean` are already surfaced via `declusterStatsLabel_`.
