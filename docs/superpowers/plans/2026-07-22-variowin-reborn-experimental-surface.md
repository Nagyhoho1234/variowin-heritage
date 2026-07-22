# VarioWin Reborn — Experimental Variogram Surface (Plan 7 of N) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Compute a real experimental variogram surface directly from loaded data (not just
display pre-existing `.GRD` files), so Tab 4 can show a genuine experimental-vs-modeled
comparison — the feature Plan 4 explicitly deferred.

**Algorithm — direct 2D lag-vector binning, not a polar-to-Cartesian resampling of directional
computations.** This is the standard method (matches GSLIB's variogram-map convention): grid
cell `(ix,iy)` represents a 2D lag vector `h=(hx,hy)`; for every pair `(i,j)`, its lag vector
`(dx,dy) = (points[j]-points[i])` is binned into whichever cell contains it, **and** its
symmetric negation `(-dx,-dy)` is binned into the mirrored cell (a pair's lag vector and its
opposite describe the same physical relationship, so the surface is always point-symmetric about
the origin). Cell value = classic variogram formula (`Σw·diff² / (2·Σw)`) over whatever pairs
landed in it. Cells with zero pairs are left at `Grid2D::blankValue()` — including the center
cell (representing `h=(0,0)`), since real data has no exact zero-distance pairs to compute from;
this is honest, not a gap, and matches the existing "blank = no data" convention `Grid2D`/Surfer
`.GRD` already use elsewhere in this codebase.

**No ground-truth `.GRD` file exists in this repo for the raw experimental surface** — bundled
`.GRD` files (e.g. `MODEL.GRD`) are *modeled* surfaces, produced by the original MODEL.EXE from
a fitted model, not by VARIO2DP.EXE from raw data. Validation is instead a fully hand-traced
small example (3 points, 3×3 grid, every non-empty cell's value computed by hand) — see Task 1.

**Architecture:** `vw::variogram::computeVariogramSurface(const Dataset&, int variableIndex,
const SurfaceComputeParams&) -> Grid2D` (new, `vw_variogram`) — a sibling to the existing
directional `computeExperimentalVariogram`, not a replacement or a caller of it. GUI:
`GridTabWidget` (Plan 4) gains a third panel alongside "Loaded Grid" and "Modeled Surface":
"Experimental Surface (computed)", using the same load/compute/display/export pattern as the
existing two panels. No `Project` changes needed — like model rasterization, this reads
`project_->dataset()` directly without persisting new state on `Project`.

**Tech Stack:** No new dependency.

## Global Constraints

Same as Plan 6 — **every task verified on both Windows and Linux (WSL) before being considered
done**, same commands as before:
- Windows: `cmake --build VarioWinReborn/build --config Debug` then `ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure` (from `VarioWinReborn/tests/`).
- Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`.
- **No manual launching of `VarioWinReborn.exe`/the Linux binary** — `ctest` only.
- File-dialog actions split into testable method + dialog-showing slot, matching every prior
  plan's pattern.

**Dependency map:** Task 1 (`computeVariogramSurface`, pure math) blocks Task 2 (`GridTabWidget`
wiring, needs the function to call). Two tasks, sequential (Task 2 touches shared GUI files the
same way every prior GUI-touching plan did).

---

## Task 1: `computeVariogramSurface`

**Files:**
- Create: `VarioWinReborn/src/core/vw_variogram/include/vw/variogram/variogram_surface.hpp`
- Create: `VarioWinReborn/src/core/vw_variogram/src/variogram_surface.cpp`
- Modify: `VarioWinReborn/src/core/vw_variogram/CMakeLists.txt`
- Test: `VarioWinReborn/tests/test_variogram_surface.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `vw::Dataset`/`vw::DataPoint`, `vw::Grid2D` (Plan 1, `vw_types`).
- Produces: `vw::variogram::computeVariogramSurface(const Dataset&, int variableIndex, const
  SurfaceComputeParams&) -> Grid2D`, consumed by Task 2.

**Hand-traced ground truth** (worked out by hand, not guessed — verify this arithmetic yourself
before trusting it, standard practice for this project): three points `A=(0,0,v=1)`,
`B=(10,0,v=3)`, `C=(0,10,v=5)`. `halfExtent=15`, `gridSize=3` → cell size `30/(3-1)=15`, cell
centers at `-15, 0, 15` on each axis, so cell `(ix,iy)` covers `[center-7.5, center+7.5)`.

- Pair A-B: `(dx,dy)=(10,0)` → falls in cell `(ix=2,iy=1)` (x=15,y=0). Diff²=`(3-1)²=4`.
  Symmetric `(-10,0)` → cell `(ix=0,iy=1)` (x=-15,y=0). Same diff²=4.
- Pair A-C: `(dx,dy)=(0,10)` → cell `(ix=1,iy=2)` (x=0,y=15). Diff²=`(5-1)²=16`. Symmetric
  `(0,-10)` → cell `(ix=1,iy=0)` (x=0,y=-15). Same diff²=16.
- Pair B-C: `(dx,dy)=(-10,10)` → cell `(ix=0,iy=2)` (x=-15,y=15). Diff²=`(5-3)²=4`. Symmetric
  `(10,-10)` → cell `(ix=2,iy=0)` (x=15,y=-15). Same diff²=4.

Every one of these 6 directed lag vectors lands in a distinct cell (no collisions), each with
exactly one contributing pair, so `gamma = diff²/(2·1) = diff²/2`:
`grid.at(2,1)=2.0`, `grid.at(0,1)=2.0`, `grid.at(1,2)=8.0`, `grid.at(1,0)=8.0`,
`grid.at(0,2)=2.0`, `grid.at(2,0)=2.0`. The center cell `(1,1)` and the two remaining corners
`(0,0)`/`(2,2)` have zero pairs and stay at `Grid2D::blankValue()`.

- [ ] **Step 1: Write the failing test**

```cpp
// VarioWinReborn/tests/test_variogram_surface.cpp
#include <QtTest>

#include "vw/variogram/variogram_surface.hpp"
#include "vw/types/dataset.hpp"

using vw::Dataset;
using vw::Grid2D;
using vw::variogram::computeVariogramSurface;
using vw::variogram::SurfaceComputeParams;

class TestVariogramSurface : public QObject {
    Q_OBJECT
private slots:
    void producesExpectedDimensionsAndExtent() {
        Dataset ds({"v"}, {{0.0, 0.0, {1.0}, 1.0}, {10.0, 0.0, {3.0}, 1.0},
                            {0.0, 10.0, {5.0}, 1.0}});
        SurfaceComputeParams params;
        params.halfExtent = 15.0;
        params.gridSize = 3;

        auto grid = computeVariogramSurface(ds, 0, params);

        QCOMPARE(grid.nx(), std::size_t(3));
        QCOMPARE(grid.ny(), std::size_t(3));
        QVERIFY(qAbs(grid.xmin() - (-15.0)) < 1e-9);
        QVERIFY(qAbs(grid.xsize() - 15.0) < 1e-9);
    }

    void matchesHandTracedValues() {
        Dataset ds({"v"}, {{0.0, 0.0, {1.0}, 1.0}, {10.0, 0.0, {3.0}, 1.0},
                            {0.0, 10.0, {5.0}, 1.0}});
        SurfaceComputeParams params;
        params.halfExtent = 15.0;
        params.gridSize = 3;

        auto grid = computeVariogramSurface(ds, 0, params);

        QVERIFY(qAbs(grid.at(2, 1) - 2.0) < 1e-9);
        QVERIFY(qAbs(grid.at(0, 1) - 2.0) < 1e-9);
        QVERIFY(qAbs(grid.at(1, 2) - 8.0) < 1e-9);
        QVERIFY(qAbs(grid.at(1, 0) - 8.0) < 1e-9);
        QVERIFY(qAbs(grid.at(0, 2) - 2.0) < 1e-9);
        QVERIFY(qAbs(grid.at(2, 0) - 2.0) < 1e-9);

        // Zero-pair cells stay blank -- including the center (h=0,0), which
        // this 3-point dataset has no zero-distance pairs to fill.
        QVERIFY(qAbs(grid.at(1, 1) - Grid2D::blankValue()) < 1e30);
        QVERIFY(qAbs(grid.at(0, 0) - Grid2D::blankValue()) < 1e30);
        QVERIFY(qAbs(grid.at(2, 2) - Grid2D::blankValue()) < 1e30);
    }

    void surfaceIsPointSymmetric() {
        // A real dataset with an odd, non-symmetric point layout -- confirms
        // the (dx,dy)/(-dx,-dy) mirroring is applied generally, not just in
        // the 3-point hand-traced case above where it was easy to verify by
        // construction.
        Dataset ds({"v"}, {
            {0.0, 0.0, {2.0}, 1.0}, {7.0, 3.0, {5.0}, 1.0},
            {-4.0, 9.0, {1.0}, 1.0}, {12.0, -6.0, {8.0}, 1.0},
        });
        SurfaceComputeParams params;
        params.halfExtent = 20.0;
        params.gridSize = 5;

        auto grid = computeVariogramSurface(ds, 0, params);

        for (std::size_t iy = 0; iy < grid.ny(); ++iy) {
            for (std::size_t ix = 0; ix < grid.nx(); ++ix) {
                const std::size_t mirrorIx = grid.nx() - 1 - ix;
                const std::size_t mirrorIy = grid.ny() - 1 - iy;
                const double v = grid.at(ix, iy);
                const double mv = grid.at(mirrorIx, mirrorIy);
                const bool bothBlank =
                    (qAbs(v - Grid2D::blankValue()) < 1e30) &&
                    (qAbs(mv - Grid2D::blankValue()) < 1e30);
                QVERIFY(bothBlank || qAbs(v - mv) < 1e-9);
            }
        }
    }

    void throwsOnDegenerateGridSize() {
        Dataset ds({"v"}, {{0.0, 0.0, {1.0}, 1.0}, {1.0, 1.0, {1.0}, 1.0}});
        SurfaceComputeParams params;
        params.halfExtent = 10.0;
        params.gridSize = 1;
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, computeVariogramSurface(ds, 0, params));
    }
};

QTEST_APPLESS_MAIN(TestVariogramSurface)
#include "test_variogram_surface.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_variogram_surface`
Expected: FAIL — target/header don't exist yet.

- [ ] **Step 3: Write the header**

```cpp
// VarioWinReborn/src/core/vw_variogram/include/vw/variogram/variogram_surface.hpp
#pragma once

#include "vw/types/dataset.hpp"
#include "vw/types/grid2d.hpp"

namespace vw::variogram {

struct SurfaceComputeParams {
    double halfExtent = 0.0; // grid covers [-halfExtent, halfExtent] on both axes
    int gridSize = 0;        // cells per axis, must be >= 2
};

// Direct 2D lag-vector binning: cell (ix,iy) accumulates the classic
// variogram (weighted sum-of-squared-differences / 2*sum-weight) over every
// pair whose lag vector (points[j]-points[i]) OR its negation falls in that
// cell -- both directions of a pair are binned, since a lag vector and its
// opposite describe the same physical pair relationship, making the surface
// always point-symmetric about the origin. Cells with zero contributing
// pairs (including the center, h=(0,0), which real data has no exact
// zero-distance pairs to fill) are left at Grid2D::blankValue().
// Throws std::invalid_argument if gridSize < 2 or halfExtent <= 0.
vw::Grid2D computeVariogramSurface(const Dataset& dataset, int variableIndex,
                                    const SurfaceComputeParams& params);

} // namespace vw::variogram
```

- [ ] **Step 4: Write the implementation**

```cpp
// VarioWinReborn/src/core/vw_variogram/src/variogram_surface.cpp
#include "vw/variogram/variogram_surface.hpp"

#include <cmath>
#include <stdexcept>
#include <vector>

namespace vw::variogram {

namespace {

// Cell centers are at -halfExtent, -halfExtent+cellSize, ..., +halfExtent
// (node-centered, matching Grid2D's own convention), so each cell covers
// [center-cellSize/2, center+cellSize/2) -- binning to the NEAREST center
// needs the +cellSize/2 offset below before flooring; without it, values
// bin against cell EDGES aligned at -halfExtent instead of cell centers,
// shifting every result by half a cell (a real bug an external review
// caught before this code was ever run: verify against the plan's own
// hand-traced values in Step 1's test before trusting any change here).
// Returns -1 if h falls outside the grid's extent for that axis.
int cellIndexForOffset(double h, double halfExtent, double cellSize, int gridSize) {
    const double t = (h + halfExtent + cellSize / 2.0) / cellSize;
    const int idx = static_cast<int>(std::floor(t));
    if (idx < 0 || idx >= gridSize) {
        return -1;
    }
    return idx;
}

} // namespace

vw::Grid2D computeVariogramSurface(const Dataset& dataset, int variableIndex,
                                    const SurfaceComputeParams& params) {
    if (params.gridSize < 2 || params.halfExtent <= 0.0) {
        throw std::invalid_argument(
            "computeVariogramSurface: gridSize must be >= 2 and halfExtent must be > 0");
    }

    const auto n = static_cast<std::size_t>(params.gridSize);
    const double cellSize = (2.0 * params.halfExtent) / static_cast<double>(params.gridSize - 1);
    vw::Grid2D grid(n, n, -params.halfExtent, -params.halfExtent, cellSize, cellSize);

    std::vector<double> sumWSq(n * n, 0.0);
    std::vector<double> sumW(n * n, 0.0);
    std::vector<std::size_t> count(n * n, 0);

    const auto& points = dataset.points();
    const auto vi = static_cast<std::size_t>(variableIndex);

    auto accumulate = [&](double dx, double dy, double weight, double diffSq) {
        const int ix = cellIndexForOffset(dx, params.halfExtent, cellSize, params.gridSize);
        const int iy = cellIndexForOffset(dy, params.halfExtent, cellSize, params.gridSize);
        if (ix < 0 || iy < 0) {
            return;
        }
        const std::size_t idx = static_cast<std::size_t>(iy) * n + static_cast<std::size_t>(ix);
        sumWSq[idx] += weight * diffSq;
        sumW[idx] += weight;
        count[idx] += 1;
    };

    for (std::size_t i = 0; i < points.size(); ++i) {
        for (std::size_t j = i + 1; j < points.size(); ++j) {
            const double dx = points[j].x - points[i].x;
            const double dy = points[j].y - points[i].y;
            const double diff = points[i].values[vi] - points[j].values[vi];
            const double diffSq = diff * diff;
            const double weight = points[i].weight * points[j].weight;

            accumulate(dx, dy, weight, diffSq);
            accumulate(-dx, -dy, weight, diffSq);
        }
    }

    for (std::size_t iy = 0; iy < n; ++iy) {
        for (std::size_t ix = 0; ix < n; ++ix) {
            const std::size_t idx = iy * n + ix;
            if (count[idx] > 0 && sumW[idx] > 0.0) {
                grid.set(ix, iy, sumWSq[idx] / (2.0 * sumW[idx]));
            }
            // else: leave at Grid2D's default blankValue() (grid constructor
            // already initializes every cell to it).
        }
    }

    return grid;
}

} // namespace vw::variogram
```

- [ ] **Step 5: Wire up CMake**

Edit `VarioWinReborn/src/core/vw_variogram/CMakeLists.txt`, add `src/variogram_surface.cpp` to
the `add_library` sources.

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_variogram_surface test_variogram_surface.cpp)
target_link_libraries(test_variogram_surface PRIVATE vw_variogram Qt6::Test)
add_test(NAME VariogramSurfaceTest COMMAND test_variogram_surface)

if(WIN32)
    set_tests_properties(VariogramSurfaceTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()
```

- [ ] **Step 6: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R VariogramSurfaceTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_variogram_surface && cd build-linux && ctest --output-on-failure -R VariogramSurfaceTest"`
Expected on both: `100% tests passed, 0 tests failed out of 1` (4 QtTest slots inside it).

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/core/vw_variogram VarioWinReborn/tests
git commit -m "feat(vw_variogram): add computeVariogramSurface, direct 2D lag-vector binning"
```

---

## Task 2: `GridTabWidget` — Experimental Surface Panel

**Files:**
- Modify: `VarioWinReborn/src/gui/GridTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/GridTabWidget.cpp`
- Modify: `VarioWinReborn/tests/test_grid_tab_widget.cpp`

**Interfaces:**
- Consumes: `vw::variogram::computeVariogramSurface`/`SurfaceComputeParams` (Task 1),
  `Project::dataset()` (Plan 2).
- Produces: a third panel in `GridTabWidget`, "Experimental Surface (computed)", following the
  exact same pattern as the existing "Modeled Surface" panel (own spin boxes, compute button,
  `PixelMapWidget`, export button).

- [ ] **Step 1: Write the failing test**

Add to `VarioWinReborn/tests/test_grid_tab_widget.cpp`, inside `TestGridTabWidget`:

```cpp
    void computeExperimentalSurfaceRequiresDatasetFirst() {
        Project project;
        GridTabWidget widget(&project);
        QVERIFY(!widget.computeExperimentalSurface());
    }

    void computeExperimentalSurfacePopulatesView() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        GridTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("experimentalHalfExtentSpin")->setValue(500.0);
        widget.findChild<QSpinBox*>("experimentalGridSizeSpin")->setValue(11);

        QVERIFY(widget.computeExperimentalSurface());

        auto* view = widget.findChild<PixelMapWidget*>("experimentalGridView");
        QVERIFY(view != nullptr);
        QCOMPARE(view->renderToImage().width(), 11);
    }

    void exportExperimentalGridToImageWithoutComputingFails() {
        Project project;
        GridTabWidget widget(&project);
        QVERIFY(!widget.exportExperimentalGridToImage("unused.png"));
    }
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_grid_tab_widget`
Expected: FAIL — `computeExperimentalSurface`, the new spin boxes, and `experimentalGridView`
don't exist yet.

- [ ] **Step 3: Extend the header**

Read the current `GridTabWidget.hpp` in full first (you're extending, not replacing it). Add to
the public `slots:` section:

```cpp
    bool computeExperimentalSurface();
    bool exportExperimentalGridToImage(const QString& path);
```

Add a private slot for the dialog-showing wrapper (`browseAndExportExperimental()`, matching
`browseAndExportLoaded`/`browseAndExportModel`'s existing pattern), and private members:

```cpp
    vw::Grid2D experimentalGrid_;
    bool hasExperimentalGrid_ = false;

    PixelMapWidget* experimentalGridView_;
    QDoubleSpinBox* experimentalHalfExtentSpin_;
    QSpinBox* experimentalGridSizeSpin_;
    QPushButton* computeExperimentalButton_;
    QPushButton* exportExperimentalButton_;
```

- [ ] **Step 4: Extend the implementation**

Read the current `GridTabWidget.cpp`'s constructor and the existing "Modeled Surface" panel's
construction (its `QGroupBox`/`QFormLayout`/`QVBoxLayout` block, and its `sideBySide` layout
that places "Loaded Grid" next to "Modeled Surface") before editing — this task adds a third
group box following the exact same structure, and adds it to that same `sideBySide` layout as a
third column.

```cpp
#include "vw/variogram/variogram_surface.hpp"
```

In the constructor, after the existing "Modeled Surface" group box is built, add:

```cpp
    experimentalHalfExtentSpin_ = new QDoubleSpinBox(this);
    experimentalHalfExtentSpin_->setObjectName("experimentalHalfExtentSpin");
    experimentalHalfExtentSpin_->setRange(0.01, 1e9);
    experimentalHalfExtentSpin_->setValue(100.0);

    experimentalGridSizeSpin_ = new QSpinBox(this);
    experimentalGridSizeSpin_->setObjectName("experimentalGridSizeSpin");
    experimentalGridSizeSpin_->setRange(2, 200); // O(n^2) pairs -- keep modest by default
    experimentalGridSizeSpin_->setValue(21);

    computeExperimentalButton_ = new QPushButton("Compute Experimental Surface", this);
    exportExperimentalButton_ = new QPushButton("Export Experimental (JPG/PNG)...", this);
    experimentalGridView_ = new PixelMapWidget(this);
    experimentalGridView_->setObjectName("experimentalGridView");

    auto* experimentalForm = new QFormLayout;
    experimentalForm->addRow("Half-extent:", experimentalHalfExtentSpin_);
    experimentalForm->addRow("Grid size:", experimentalGridSizeSpin_);

    auto* experimentalGroup = new QGroupBox("Experimental Surface (computed)", this);
    auto* experimentalLayout = new QVBoxLayout(experimentalGroup);
    experimentalLayout->addLayout(experimentalForm);
    experimentalLayout->addWidget(computeExperimentalButton_);
    experimentalLayout->addWidget(experimentalGridView_);
    experimentalLayout->addWidget(exportExperimentalButton_);

    sideBySide->addWidget(experimentalGroup); // the existing QHBoxLayout with loadedGroup/modelGroup

    connect(computeExperimentalButton_, &QPushButton::clicked, this,
            &GridTabWidget::computeExperimentalSurface);
    connect(exportExperimentalButton_, &QPushButton::clicked, this,
            &GridTabWidget::browseAndExportExperimental);
```

Add the method implementations:

```cpp
bool GridTabWidget::computeExperimentalSurface() {
    if (!project_->hasDataset()) {
        statusLabel_->setText("No data to compute a surface from: load data in the Data tab first.");
        return false;
    }

    vw::variogram::SurfaceComputeParams params;
    params.halfExtent = experimentalHalfExtentSpin_->value();
    params.gridSize = experimentalGridSizeSpin_->value();

    try {
        experimentalGrid_ = vw::variogram::computeVariogramSurface(*project_->dataset(), 0, params);
    } catch (const std::exception& e) {
        statusLabel_->setText("Failed to compute surface: " + QString::fromStdString(e.what()));
        return false;
    }

    hasExperimentalGrid_ = true;
    experimentalGridView_->setGrid(&experimentalGrid_);
    statusLabel_->setText("Computed experimental surface.");
    return true;
}

bool GridTabWidget::exportExperimentalGridToImage(const QString& path) {
    if (!hasExperimentalGrid_) {
        statusLabel_->setText("No experimental surface to export: compute one first.");
        return false;
    }
    const bool ok = experimentalGridView_->renderToImage().save(path);
    statusLabel_->setText(ok ? ("Exported to " + path) : ("Failed to export to " + path));
    return ok;
}

void GridTabWidget::browseAndExportExperimental() {
    const QString path = QFileDialog::getSaveFileName(this, "Export Experimental Surface", {},
                                                        "Images (*.png *.jpg)");
    if (!path.isEmpty()) {
        exportExperimentalGridToImage(path);
    }
}
```

Also update the destructor (added in Plan 4's final-review fix) to clear this new view's grid
pointer too, for the same teardown-ordering reason the other two views already do:

```cpp
GridTabWidget::~GridTabWidget() {
    loadedGridView_->setGrid(nullptr);
    modelGridView_->setGrid(nullptr);
    experimentalGridView_->setGrid(nullptr);
}
```

- [ ] **Step 5: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 22` (21 existing + `VariogramSurfaceTest` — no new executable from this task itself, just additions to `GridTabWidgetTest`).

- [ ] **Step 6: Commit**

```bash
git add VarioWinReborn/src/gui/GridTabWidget.hpp VarioWinReborn/src/gui/GridTabWidget.cpp VarioWinReborn/tests/test_grid_tab_widget.cpp
git commit -m "feat(gui): add computed experimental surface panel to Grid Display tab"
```

---

## Self-Review Notes

**Spec coverage:** true experimental variogram surface computation (spec: Tab 4, explicitly
deferred by Plan 4's header) — covered end to end: algorithm (Task 1), GUI (Task 2), giving a
genuine three-way comparison (loaded `.GRD` / computed experimental / rasterized model) rather
than the two-way (loaded / model) comparison Plan 4 shipped.

**Placeholder scan:** none. The "no ground-truth `.GRD` exists for raw experimental surfaces"
limitation is stated explicitly and addressed with a real hand-traced test instead, not silently
skipped.

**Type consistency:** `computeVariogramSurface`'s `Grid2D` return (Task 1) matches
`PixelMapWidget::setGrid`'s parameter type exactly (Plan 4). `SurfaceComputeParams` used
identically by Task 2.

**Cross-platform:** verified on both Windows and Linux per task, same practice established in
Plan 6.

---

**Plan complete and saved to `docs/superpowers/plans/2026-07-22-variowin-reborn-experimental-surface.md`.**