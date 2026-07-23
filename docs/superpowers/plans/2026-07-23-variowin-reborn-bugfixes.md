# VarioWin Reborn — Bug Fixes from Whole-Codebase Review (Plan 10 of N) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Fix three real bugs found by a whole-codebase review (not a per-plan diff review, which
had missed them): charts plotting phantom (0,0) points for empty lag bins, two GUI tabs going
stale after upstream data changes because they never subscribed to `Project`'s change signals,
and Power-model auto-fit producing garbage because its exponent parameter shares an unbounded
reparameterization meant for distances.

**Architecture:** All three fixes are localized to existing files from prior plans — no new
libraries, no new dependencies. Fix 1 and 2 are GUI-only (chart-building loops, signal
subscriptions). Fix 3 touches `vw_model`'s numerical core (a type-conditional reparameterization)
plus a small `ModelTabWidget` GUI addition (bounding the exponent spin box when Power is
selected).

**Tech Stack:** No new dependency.

## Global Constraints

Same dual-platform practice as Plans 6-9:
- Windows: `cmake --build VarioWinReborn/build --config Debug` then `ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure` (from `VarioWinReborn/tests/`).
- Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`.
- A task is not done until both pass. **No manual launching of `VarioWinReborn.exe`/the Linux
  binary** — `ctest` only.

**Dependency map:** Task 1 (empty-bin chart skip) and Task 2 (stale-tab signal subscriptions)
both touch `VariogramTabWidget`/`GridTabWidget` but different methods within them — independent
of each other in principle, but small enough that sequencing them costs nothing. Task 3
(Power-model fix) is independent of Tasks 1-2 (different files: `vw_model` + `ModelTabWidget`).
Run all three sequentially in one session, same reasoning as every prior small GUI-touching plan.

---

## Task 1: Charts Skip Empty Lag Bins

**Files:**
- Modify: `VarioWinReborn/src/gui/VariogramTabWidget.cpp`
- Modify: `VarioWinReborn/src/gui/ModelTabWidget.cpp`
- Modify: `VarioWinReborn/tests/test_variogram_tab_widget.cpp`
- Modify: `VarioWinReborn/tests/test_model_tab_widget.cpp`

**Bug:** `VariogramTabWidget::compute()`'s chart-series-building loop
(`VariogramTabWidget.cpp:238`) and `ModelTabWidget::refreshChart()`'s experimental-series loop
(`ModelTabWidget.cpp:172`) push a point for every lag bin regardless of `pairCount`. An empty
bin (`pairCount == 0`) has `meanDistance == 0.0` and `variogramValue == 0.0` (the struct's
default, per `experimental_variogram.hpp`), so it plots at the chart origin — common whenever
`lagSpacing * numLags` exceeds the data's maximum pair distance, producing a variogram curve
that visibly (and wrongly) plunges back to (0,0) at the far end. The fit-score table
(`ModelTabWidget.cpp:201`) and `autoFitUnivariate` (`auto_fit.cpp:132`) already correctly skip
`pairCount == 0` — only the two chart-building loops were missed.

- [ ] **Step 1: Write the failing test for `VariogramTabWidget`**

Add to `VarioWinReborn/tests/test_variogram_tab_widget.cpp`, inside `TestVariogramTabWidget`:

```cpp
    void chartSkipsEmptyLagBins() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        VariogramTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("lagSpacingSpin")->setValue(300.0);
        // Deliberately far more lags than GOSSAN.DAT's extent supports, so
        // several trailing bins are guaranteed empty (pairCount == 0).
        widget.findChild<QSpinBox*>("numLagsSpin")->setValue(50);

        widget.compute();

        auto* chart = widget.findChild<LineChartWidget*>("variogramChart");
        QCOMPARE(chart->series().size(), 1);
        QVERIFY(chart->series()[0].points.size() < 50);

        // The lag TABLE is unaffected by this fix -- it's still meant to show
        // every requested lag, including empty ones, as a diagnostic (you can
        // see "this bin got 0 pairs"). Only the chart plot must skip them.
        auto* table = widget.findChild<QTableView*>("lagTableView");
        QCOMPARE(table->model()->rowCount(), 50);
    }
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_variogram_tab_widget`
Expected: FAIL — `chart->series()[0].points.size()` is currently `50` (every bin plotted), not
less than 50.

- [ ] **Step 3: Fix `VariogramTabWidget::compute()`**

In `VarioWinReborn/src/gui/VariogramTabWidget.cpp`, inside the `for (const auto& lag :
direction.lags)` loop (around line 238), add a guard before the `push_back`:

```cpp
        for (const auto& lag : direction.lags) {
            if (lag.pairCount == 0) {
                continue;
            }
            s.points.push_back(QPointF(lag.meanDistance, measureValue(lag, measureIndex)));
        }
```

- [ ] **Step 4: Write the failing test for `ModelTabWidget`**

Add to `VarioWinReborn/tests/test_model_tab_widget.cpp`, inside `TestModelTabWidget`:

```cpp
    void experimentalSeriesSkipsEmptyLagBins() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 300.0;
        vparams.numLags = 50; // same over-large lag count as the Variogram-tab test
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5}};
        QVERIFY(project.computeVariogram(vparams));

        ModelTabWidget widget(&project);
        widget.addStructure();

        auto* chart = widget.findChild<LineChartWidget*>("modelChart");
        QCOMPARE(chart->series().size(), 2); // series[0]=Experimental, series[1]=Model
        QVERIFY(chart->series()[0].points.size() < 50);
    }
```

- [ ] **Step 5: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_model_tab_widget`
Expected: FAIL — the experimental series currently has 50 points, not fewer.

- [ ] **Step 6: Fix `ModelTabWidget::refreshChart()`**

In `VarioWinReborn/src/gui/ModelTabWidget.cpp`, inside the `for (const auto& lag : lags)` loop
that builds `expSeries` (around line 172), add the same guard:

```cpp
        for (const auto& lag : lags) {
            if (lag.pairCount == 0) {
                continue;
            }
            expSeries.points.push_back(QPointF(lag.meanDistance, lag.variogramValue));
            maxLag = std::max(maxLag, lag.meanDistance);
        }
```

(Keep the `maxLag = std::max(...)` line inside the same guarded block — an empty bin's
`meanDistance == 0.0` shouldn't influence `maxLag` either, though in practice it's already the
minimum possible value so this only matters for correctness clarity, not behavior.)

- [ ] **Step 7: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R "VariogramTabWidgetTest|ModelTabWidgetTest"`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure -R \"VariogramTabWidgetTest|ModelTabWidgetTest\""`
Expected on both: both test executables pass in full (all pre-existing slots plus the two new
ones).

- [ ] **Step 8: Commit**

```bash
git add VarioWinReborn/src/gui/VariogramTabWidget.cpp VarioWinReborn/src/gui/ModelTabWidget.cpp VarioWinReborn/tests/test_variogram_tab_widget.cpp VarioWinReborn/tests/test_model_tab_widget.cpp
git commit -m "fix(gui): skip empty lag bins when building chart series, not just the fit table"
```

---

## Task 2: Variogram and Grid Tabs Stop Showing Stale Data

**Files:**
- Modify: `VarioWinReborn/src/gui/VariogramTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/VariogramTabWidget.cpp`
- Modify: `VarioWinReborn/src/gui/GridTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/GridTabWidget.cpp`
- Modify: `VarioWinReborn/tests/test_variogram_tab_widget.cpp`
- Modify: `VarioWinReborn/tests/test_grid_tab_widget.cpp`

**Bug:** `Project` emits `datasetChanged`/`declusterChanged`/`variogramChanged`/`modelChanged`
and correctly resets downstream state (`variogram_.reset()`, etc.) whenever the dataset changes
or is redeclustered. But of the four tab widgets, only `ModelTabWidget` actually connects to any
of these signals (`ModelTabWidget.cpp:98`, to `variogramChanged`). `VariogramTabWidget` and
`GridTabWidget` connect to nothing — grepping the whole `src/gui` tree confirms it. Concretely:
load data, compute a variogram, then load a *different* data file — `Project::variogram()`
becomes stale-then-reset, but `VariogramTabWidget`'s chart and lag table keep showing the old
result until the user happens to click Compute again; meanwhile the Model tab's Auto-fit button
correctly reports "compute a variogram first" (since it *does* listen), producing a visible
contradiction between two tabs of the same running app. `GridTabWidget`'s experimental surface
has the same problem relative to `datasetChanged`/`declusterChanged`, and its modeled surface has
the same problem relative to `modelChanged` (also never connected).

- [ ] **Step 1: Write the failing test for `VariogramTabWidget`**

Add to `VarioWinReborn/tests/test_variogram_tab_widget.cpp`, inside `TestVariogramTabWidget`:

```cpp
    void chartClearsWhenDatasetChangesUpstream() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        VariogramTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("lagSpacingSpin")->setValue(300.0);
        widget.findChild<QSpinBox*>("numLagsSpin")->setValue(5);
        widget.compute();

        auto* chart = widget.findChild<LineChartWidget*>("variogramChart");
        QVERIFY(chart->series().size() > 0);
        auto* table = widget.findChild<QTableView*>("lagTableView");
        QVERIFY(table->model()->rowCount() > 0);

        // A reload emits Project::datasetChanged, which resets variogram_ --
        // the previously-plotted result is now stale and must not linger.
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 6));

        QCOMPARE(chart->series().size(), 0);
        QCOMPARE(table->model()->rowCount(), 0);
    }
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_variogram_tab_widget`
Expected: FAIL — the chart/table still show the first load's variogram after the second load.

- [ ] **Step 3: Wire up the fix in `VariogramTabWidget`**

Add to `VarioWinReborn/src/gui/VariogramTabWidget.hpp`'s `public slots:` section:

```cpp
    void handleUpstreamDataChanged();
```

Add to `VarioWinReborn/src/gui/VariogramTabWidget.cpp`, after the existing `removeSelectedDirection`
implementation:

```cpp
void VariogramTabWidget::handleUpstreamDataChanged() {
    chart_->setSeries({});
    auto* model = qobject_cast<LagTableModel*>(lagTableView_->model());
    model->setLags({});
    statusLabel_->setText("Data changed upstream -- click Compute to refresh the variogram.");
}
```

In the constructor, after the existing three `connect(...)` calls, add:

```cpp
    connect(project_, &Project::datasetChanged, this,
            &VariogramTabWidget::handleUpstreamDataChanged);
    connect(project_, &Project::declusterChanged, this,
            &VariogramTabWidget::handleUpstreamDataChanged);
```

(`declusterChanged` is included because redeclustering also resets `variogram_` in `Project`,
per `Project.cpp` — the exact same staleness applies.)

- [ ] **Step 4: Build and test `VariogramTabWidget` on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R VariogramTabWidgetTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_variogram_tab_widget && cd build-linux && ctest --output-on-failure -R VariogramTabWidgetTest"`
Expected on both: full pass, including the new test.

- [ ] **Step 5: Write the failing tests for `GridTabWidget`**

Add to `VarioWinReborn/tests/test_grid_tab_widget.cpp`, inside `TestGridTabWidget`:

```cpp
    void experimentalSurfaceClearsWhenDatasetChangesUpstream() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        GridTabWidget widget(&project);
        QVERIFY(widget.computeExperimentalSurface());
        auto* view = widget.findChild<PixelMapWidget*>("experimentalGridView");
        QVERIFY(view->renderToImage().width() > 0);

        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 6));

        QCOMPARE(view->renderToImage().width(), 0);
    }

    void modelSurfaceClearsWhenModelChanges() {
        Project project;
        vw::VariogramModel model;
        model.addStructure(vw::NestedStructure{vw::ModelType::Spherical, 1.0, 50.0, 50.0, 0.0});
        project.setModel(model);

        GridTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("halfExtentSpin")->setValue(100.0);
        widget.findChild<QSpinBox*>("gridSizeSpin")->setValue(11);
        QVERIFY(widget.showModelSurface());
        auto* view = widget.findChild<PixelMapWidget*>("modelGridView");
        QVERIFY(view->renderToImage().width() > 0);

        vw::VariogramModel model2;
        model2.addStructure(vw::NestedStructure{vw::ModelType::Spherical, 2.0, 60.0, 60.0, 0.0});
        project.setModel(model2);

        QCOMPARE(view->renderToImage().width(), 0);
    }
```

- [ ] **Step 6: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_grid_tab_widget`
Expected: FAIL — both views still show their previous content after the upstream change.

- [ ] **Step 7: Wire up the fix in `GridTabWidget`**

Add to `VarioWinReborn/src/gui/GridTabWidget.hpp`'s `public slots:` section:

```cpp
    void handleDatasetChanged();
    void handleModelChanged();
```

Add to `VarioWinReborn/src/gui/GridTabWidget.cpp`, after the constructor:

```cpp
void GridTabWidget::handleDatasetChanged() {
    hasExperimentalGrid_ = false;
    experimentalGridView_->setGrid(nullptr);
    statusLabel_->setText("Data changed upstream -- recompute the experimental surface.");
}

void GridTabWidget::handleModelChanged() {
    hasModelGrid_ = false;
    modelGridView_->setGrid(nullptr);
    statusLabel_->setText("Model changed upstream -- re-rasterize the modeled surface.");
}
```

In the constructor, after the existing `connect(...)` calls, add:

```cpp
    connect(project_, &Project::datasetChanged, this, &GridTabWidget::handleDatasetChanged);
    connect(project_, &Project::declusterChanged, this, &GridTabWidget::handleDatasetChanged);
    connect(project_, &Project::modelChanged, this, &GridTabWidget::handleModelChanged);
```

- [ ] **Step 8: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: full suite passes (26 existing + this task's additions to existing test
files — no new executables).

- [ ] **Step 9: Commit**

```bash
git add VarioWinReborn/src/gui/VariogramTabWidget.hpp VarioWinReborn/src/gui/VariogramTabWidget.cpp VarioWinReborn/src/gui/GridTabWidget.hpp VarioWinReborn/src/gui/GridTabWidget.cpp VarioWinReborn/tests/test_variogram_tab_widget.cpp VarioWinReborn/tests/test_grid_tab_widget.cpp
git commit -m "fix(gui): Variogram and Grid Display tabs clear stale results on upstream Project changes"
```

---

## Task 3: Power-Model Auto-Fit No Longer Produces Garbage

**Files:**
- Modify: `VarioWinReborn/src/core/vw_model/src/auto_fit.cpp`
- Modify: `VarioWinReborn/src/gui/ModelTabWidget.cpp`
- Modify: `VarioWinReborn/tests/test_auto_fit.cpp`

**Bug:** `NestedStructure::rangeMajor` doubles as the Power model's exponent for that structure
type (`0 < exponent < 2`, documented in `variogram_model.hpp`) — but `auto_fit.cpp`'s
`buildModel` (line 21) unconditionally applies the same `physical = raw²` transform used for
every other structure's *range* (an unbounded, always-positive distance) to Power's exponent
too. Seeded from a typical range-scale initial guess (the GUI's range spin box defaults to
`100.0`, `ModelTabWidget.cpp:117`), this makes `model.evaluate(h) = sill * pow(h, 100)` overflow
to infinity immediately, the optimizer's damped step is never accepted (cost is never finite to
improve on), and a nonsense exponent gets written back into the spin box. No crash (IEEE
infinity arithmetic, guarded linear-system pivots), but Power auto-fit is unusable as shipped.

- [ ] **Step 1: Write the failing test**

Add to `VarioWinReborn/tests/test_auto_fit.cpp`, inside `TestAutoFit`:

```cpp
    void recoversKnownPowerModelExponent() {
        VariogramModel trueModel;
        trueModel.addStructure(NestedStructure{ModelType::Power, 2.0, 1.2, 1.2, 0.0});

        auto synthetic = syntheticFrom(trueModel, 10, 10.0);

        AutoFitParams params;
        params.structures.push_back({ModelType::Power, 1.0, 0.5}); // deliberately wrong exponent
        params.maxIterations = 200;

        auto result = autoFitUnivariate(synthetic, params);

        QVERIFY(std::isfinite(result.model.structures()[0].rangeMajor));
        QVERIFY(result.model.structures()[0].rangeMajor > 0.0);
        QVERIFY(result.model.structures()[0].rangeMajor < 2.0);
        QVERIFY(qAbs(result.model.structures()[0].rangeMajor - 1.2) < 0.05);
        QVERIFY(qAbs(result.model.structures()[0].sill - 2.0) < 0.05);
    }

    void powerModelDoesNotOverflowFromABadlyWrongInitialGuess() {
        // This is the exact bug scenario: a range-scale initial guess (100)
        // fed into what's actually the exponent slot for a Power structure.
        VariogramModel trueModel;
        trueModel.addStructure(NestedStructure{ModelType::Power, 1.0, 0.8, 0.8, 0.0});
        auto synthetic = syntheticFrom(trueModel, 10, 10.0);

        AutoFitParams params;
        params.structures.push_back({ModelType::Power, 1.0, 100.0}); // the buggy default range value
        params.maxIterations = 200;

        auto result = autoFitUnivariate(synthetic, params);

        QVERIFY(std::isfinite(result.finalCost));
        QVERIFY(std::isfinite(result.model.structures()[0].rangeMajor));
        QVERIFY(result.model.structures()[0].rangeMajor > 0.0);
        QVERIFY(result.model.structures()[0].rangeMajor < 2.0);
    }
```

Add `#include <cmath>` near the top of the test file if `std::isfinite` isn't already available
transitively.

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_auto_fit`
Expected: FAIL — `result.finalCost`/`rangeMajor` are `inf` or `nan`.

- [ ] **Step 3: Fix `buildModel` and the initial-guess conversion**

In `VarioWinReborn/src/core/vw_model/src/auto_fit.cpp`, replace `buildModel`:

```cpp
// theta -> VariogramModel via a square reparameterization (physical = raw^2)
// so nugget/sill/range stay non-negative without a constrained optimizer --
// EXCEPT a Power structure's "range" slot, which is actually its exponent
// (valid only in (0,2), per NestedStructure's documented reuse of that field
// for Power) and gets a bounded logistic transform instead: an unbounded
// square would let the optimizer walk the exponent arbitrarily high (a
// range-scale initial guess like 100 makes evaluate() compute h^100 and
// overflow to infinity immediately -- exactly the bug this fixes).
// theta layout: [nugget_raw, sill1_raw, range1_raw, sill2_raw, range2_raw, ...]
vw::VariogramModel buildModel(const std::vector<double>& theta,
                               const std::vector<vw::ModelType>& types) {
    vw::VariogramModel model;
    model.setNugget(theta[0] * theta[0]);
    for (std::size_t s = 0; s < types.size(); ++s) {
        const double sill = theta[1 + 2 * s] * theta[1 + 2 * s];
        double range;
        if (types[s] == vw::ModelType::Power) {
            range = 2.0 / (1.0 + std::exp(-theta[2 + 2 * s])); // raw in (-inf,inf) -> (0,2)
        } else {
            range = theta[2 + 2 * s] * theta[2 + 2 * s];
        }
        vw::NestedStructure structure;
        structure.type = types[s];
        structure.sill = sill;
        structure.rangeMajor = range;
        structure.rangeMinor = range;
        structure.angleDeg = 0.0;
        model.addStructure(structure);
    }
    return model;
}
```

In `autoFitUnivariate`, replace the initial-guess loop (around line 148-152):

```cpp
    for (std::size_t s = 0; s < params.structures.size(); ++s) {
        types.push_back(params.structures[s].type);
        theta[1 + 2 * s] = std::sqrt(std::max(1e-6, params.structures[s].initialSill));
        if (params.structures[s].type == vw::ModelType::Power) {
            // Inverse of the logistic transform above: given a desired
            // initial exponent e0 in (0,2), raw0 = ln(e0/(2-e0)). Clamp e0
            // away from the open interval's boundary first so a caller's
            // out-of-range guess (like the buggy 100.0 default this fix is
            // for) can't produce a log(0) or negative-argument NaN.
            const double e0 = std::clamp(params.structures[s].initialRange, 0.01, 1.99);
            theta[2 + 2 * s] = std::log(e0 / (2.0 - e0));
        } else {
            theta[2 + 2 * s] = std::sqrt(std::max(1e-6, params.structures[s].initialRange));
        }
    }
```

(`std::clamp` needs `<algorithm>`, already included in this file.)

- [ ] **Step 4: Build and test `vw_model` on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R AutoFitTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_auto_fit && cd build-linux && ctest --output-on-failure -R AutoFitTest"`
Expected on both: full pass, including the two new slots. If either test still produces
`inf`/`nan`, check the logistic transform is actually being applied for `ModelType::Power`
specifically (not accidentally applying to every type, or never triggering due to an enum
comparison mistake) before suspecting the transform's math.

- [ ] **Step 5: Bound the manual-entry range spin box for Power structures too**

The auto-fit path is now fixed, but a user can still type an out-of-range value (e.g. `100`)
into a Power structure's range/exponent spin box in *manual* mode — the spin box's range is
unconditionally `[0.0001, 1e9]` regardless of the selected type (`ModelTabWidget.cpp:116`). Add a
second connection on each row's type combo (alongside the existing one that calls
`rebuildModel`) that adjusts that row's range spin's bounds based on the selected type. In
`ModelTabWidget::addStructure()`, after the existing
`connect(typeCombo, ..., this, &ModelTabWidget::rebuildModel);` line, add:

```cpp
    connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [rangeSpin](int index) {
                if (modelTypeForComboIndex(index) == vw::ModelType::Power) {
                    rangeSpin->setRange(0.001, 1.999);
                    if (rangeSpin->value() > 1.999) {
                        rangeSpin->setValue(1.0);
                    }
                } else {
                    rangeSpin->setRange(0.0001, 1e9);
                }
            });
```

This is a second, independent connection to the same signal (Qt supports multiple slots per
signal; both fire on a type change, in connection order) — don't replace the existing
`rebuildModel` connection, add this alongside it. If `rangeSpin->setValue(1.0)` triggers its own
`valueChanged` → `rebuildModel` call, that's fine and expected (redundant `rebuildModel` calls
from cascading `setValue`s are already a benign, established pattern in this file per Plan 8's
review).

- [ ] **Step 6: Add a GUI regression test**

Add to `VarioWinReborn/tests/test_model_tab_widget.cpp`, inside `TestModelTabWidget`:

```cpp
    void switchingToPowerBoundsTheRangeSpin() {
        Project project;
        ModelTabWidget widget(&project);
        widget.addStructure();

        auto* table = widget.findChild<QTableWidget*>("structureTable");
        auto* typeCombo = qobject_cast<QComboBox*>(table->cellWidget(0, 0));
        auto* rangeSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 2));

        QCOMPARE(rangeSpin->value(), 100.0); // default, still a valid *range* for non-Power types

        typeCombo->setCurrentIndex(3); // Power (see modelTypeForComboIndex: 0=Spherical..3=Power)

        QVERIFY(rangeSpin->maximum() <= 2.0);
        QVERIFY(rangeSpin->value() <= 1.999); // the out-of-range default must have been clamped
    }
```

- [ ] **Step 7: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: full suite passes (26 existing + this task's additions to existing test
files — no new executables from this whole plan).

- [ ] **Step 8: Commit**

```bash
git add VarioWinReborn/src/core/vw_model/src/auto_fit.cpp VarioWinReborn/src/gui/ModelTabWidget.cpp VarioWinReborn/tests/test_auto_fit.cpp VarioWinReborn/tests/test_model_tab_widget.cpp
git commit -m "fix(vw_model,gui): bound Power model's exponent parameter in auto-fit and manual entry"
```

---

## Self-Review Notes

**Spec coverage:** all three findings from the fable-model whole-codebase debugging review are
addressed: empty-bin chart plotting (Task 1), cross-tab staleness (Task 2), Power-model auto-fit
(Task 3). No other findings were reported from that review (it explicitly confirmed weight
conventions, blank/NoData handling, GEOS/GDAL resource management, and coordinate flips were all
already consistent — nothing further to fix there).

**Placeholder scan:** none. Each fix includes both a regression test proving the bug existed
(fails against the old code) and confirms the fix (passes against the new code).

**Type consistency:** no public API signatures change in this plan — `autoFitUnivariate`,
`VariogramTabWidget`, `GridTabWidget`, and `ModelTabWidget`'s existing public/slot interfaces are
unchanged; only internal behavior (chart-building loops, signal subscriptions, one
reparameterization branch) is corrected.

---

**Plan complete and saved to `docs/superpowers/plans/2026-07-23-variowin-reborn-bugfixes.md`.**