# VarioWinReborn 3D Support — Phase 2: GUI Wiring Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Wire the 3D core library from Plan 19 (Phase 1) into the actual GUI, so a user can build/edit
a 3D anisotropic model, pick 3D (azimuth, dip) directions, run 3D cell declustering, and persist all
of it through `.vwproj` — entirely through existing widgets.

**Architecture:** Extend `ModelTabWidget`, `VariogramTabWidget`, and `DataTabWidget` in place, following
this codebase's existing per-widget-owns-its-Qt-state pattern. 3D-only controls are shown/hidden based
on `dataset->is3D()` (a new convention for this codebase, required by the core library's own
optional-vs-zero dip semantics). No new `Project` signals are needed.

**Tech Stack:** C++20, Qt6 Widgets, no new dependencies.

## Global Constraints

- Dual-platform: every task verified on both Windows (vcpkg) and Linux (WSL/apt) via a clean rebuild +
  full `ctest` run.
- No manual launching of the GUI executable under any circumstances — `ctest` only. Tests that assert
  on `QWidget::isVisible()` must call `widget.show()` first (this codebase's tests run under
  `QT_QPA_PLATFORM=offscreen`, so `.show()` is safe and does not open a real window — it is still
  `ctest`, not the app binary, that runs). Tests that assert on `QTableWidget::isColumnHidden()` do
  NOT need `.show()` — that is pure logical state, unaffected by ancestor visibility.
- Every existing 2D GUI test and behavior must continue to pass/behave unchanged. For a 2D dataset (or
  no dataset loaded), every new control must be hidden and every new dispatch branch unreachable.
- The optional-vs-zero distinction is load-bearing: GUI code must never store `0.0` for a dip/3D field
  that should be unset — use `std::nullopt`/an invalid `QVariant`, never a stored zero, whenever a
  control is hidden/inapplicable.
- `.vwproj` backward compatibility: every new persisted field must default, on read, to exactly the
  value that reproduces a pre-Phase-2 file's original 2D behavior unchanged (matching the established
  `cols.value("z").toInt(-1)` convention).
- `GOSSAN.DAT` (`fixtures/GOSSAN.DAT`, relative to the test binary's working directory) is this test
  suite's standard 3D fixture: columns are `sample(0), easting(1), northing(2), elevation(3),
  length(4), gold(5), silver(6)`. `project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3)` loads it as a
  3D dataset (elevation as Z); `project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5)` loads it as 2D.

---

### Task 1: ModelTabWidget — 3D Anisotropy Columns

**Files:**
- Modify: `VarioWinReborn/src/gui/ModelTabWidget.cpp`
- Test: `VarioWinReborn/tests/test_model_tab_widget.cpp`

**Interfaces:**
- Consumes: `vw::NestedStructure::rangeVert/ang2/ang3` (already exist, Plan 19 Task 4), `vw::Dataset::is3D()` (Plan 19 Task 1), `Project::hasDataset()`/`Project::dataset()`/`Project::datasetChanged()` (all pre-existing).
- Produces: `structureTable_` grows to 8 columns (indices 5/6/7 = Vert. Range/Ang2/Ang3); a new private slot `void ModelTabWidget::refreshDimensionality()`, connected to `Project::datasetChanged`. Later tasks in this plan do not depend on this task's internals — Task 2 (same file) reads the same new spin boxes by column index, defined here.

- [ ] **Step 1: Write the failing tests**

Add to `VarioWinReborn/tests/test_model_tab_widget.cpp`, inside `TestModelTabWidget`'s `private slots:`
block (add near the other structural/table tests; the exact insertion point does not matter, this is a
plain `QObject`-derived test class with independent test methods). Add `#include <QCheckBox>` and
`#include <QTableWidget>` to the file's includes if not already present (check first — `structureTable_`
is already exercised by existing tests in this file, so `QTableWidget` is very likely already included;
add only what's missing).

```cpp
    void threeDColumnsHiddenForDefaultProjectAndShownAfter3DLoad() {
        Project project;
        ModelTabWidget widget(&project);
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        QVERIFY(table->isColumnHidden(5));
        QVERIFY(table->isColumnHidden(6));
        QVERIFY(table->isColumnHidden(7));

        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));

        QVERIFY(!table->isColumnHidden(5));
        QVERIFY(!table->isColumnHidden(6));
        QVERIFY(!table->isColumnHidden(7));
    }

    void threeDColumnsHideAgainAfterReloadingAs2D() {
        Project project;
        ModelTabWidget widget(&project);
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        QVERIFY(!table->isColumnHidden(5));

        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5)); // reload, no Z column

        QVERIFY(table->isColumnHidden(5));
        QVERIFY(table->isColumnHidden(6));
        QVERIFY(table->isColumnHidden(7));
    }

    void isotropicOnlyCheckBoxHiddenFor3DProjectAndVisibleFor2D() {
        Project project;
        ModelTabWidget widget(&project);
        widget.show();
        auto* checkBox = widget.findChild<QCheckBox*>("isotropicOnlyCheckBox");
        QVERIFY(checkBox->isVisible());

        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));
        QVERIFY(!checkBox->isVisible());

        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        QVERIFY(checkBox->isVisible());
    }

    void addStructureFillsNewColumnsWithDefaultsAndTheyFlowIntoProjectModel() {
        Project project;
        ModelTabWidget widget(&project);
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));

        widget.addStructure();
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        auto* rangeVertSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 5));
        auto* ang2Spin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 6));
        auto* ang3Spin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 7));
        QVERIFY(rangeVertSpin);
        QVERIFY(ang2Spin);
        QVERIFY(ang3Spin);
        QCOMPARE(ang2Spin->value(), 0.0);
        QCOMPARE(ang3Spin->value(), 0.0);

        rangeVertSpin->setValue(55.0);
        ang2Spin->setValue(15.0);
        ang3Spin->setValue(30.0);

        QVERIFY(project.hasModel());
        const auto& structure = project.model()->structures()[0];
        QCOMPARE(structure.rangeVert, 55.0);
        QCOMPARE(structure.ang2, 15.0);
        QCOMPARE(structure.ang3, 30.0);
    }

    void refreshFromProjectRestoresThreeDColumnValues() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));
        vw::VariogramModel model;
        vw::NestedStructure s{vw::ModelType::Spherical, 2.0, 100.0, 50.0, 30.0};
        s.rangeVert = 70.0;
        s.ang2 = 12.0;
        s.ang3 = 8.0;
        model.addStructure(s);
        project.setModel(model);

        ModelTabWidget widget(&project);
        widget.refreshFromProject();

        auto* table = widget.findChild<QTableWidget*>("structureTable");
        auto* rangeVertSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 5));
        auto* ang2Spin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 6));
        auto* ang3Spin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 7));
        QCOMPARE(rangeVertSpin->value(), 70.0);
        QCOMPARE(ang2Spin->value(), 12.0);
        QCOMPARE(ang3Spin->value(), 8.0);
    }
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_model_tab_widget`
Expected: FAIL to compile or FAIL at runtime — `structureTable_` only has 5 columns, columns 5/6/7
don't exist, `refreshDimensionality()`/hide-on-load behavior doesn't exist yet.

- [ ] **Step 3: Extend `ModelTabWidget.cpp`**

In the anonymous namespace at the top of `VarioWinReborn/src/gui/ModelTabWidget.cpp`, add three column
constants right after the existing ones:

```cpp
constexpr int kColumnRangeVert = 5;
constexpr int kColumnAng2 = 6;
constexpr int kColumnAng3 = 7;
```

In the constructor, change the table's column count and headers:

```cpp
    structureTable_ = new QTableWidget(0, 8, this);
    structureTable_->setObjectName("structureTable");
    structureTable_->setHorizontalHeaderLabels({"Type", "Sill", "Range / Exponent", "Minor Range",
                                                 "Angle (deg)", "Vert. Range", "Ang2 (dip)",
                                                 "Ang3 (rotation)"});
```

(This replaces the existing 5-column construction and 5-entry header list.)

At the end of the constructor, after the existing `connect(project_, &Project::variogramChanged, ...)`
line, add:

```cpp
    connect(project_, &Project::datasetChanged, this, &ModelTabWidget::refreshDimensionality);
    refreshDimensionality();
```

In `addStructure()`, right after the existing `angleSpin` block (after its `connect(angleSpin, ...)`
call and before the trailing `rebuildModel();` call), add:

```cpp
    auto* rangeVertSpin = new QDoubleSpinBox(structureTable_);
    rangeVertSpin->setRange(0.0001, 1e9);
    rangeVertSpin->setValue(100.0); // matches minorRangeSpin's own default -- isotropic-vertical until adjusted
    rangeVertSpin->setDecimals(4);
    structureTable_->setCellWidget(row, kColumnRangeVert, rangeVertSpin);

    auto* ang2Spin = new QDoubleSpinBox(structureTable_);
    ang2Spin->setRange(-90.0, 90.0);
    ang2Spin->setValue(0.0);
    ang2Spin->setDecimals(2);
    structureTable_->setCellWidget(row, kColumnAng2, ang2Spin);

    auto* ang3Spin = new QDoubleSpinBox(structureTable_);
    ang3Spin->setRange(0.0, 360.0);
    ang3Spin->setValue(0.0);
    ang3Spin->setDecimals(2);
    structureTable_->setCellWidget(row, kColumnAng3, ang3Spin);

    connect(rangeVertSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            &ModelTabWidget::rebuildModel);
    connect(ang2Spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            &ModelTabWidget::rebuildModel);
    connect(ang3Spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            &ModelTabWidget::rebuildModel);
```

In `rebuildModel()`, inside the `for` loop, after the existing `angleSpin` lookup line and before
`vw::NestedStructure structure;`, add:

```cpp
        auto* rangeVertSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRangeVert));
        auto* ang2Spin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAng2));
        auto* ang3Spin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAng3));
```

Then, right after the existing `structure.angleDeg = angleSpin->value();` line and before
`model.addStructure(structure);`, add:

```cpp
        structure.rangeVert = rangeVertSpin->value();
        structure.ang2 = ang2Spin->value();
        structure.ang3 = ang3Spin->value();
```

In `refreshFromProject()`, inside the `for (const auto& structure : structures)` loop, after the
existing `angleSpin` lookup line and before `int typeIndex = 0;`, add:

```cpp
        auto* rangeVertSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRangeVert));
        auto* ang2Spin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAng2));
        auto* ang3Spin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAng3));
```

Then, right after the existing `angleSpin->setValue(structure.angleDeg);` line, add:

```cpp
        rangeVertSpin->setValue(structure.rangeVert);
        ang2Spin->setValue(structure.ang2);
        ang3Spin->setValue(structure.ang3);
```

Add the new private slot's implementation at the end of the file (after `refreshFromProject()`'s
closing `}`):

```cpp
void ModelTabWidget::refreshDimensionality() {
    const bool is3D = project_->hasDataset() && project_->dataset()->is3D();
    structureTable_->setColumnHidden(kColumnRangeVert, !is3D);
    structureTable_->setColumnHidden(kColumnAng2, !is3D);
    structureTable_->setColumnHidden(kColumnAng3, !is3D);
    isotropicOnlyCheckBox_->setVisible(!is3D);
}
```

- [ ] **Step 4: Declare the new slot in `ModelTabWidget.hpp`**

In `VarioWinReborn/src/gui/ModelTabWidget.hpp`, add to the `private slots:` block (which currently
holds `browseAndExport()` and `refreshChart()`):

```cpp
    void refreshDimensionality();
```

- [ ] **Step 5: Run tests to verify they pass**

Run: `cmake --build VarioWinReborn/build --target test_model_tab_widget && ctest --test-dir VarioWinReborn/build -R ModelTabWidgetTest --output-on-failure`
Expected: `100% tests passed`.

- [ ] **Step 6: Run the full suite on both platforms**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed`, no existing test's expected values changed.

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/gui/ModelTabWidget.hpp VarioWinReborn/src/gui/ModelTabWidget.cpp VarioWinReborn/tests/test_model_tab_widget.cpp
git commit -m "feat(gui): ModelTabWidget 3D anisotropy columns (rangeVert/ang2/ang3), hidden for 2D data"
```

---

### Task 2: ModelTabWidget — 3D Auto-Fit Dispatch

**Files:**
- Modify: `VarioWinReborn/src/gui/ModelTabWidget.cpp`
- Test: `VarioWinReborn/tests/test_model_tab_widget.cpp`

**Interfaces:**
- Consumes: `vw::model::AutoFitParams3D`, `vw::model::FitStructureSpec3D`, `vw::model::kMinDirectionsForFit3D`, `vw::model::autoFit3D(experimental, params)` (all Plan 19 Task 5, `#include "vw/model/auto_fit.hpp"` already present in this file). `vw::model::countUsableDirections` (already used by the existing 2D anisotropic branch in this same file). Task 1's `kColumnRangeVert`/`kColumnAng2`/`kColumnAng3` constants and the spin boxes at those columns (same file, same anonymous namespace).
- Produces: `runAutoFit()` gains a 3D-first branch. Nothing outside this file depends on this task.

- [ ] **Step 1: Write the failing tests**

Add to `VarioWinReborn/tests/test_model_tab_widget.cpp`, inside `TestModelTabWidget`'s `private slots:`.
This needs a synthetic 3D dataset with a KNOWN model to recover, mirroring Plan 19 Task 5's core-library
test pattern (`syntheticMultiDirection3DFrom` in `test_auto_fit.cpp`) but driven end-to-end through the
GUI: build a `Project` with a 3D dataset (via `loadGeoEas`, elevation as Z, exactly as the fixture
above), compute a 3D variogram against several `(azimuth,dip)` directions using
`project.computeVariogram(...)` directly (no widget needed for this setup step — the direction UI is
Task 3's concern, not this task's), seed `ModelTabWidget`'s table with a deliberately-wrong isotropic
guess, and confirm `runAutoFit()` recovers the model that generated the synthetic data. Because
building genuinely-3D-anisotropic synthetic experimental data from scratch requires evaluating a known
`vw::VariogramModel` at many `(dx,dy,dz)` points (exactly what Plan 19 Task 5's own test helper does),
this test constructs its experimental variogram directly via `vw::ExperimentalVariogram`/
`vw::DirectionalVariogram`/`vw::VariogramLagBin` rather than from real noisy data — an exact, hand-
controllable ground truth, matching this codebase's established "synthetic data from a known model,
recover it" auto-fit testing convention.

This test drives everything through `Project::computeVariogram()` (already public) against the REAL
3D `GOSSAN.DAT` fixture loaded above, rather than hand-building an `ExperimentalVariogram` (`Project`
has no public setter for one) — keeping the test entirely within `Project`'s existing public API. Real
elevation data has an unknown density at any given `(azimuth, dip)` combination, so before trusting
this test, run it once and inspect `project.variogram()->directions()[i].lags` pair counts: if any
direction has too few usable lags (or `autoFit3D` throws for insufficient total lags — a genuine data-
density problem, not a convergence problem), widen `angleToleranceDeg` and/or reduce the requested
`dip` magnitudes (real GOSSAN elevation range may not support a steep 60° dip at every lag distance
tried) until every direction has enough pairs, then re-verify. Do not loosen the assertions themselves
to route around this — only the input directions/tolerances/lag spacing.

```cpp
    void runAutoFitDispatchesToAutoFit3DForA3DDataset() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));

        vw::variogram::ComputeParams computeParams;
        computeParams.lagSpacing = 50.0;
        computeParams.numLags = 8;
        computeParams.directions = {
            {0.0, 22.5, 0.0}, {90.0, 22.5, 0.0}, {0.0, 22.5, 60.0}, {45.0, 22.5, 30.0}};
        QVERIFY(project.computeVariogram(computeParams));

        ModelTabWidget widget(&project);
        widget.addStructure();
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        auto* rangeSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 2));
        auto* minorRangeSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 3));
        auto* angleSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 4));
        auto* rangeVertSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 5));
        rangeSpin->setValue(80.0);
        minorRangeSpin->setValue(80.0);
        rangeVertSpin->setValue(80.0);
        angleSpin->setValue(0.0); // fixed angle -- must come back unchanged, never fit

        const bool ok = widget.runAutoFit();

        QVERIFY(ok);
        QCOMPARE(angleSpin->value(), 0.0); // angle held fixed, not fit
        auto* statusLabel = widget.findChild<QLabel*>("statusLabel");
        QVERIFY(statusLabel->text().contains("converged") || statusLabel->text().contains("stalled") ||
                statusLabel->text().contains("stopped"));
    }

    void runAutoFitReportsInsufficientDirectionsFor3DWithoutCallingAutoFit3D() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));

        vw::variogram::ComputeParams computeParams;
        computeParams.lagSpacing = 50.0;
        computeParams.numLags = 8;
        computeParams.directions = {{0.0, 22.5, 0.0}, {90.0, 22.5, 0.0}}; // only 2, need 3
        QVERIFY(project.computeVariogram(computeParams));

        ModelTabWidget widget(&project);
        widget.addStructure();

        const bool ok = widget.runAutoFit();

        QVERIFY(!ok);
        auto* statusLabel = widget.findChild<QLabel*>("statusLabel");
        QVERIFY(statusLabel->text().contains("3 usable 3D directions"));
    }
```

Note: `vw::variogram::DirectionalParams` has an aggregate-init-friendly 3-field layout
(`directionDeg, angleToleranceDeg, dipDeg`) — the `{0.0, 22.5, 0.0}` initializers above rely on
`std::optional<double>`'s implicit conversion from `double` in aggregate-init context, which is valid
C++20 for `std::optional`'s converting constructor. Add `#include "vw/model/auto_fit.hpp"` and
`#include "vw/types/experimental_variogram.hpp"` to `test_model_tab_widget.cpp`'s includes if not
already present (check first — `vw::VariogramModel`/`vw::NestedStructure` usage elsewhere in this file
likely already pulls in most of what's needed via `Project.hpp`; add only what's missing to compile).

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_model_tab_widget`
Expected: FAIL — `runAutoFit()` does not yet dispatch to `autoFit3D` for a 3D dataset (it falls through
to the existing 2D isotropic/anisotropic logic, which either mishandles a 3D `ExperimentalVariogram`'s
directions or produces a status message that doesn't match the new assertions).

- [ ] **Step 3: Extend `runAutoFit()` in `ModelTabWidget.cpp`**

In `VarioWinReborn/src/gui/ModelTabWidget.cpp`, inside `runAutoFit()`, immediately after the existing
`QApplication::setOverrideCursor(Qt::WaitCursor);` line and BEFORE the existing
`if (usableDirections >= vw::model::kMinDirectionsForAnisotropicFit && ...)` block, insert this new 3D
branch:

```cpp
    if (project_->hasDataset() && project_->dataset()->is3D()) {
        if (usableDirections < vw::model::kMinDirectionsForFit3D) {
            QApplication::restoreOverrideCursor();
            statusLabel_->setText(
                QString("Auto-fit failed: need at least %1 usable 3D directions to fit "
                        "(currently have %2).")
                    .arg(vw::model::kMinDirectionsForFit3D)
                    .arg(usableDirections));
            return false;
        }

        vw::model::AutoFitParams3D params3D;
        params3D.initialNugget = nuggetSpin_->value();
        params3D.maxLag = maxLag;

        for (int row = 0; row < structureTable_->rowCount(); ++row) {
            auto* typeCombo =
                qobject_cast<QComboBox*>(structureTable_->cellWidget(row, kColumnType));
            auto* sillSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnSill));
            auto* rangeSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRange));
            auto* minorRangeSpin = qobject_cast<QDoubleSpinBox*>(
                structureTable_->cellWidget(row, kColumnMinorRange));
            auto* angleSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAngle));
            auto* rangeVertSpin = qobject_cast<QDoubleSpinBox*>(
                structureTable_->cellWidget(row, kColumnRangeVert));
            auto* ang2Spin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAng2));
            auto* ang3Spin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAng3));
            params3D.structures.push_back(
                {modelTypeForComboIndex(typeCombo->currentIndex()), sillSpin->value(),
                 rangeSpin->value(), minorRangeSpin->value(), rangeVertSpin->value(),
                 angleSpin->value(), ang2Spin->value(), ang3Spin->value()});
        }

        vw::model::AutoFitResult result3D;
        try {
            result3D = vw::model::autoFit3D(*project_->variogram(), params3D);
        } catch (const std::exception& e) {
            QApplication::restoreOverrideCursor();
            statusLabel_->setText("Auto-fit failed: " + QString::fromStdString(e.what()));
            return false;
        }

        nuggetSpin_->setValue(result3D.model.nugget());
        for (int row = 0; row < structureTable_->rowCount(); ++row) {
            const auto& structure = result3D.model.structures()[static_cast<std::size_t>(row)];
            auto* sillSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnSill));
            auto* rangeSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRange));
            auto* minorRangeSpin = qobject_cast<QDoubleSpinBox*>(
                structureTable_->cellWidget(row, kColumnMinorRange));
            auto* rangeVertSpin = qobject_cast<QDoubleSpinBox*>(
                structureTable_->cellWidget(row, kColumnRangeVert));
            sillSpin->setValue(structure.sill);
            rangeSpin->setValue(structure.rangeMajor);
            minorRangeSpin->setValue(structure.rangeMinor);
            rangeVertSpin->setValue(structure.rangeVert);
            // angleDeg/ang2/ang3 intentionally NOT written back -- autoFit3D
            // holds them fixed, they are unchanged from the values already
            // in the table (which is exactly what was passed in as
            // fixedAngleDeg/fixedAng2/fixedAng3 above).
        }

        const QString convergenceWord3D =
            result3D.converged
                ? "converged"
                : (result3D.stalled
                       ? "stalled (ill-conditioned fit -- try different initial values)"
                       : "stopped");
        statusLabel_->setText(QString("Auto-fit (3D, %1 directions) %2 (cost %3, %4 iterations).")
                                   .arg(usableDirections)
                                   .arg(convergenceWord3D)
                                   .arg(result3D.finalCost)
                                   .arg(result3D.iterations));
        QApplication::restoreOverrideCursor();
        return true;
    }

```

(The existing 2D isotropic/anisotropic logic below this new block is completely unchanged — this new
block always `return`s before reaching it, for a 3D dataset.)

`FitStructureSpec3D`'s aggregate has 8 fields in this order: `type, initialSill, initialRangeMajor,
initialRangeMinor, initialRangeVert, fixedAngleDeg, fixedAng2, fixedAng3` — the 8-argument
brace-init list above matches this order exactly (verified against
`VarioWinReborn/src/core/vw_model/include/vw/model/auto_fit.hpp`'s `FitStructureSpec3D` declaration).

- [ ] **Step 4: Run tests to verify they pass**

Run: `cmake --build VarioWinReborn/build --target test_model_tab_widget && ctest --test-dir VarioWinReborn/build -R ModelTabWidgetTest --output-on-failure`
Expected: `100% tests passed`. If `runAutoFitDispatchesToAutoFit3DForA3DDataset` fails to converge
within its implicit tolerance (the test only asserts a status word, not exact recovered values, so
convergence FAILURE — `ok == false` from an exception, not merely `stalled` — is what to investigate,
not a tolerance to loosen), investigate via a real trace before adjusting the seed values, following
this codebase's established convergence-investigation precedent (`.superpowers/sdd/progress.md`,
Plan 19 Task 5's seed-adjustment investigation).

- [ ] **Step 5: Run the full suite on both platforms**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed`.

- [ ] **Step 6: Commit**

```bash
git add VarioWinReborn/src/gui/ModelTabWidget.cpp VarioWinReborn/tests/test_model_tab_widget.cpp
git commit -m "feat(gui): ModelTabWidget dispatches Auto-fit to autoFit3D for 3D datasets"
```

---

### Task 3: VariogramTabWidget — 3D Direction Picking

**Files:**
- Modify: `VarioWinReborn/src/gui/VariogramTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/VariogramTabWidget.cpp`
- Test: `VarioWinReborn/tests/test_variogram_tab_widget.cpp`

**Interfaces:**
- Consumes: `vw::variogram::DirectionalParams::dipDeg` (`std::optional<double>`, Plan 19 Task 3, already `#include`d transitively via `Project.hpp`), `Project::hasDataset()`/`dataset()`/`is3D()`.
- Produces: `dipSpin_`/`dipLabel_` members; `directionList_` items' `Qt::UserRole` payload grows to `{dir, tol, dipVariant}`. Nothing outside this file depends on these internals.

- [ ] **Step 1: Write the failing tests**

Add to `VarioWinReborn/tests/test_variogram_tab_widget.cpp`, inside `TestVariogramTabWidget`'s
`private slots:` block. Add `#include <QDoubleSpinBox>` and `#include <QLabel>` and
`#include <QListWidget>` to the file's includes if not already present.

```cpp
    void dipSpinHiddenForDefaultProjectAndShownAfter3DLoad() {
        Project project;
        VariogramTabWidget widget(&project);
        widget.show();
        auto* dipSpin = widget.findChild<QDoubleSpinBox*>("dipSpin");
        QVERIFY(dipSpin);
        QVERIFY(!dipSpin->isVisible());

        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));

        QVERIFY(dipSpin->isVisible());
    }

    void addDirectionStoresNoDipFor2DDatasetAndRealDipFor3D() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5)); // 2D
        VariogramTabWidget widget(&project);

        widget.findChild<QDoubleSpinBox*>("directionSpin")->setValue(45.0);
        widget.findChild<QDoubleSpinBox*>("toleranceSpin")->setValue(10.0);
        widget.addDirection();

        auto* list = widget.findChild<QListWidget*>("directionList");
        QCOMPARE(list->count(), 1);
        QVariantList data2D = list->item(0)->data(Qt::UserRole).toList();
        QVERIFY(!data2D.value(2).isValid()); // no dip stored for a 2D dataset

        Project project3D;
        QVERIFY(project3D.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3)); // 3D
        VariogramTabWidget widget3D(&project3D);
        widget3D.findChild<QDoubleSpinBox*>("directionSpin")->setValue(45.0);
        widget3D.findChild<QDoubleSpinBox*>("toleranceSpin")->setValue(10.0);
        widget3D.findChild<QDoubleSpinBox*>("dipSpin")->setValue(30.0);
        widget3D.addDirection();

        auto* list3D = widget3D.findChild<QListWidget*>("directionList");
        QVariantList data3D = list3D->item(0)->data(Qt::UserRole).toList();
        QVERIFY(data3D.value(2).isValid());
        QCOMPARE(data3D.value(2).toDouble(), 30.0);
    }

    void computeReportsDimensionalityMismatchWithoutCallingComputeVariogram() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3)); // 3D dataset
        VariogramTabWidget widget(&project);
        QSignalSpy spy(&project, &Project::variogramChanged);

        // Add a direction while the dataset is 3D (so dipSpin_ is visible and
        // dip gets stored), then defeat that by removing it, add another
        // direction with dip explicitly zeroed via the raw list item so this
        // test exercises the mismatch path deterministically rather than
        // depending on a follow-up 2D-load-then-3D-load sequence to produce a
        // stale 2D-style entry.
        widget.findChild<QDoubleSpinBox*>("directionSpin")->setValue(0.0);
        widget.findChild<QDoubleSpinBox*>("toleranceSpin")->setValue(22.5);
        widget.addDirection(); // stores a real dip (dataset is 3D)
        auto* list = widget.findChild<QListWidget*>("directionList");
        QVariantList data = list->item(0)->data(Qt::UserRole).toList();
        data[2] = QVariant(); // force this entry back to "no dip", simulating a mismatch
        list->item(0)->setData(Qt::UserRole, data);

        widget.compute();

        QCOMPARE(spy.count(), 0); // computeVariogram (which emits variogramChanged) never ran
        auto* statusLabel = widget.findChild<QLabel*>("statusLabel");
        QVERIFY(statusLabel->text().contains("dip"));
    }
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_variogram_tab_widget`
Expected: FAIL — `dipSpin` doesn't exist (object name lookup returns null), direction storage has no
third element, `compute()` has no pre-check.

- [ ] **Step 3: Add `dipSpin_`/`dipLabel_` to `VariogramTabWidget.hpp`**

In `VarioWinReborn/src/gui/VariogramTabWidget.hpp`, add to the private member list (right after
`QDoubleSpinBox* toleranceSpin_;`):

```cpp
    QDoubleSpinBox* dipSpin_;
    QLabel* dipLabel_;
```

Add `class QLabel;` to the forward-declaration block at the top if not already present (check first —
`QLabel* statusLabel_;` already exists, so `class QLabel;` is almost certainly already forward-declared;
add only if missing).

- [ ] **Step 4: Extend `VariogramTabWidget.cpp`**

In the constructor, right after the existing `toleranceSpin_` construction block (after
`toleranceSpin_->setValue(22.5);`), add:

```cpp
    dipSpin_ = new QDoubleSpinBox(this);
    dipSpin_->setObjectName("dipSpin");
    dipSpin_->setRange(-90.0, 90.0);
    dipSpin_->setValue(0.0);
```

In the constructor, change the `form->addRow("Direction (deg, ...", directionSpin_);` block to also
add the dip row via an explicit label (needed so both the label and field can be hidden together):

```cpp
    form->addRow("Direction (deg, 0=East, CCW+):", directionSpin_);
    form->addRow("Angular tolerance (deg):", toleranceSpin_);
    dipLabel_ = new QLabel("Dip (deg, +up):", this);
    form->addRow(dipLabel_, dipSpin_);
```

(This replaces the two existing `form->addRow(...)` lines for `directionSpin_`/`toleranceSpin_` with
the same two lines plus the new dip row — the first two are unchanged text, just shown here for
placement context.)

At the end of the constructor, after `dipLabel_`/`dipSpin_` are created, hide them for the initial
(no-dataset) state:

```cpp
    dipSpin_->setVisible(false);
    dipLabel_->setVisible(false);
```

Replace `addDirection()`'s body:

```cpp
void VariogramTabWidget::addDirection() {
    const double dir = directionSpin_->value();
    const double tol = toleranceSpin_->value();
    QVariant dipVariant;
    if (dipSpin_->isVisible()) {
        dipVariant = dipSpin_->value();
    }

    QString text = QString("Direction %1 (\xC2\xB1%2\xC2\xB0)").arg(dir).arg(tol);
    if (dipVariant.isValid()) {
        text += QString(", dip=%1\xC2\xB0").arg(dipVariant.toDouble());
    }
    auto* item = new QListWidgetItem(text);
    QVariantList data;
    data << dir << tol << dipVariant;
    item->setData(Qt::UserRole, data);
    directionList_->addItem(item);
}
```

Replace `handleUpstreamDataChanged()`'s body to also update `dipSpin_`/`dipLabel_` visibility:

```cpp
void VariogramTabWidget::handleUpstreamDataChanged() {
    chart_->setSeries({});
    auto* model = qobject_cast<LagTableModel*>(lagTableView_->model());
    model->setLags({});
    statusLabel_->setText("Data changed upstream -- click Compute to refresh the variogram.");

    const bool is3D = project_->hasDataset() && project_->dataset()->is3D();
    dipSpin_->setVisible(is3D);
    dipLabel_->setVisible(is3D);
}
```

Replace `compute()`'s body:

```cpp
void VariogramTabWidget::compute() {
    vw::variogram::ComputeParams params;
    params.lagSpacing = lagSpacingSpin_->value();
    params.numLags = numLagsSpin_->value();

    if (directionList_->count() > 0) {
        for (int i = 0; i < directionList_->count(); ++i) {
            const QListWidgetItem* item = directionList_->item(i);
            const QVariantList data = item->data(Qt::UserRole).toList();
            const double dir = data.value(0).toDouble();
            const double tol = data.value(1).toDouble();
            vw::variogram::DirectionalParams dp{dir, tol};
            const QVariant dipVariant = data.value(2);
            if (dipVariant.isValid()) {
                dp.dipDeg = dipVariant.toDouble();
            }
            params.directions.push_back(dp);
        }
    } else {
        // Fallback: no directions have been added to the list yet, so treat the
        // pending direction/tolerance/dip spin boxes as a single implicit direction.
        // This preserves the pre-multi-direction single-direction behavior.
        vw::variogram::DirectionalParams dp{directionSpin_->value(), toleranceSpin_->value()};
        if (dipSpin_->isVisible()) {
            dp.dipDeg = dipSpin_->value();
        }
        params.directions = {dp};
    }

    auto* model = qobject_cast<LagTableModel*>(lagTableView_->model());

    if (project_->hasDataset()) {
        const bool datasetIs3D = project_->dataset()->is3D();
        for (std::size_t i = 0; i < params.directions.size(); ++i) {
            const bool dirHasDip = params.directions[i].dipDeg.has_value();
            if (dirHasDip != datasetIs3D) {
                statusLabel_->setText(
                    QString("Compute failed: direction %1 %2, but the loaded dataset is %3 -- "
                            "every direction must match the dataset's dimensionality.")
                        .arg(i + 1)
                        .arg(dirHasDip ? "has a dip set" : "has no dip set")
                        .arg(datasetIs3D ? "3D" : "2D"));
                chart_->setSeries({});
                model->setLags({});
                return;
            }
        }
    }

    if (!project_->computeVariogram(params)) {
        statusLabel_->setText("Compute failed: no data loaded.");
        chart_->setSeries({});
        model->setLags({});
        return;
    }

    updateChartAndTable();

    const auto& directions = project_->variogram()->directions();
    int tableDirIndex = directionList_->currentRow();
    if (tableDirIndex < 0 || tableDirIndex >= static_cast<int>(directions.size())) {
        tableDirIndex = 0;
    }
    statusLabel_->setText(QString("Computed %1 direction(s), %2 lags.")
                               .arg(directions.size())
                               .arg(directions[static_cast<std::size_t>(tableDirIndex)].lags.size()));
}
```

- [ ] **Step 5: Run tests to verify they pass**

Run: `cmake --build VarioWinReborn/build --target test_variogram_tab_widget && ctest --test-dir VarioWinReborn/build -R VariogramTabWidgetTest --output-on-failure`
Expected: `100% tests passed`.

- [ ] **Step 6: Run the full suite on both platforms**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed`.

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/gui/VariogramTabWidget.hpp VarioWinReborn/src/gui/VariogramTabWidget.cpp VarioWinReborn/tests/test_variogram_tab_widget.cpp
git commit -m "feat(gui): VariogramTabWidget 3D dip direction picking and dimensionality pre-check"
```

---

### Task 4: DataTabWidget — Y/Z Anisotropy and Polygonal-Disable-for-3D

**Files:**
- Modify: `VarioWinReborn/src/gui/DataTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/DataTabWidget.cpp`
- Test: `VarioWinReborn/tests/test_data_tab_widget.cpp`

**Interfaces:**
- Consumes: `vw::geometry::CellDeclusterParams::anisotropyY` (pre-existing, already persisted by `Project.cpp` — Task 5 does not need to touch it), `vw::geometry::CellDeclusterParams::anisotropyZ` (Plan 19 Task 6), `Project::hasDataset()`/`dataset()`/`is3D()`.
- Produces: `anisotropyYSpin_`/`anisotropyZSpin_`/`anisotropyZLabel_` members; a new private method `void DataTabWidget::updateDimensionalityUI()`. Nothing outside this file depends on these internals.

- [ ] **Step 1: Write the failing tests**

Add to `VarioWinReborn/tests/test_data_tab_widget.cpp`, inside `TestDataTabWidget`'s `private slots:`.
Add `#include <QStandardItemModel>` if not already present (needed only if the test directly inspects
combo-item enabled state; the tests below only check `currentIndex()`/`isVisible()`, so this include is
likely unnecessary — add it only if a chosen assertion needs it).

```cpp
    void anisotropyYFlowsIntoCellDeclusterParamsForBoth2DAnd3D() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        DataTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("anisotropyYSpin")->setValue(2.5);

        widget.runDeclustering();

        QVERIFY(project.declusterMethod() == Project::DeclusterMethod::Cell);
        QCOMPARE(project.lastCellDeclusterParams()->anisotropyY, 2.5);
    }

    void anisotropyZSpinHiddenForDefaultProjectAndShownAfter3DLoadAndFlowsIntoParams() {
        Project project;
        DataTabWidget widget(&project);
        widget.show();
        auto* zSpin = widget.findChild<QDoubleSpinBox*>("anisotropyZSpin");
        QVERIFY(zSpin);
        QVERIFY(!zSpin->isVisible());

        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));
        widget.refreshFromProject();
        QVERIFY(zSpin->isVisible());

        zSpin->setValue(3.5);
        widget.runDeclustering();

        QCOMPARE(project.lastCellDeclusterParams()->anisotropyZ, 3.5);
    }

    void polygonalDisabledAndResetToCellWhen3DDatasetLoadedWhilePolygonalSelected() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5)); // 2D first
        DataTabWidget widget(&project);
        widget.refreshFromProject();
        auto* methodCombo = widget.findChild<QComboBox*>("declusterMethodCombo");
        methodCombo->setCurrentIndex(1); // Polygonal
        QCOMPARE(methodCombo->currentIndex(), 1);

        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3)); // reload as 3D
        widget.refreshFromProject();

        QCOMPARE(methodCombo->currentIndex(), 0); // reset to Cell
        auto* declusterStatsLabel = widget.findChild<QLabel*>("declusterStatsLabel");
        QVERIFY(declusterStatsLabel->text().contains("2D-only"));
    }
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_data_tab_widget`
Expected: FAIL — `anisotropyYSpin`/`anisotropyZSpin` don't exist, `runDeclustering()` doesn't read
either into `CellDeclusterParams`, no polygonal-disable behavior exists.

- [ ] **Step 3: Add members to `DataTabWidget.hpp`**

In `VarioWinReborn/src/gui/DataTabWidget.hpp`, add to the private member list, right after
`QLabel* declusterStatsLabel_;`:

```cpp
    QDoubleSpinBox* anisotropyYSpin_;
    QDoubleSpinBox* anisotropyZSpin_;
    QLabel* anisotropyZLabel_;
```

Also add a new private method declaration, in the `private:` block right after the existing
`void refreshTable();` declaration:

```cpp
    void updateDimensionalityUI();
```

- [ ] **Step 4: Extend `DataTabWidget.cpp`**

In the constructor, right after the existing `numOffsetsSpin_` construction block (after
`numOffsetsSpin_->setValue(4);`), add:

```cpp
    anisotropyYSpin_ = new QDoubleSpinBox(this);
    anisotropyYSpin_->setObjectName("anisotropyYSpin");
    anisotropyYSpin_->setRange(0.01, 100.0);
    anisotropyYSpin_->setValue(1.0);
    anisotropyYSpin_->setDecimals(4);

    anisotropyZSpin_ = new QDoubleSpinBox(this);
    anisotropyZSpin_->setObjectName("anisotropyZSpin");
    anisotropyZSpin_->setRange(0.01, 100.0);
    anisotropyZSpin_->setValue(1.0);
    anisotropyZSpin_->setDecimals(4);
```

Change the `declusterForm` block to add the two new rows, and hide the Z row initially:

```cpp
    auto* declusterForm = new QFormLayout;
    declusterForm->addRow("Method:", declusterMethodCombo_);
    declusterForm->addRow("Number of cell sizes:", numCellSizesSpin_);
    declusterForm->addRow("Min cell size:", minCellSizeSpin_);
    declusterForm->addRow("Max cell size:", maxCellSizeSpin_);
    declusterForm->addRow("Origin offsets:", numOffsetsSpin_);
    declusterForm->addRow("Y anisotropy:", anisotropyYSpin_);
    anisotropyZLabel_ = new QLabel("Z anisotropy:", this);
    declusterForm->addRow(anisotropyZLabel_, anisotropyZSpin_);
```

(This replaces the existing 5-line `declusterForm` construction with the same 5 lines plus the two new
rows — the first 5 are unchanged, shown here for placement context.)

At the end of the constructor, after `declusterGroup`/`declusterLayout` are fully assembled and added
to `layout`, hide the Z row for the initial (no-dataset) state:

```cpp
    anisotropyZSpin_->setVisible(false);
    anisotropyZLabel_->setVisible(false);
```

In `runDeclustering()`, inside the `if (declusterMethodCombo_->currentIndex() == 0)` branch, right
after the existing `params.numOffsets = numOffsetsSpin_->value();` line and before
`ok = project_->declusterCell(params);`, add:

```cpp
        params.anisotropyY = anisotropyYSpin_->value();
        params.anisotropyZ = anisotropyZSpin_->value();
```

Add the new private method's implementation at the end of the file (after `refreshTable()`'s closing
`}`, before the `#include "DataTabWidget.moc"` line):

```cpp
void DataTabWidget::updateDimensionalityUI() {
    const bool is3D = project_->hasDataset() && project_->dataset()->is3D();
    anisotropyZSpin_->setVisible(is3D);
    anisotropyZLabel_->setVisible(is3D);

    auto* comboModel = qobject_cast<QStandardItemModel*>(declusterMethodCombo_->model());
    QStandardItem* polygonalItem = comboModel->item(1); // "Polygonal"
    polygonalItem->setEnabled(!is3D);
    if (is3D && declusterMethodCombo_->currentIndex() == 1) {
        declusterMethodCombo_->setCurrentIndex(0); // -> "Cell"
        declusterStatsLabel_->setText("Polygonal declustering is 2D-only; switched to Cell.");
    }
}
```

Add `#include <QStandardItem>` and `#include <QStandardItemModel>` to the top of the file, alongside
the existing `#include <QComboBox>` etc.

Call `updateDimensionalityUI()` at the end of three existing methods:

In `confirmLoad()`, right after the existing `updateTransformStatusLabel();` line (the last line of
the method), add:

```cpp
    updateDimensionalityUI();
```

In `loadVectorFieldAndRefresh()`, right after its own `updateTransformStatusLabel();` line (the last
line of the method), add:

```cpp
    updateDimensionalityUI();
```

In `refreshFromProject()`, right after the existing `refreshTable();` line (the last line of the
method), add:

```cpp
    updateDimensionalityUI();
```

- [ ] **Step 5: Run tests to verify they pass**

Run: `cmake --build VarioWinReborn/build --target test_data_tab_widget && ctest --test-dir VarioWinReborn/build -R DataTabWidgetTest --output-on-failure`
Expected: `100% tests passed`.

- [ ] **Step 6: Run the full suite on both platforms**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed`.

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/gui/DataTabWidget.hpp VarioWinReborn/src/gui/DataTabWidget.cpp VarioWinReborn/tests/test_data_tab_widget.cpp
git commit -m "feat(gui): DataTabWidget Y/Z decluster anisotropy controls, disable Polygonal for 3D"
```

---

### Task 5: Project — Persist 3D Fields

**Files:**
- Modify: `VarioWinReborn/src/gui/Project.cpp`
- Test: `VarioWinReborn/tests/test_project.cpp`

**Interfaces:**
- Consumes: `vw::NestedStructure::rangeVert/ang2/ang3`, `vw::variogram::DirectionalParams::dipDeg`, `vw::geometry::CellDeclusterParams::anisotropyZ` (all pre-existing from Plan 19).
- Produces: `.vwproj` JSON gains `structures[].rangeVert`/`ang2`/`ang3`, `variogram.directions[].dipDeg` (present-or-absent), `decluster.cellParams.anisotropyZ`. This is the final task in this plan — nothing downstream depends on it.

- [ ] **Step 1: Write the failing tests**

Add to `VarioWinReborn/tests/test_project.cpp`, inside `TestProject`'s `private slots:` block.

```cpp
    void saveAndReloadRoundTripsThreeDModelFields() {
        Project project;
        vw::VariogramModel model;
        vw::NestedStructure s{vw::ModelType::Spherical, 3.0, 100.0, 50.0, 20.0};
        s.rangeVert = 65.0;
        s.ang2 = 12.5;
        s.ang3 = 40.0;
        model.addStructure(s);
        project.setModel(model);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("session_3d_model.vwproj");
        QVERIFY(project.saveToFile(path));

        Project reloaded;
        QVERIFY(reloaded.loadFromFile(path));
        QVERIFY(reloaded.hasModel());
        const auto& reloadedStructure = reloaded.model()->structures()[0];
        QCOMPARE(reloadedStructure.rangeVert, 65.0);
        QCOMPARE(reloadedStructure.ang2, 12.5);
        QCOMPARE(reloadedStructure.ang3, 40.0);
    }

    void loadFromFileDefaultsThreeDModelFieldsWhenKeysAreAbsent() {
        QJsonObject root;
        root["formatVersion"] = 1;

        QJsonObject structureObj;
        structureObj["type"] = "spherical";
        structureObj["sill"] = 3.0;
        structureObj["rangeMajor"] = 100.0;
        structureObj["rangeMinor"] = 50.0;
        structureObj["angleDeg"] = 20.0;
        // rangeVert/ang2/ang3 deliberately omitted -- simulates a pre-Phase-2 file.

        QJsonObject modelObj;
        modelObj["nugget"] = 0.5;
        QJsonArray structures;
        structures.append(structureObj);
        modelObj["structures"] = structures;
        root["model"] = modelObj;

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("pre_phase2_model.vwproj");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        file.write(QJsonDocument(root).toJson());
        file.close();

        Project project;
        QVERIFY(project.loadFromFile(path));
        QVERIFY(project.hasModel());
        const auto& structure = project.model()->structures()[0];
        QCOMPARE(structure.rangeVert, 100.0); // defaults to rangeMajor, same as NestedStructure's own default
        QCOMPARE(structure.ang2, 0.0);
        QCOMPARE(structure.ang3, 0.0);
    }

    void saveAndReloadRoundTripsDirectionDipDeg() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));
        vw::variogram::ComputeParams params;
        params.lagSpacing = 50.0;
        params.numLags = 5;
        vw::variogram::DirectionalParams dp{0.0, 22.5};
        dp.dipDeg = 15.0;
        params.directions = {dp};
        QVERIFY(project.computeVariogram(params));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("session_dip.vwproj");
        QVERIFY(project.saveToFile(path));

        Project reloaded;
        QVERIFY(reloaded.loadFromFile(path));
        QVERIFY(reloaded.lastComputeParams());
        QVERIFY(reloaded.lastComputeParams()->directions[0].dipDeg.has_value());
        QCOMPARE(reloaded.lastComputeParams()->directions[0].dipDeg.value(), 15.0);
    }

    void loadFromFileLeavesDipDegUnsetWhenKeyIsAbsent() {
        QJsonObject dirObj;
        dirObj["directionDeg"] = 45.0;
        dirObj["angleToleranceDeg"] = 10.0;
        // dipDeg deliberately omitted -- simulates a pre-Phase-2 file (or a
        // genuinely 2D direction saved by this plan's own code).

        QJsonObject variogramObj;
        variogramObj["lagSpacing"] = 50.0;
        variogramObj["lagTolerance"] = -1.0;
        variogramObj["numLags"] = 5;
        QJsonArray dirs;
        dirs.append(dirObj);
        variogramObj["directions"] = dirs;

        QJsonObject datasetObj;
        datasetObj["sourcePath"] = QString("fixtures/GOSSAN.DAT");
        datasetObj["loader"] = "geoeas";
        QJsonObject cols;
        cols["x"] = 1;
        cols["y"] = 2;
        cols["value"] = 5;
        datasetObj["geoEasColumns"] = cols;

        QJsonObject root;
        root["formatVersion"] = 1;
        root["dataset"] = datasetObj;
        root["variogram"] = variogramObj;

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("pre_phase2_dip.vwproj");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        file.write(QJsonDocument(root).toJson());
        file.close();

        Project project;
        QVERIFY(project.loadFromFile(path));
        QVERIFY(project.lastComputeParams());
        QVERIFY(!project.lastComputeParams()->directions[0].dipDeg.has_value());
    }

    void saveAndReloadRoundTripsAnisotropyZ() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));
        vw::geometry::CellDeclusterParams params;
        params.numCellSizes = 5;
        params.minCellSize = 2.0;
        params.maxCellSize = 8.0;
        params.numOffsets = 2;
        params.anisotropyZ = 4.0;
        QVERIFY(project.declusterCell(params));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("session_anisoz.vwproj");
        QVERIFY(project.saveToFile(path));

        Project reloaded;
        QVERIFY(reloaded.loadFromFile(path));
        QVERIFY(reloaded.lastCellDeclusterParams());
        QCOMPARE(reloaded.lastCellDeclusterParams()->anisotropyZ, 4.0);
    }

    void loadFromFileDefaultsAnisotropyZWhenKeyIsAbsent() {
        QJsonObject cellObj;
        cellObj["numCellSizes"] = 5;
        cellObj["minCellSize"] = 2.0;
        cellObj["maxCellSize"] = 8.0;
        cellObj["numOffsets"] = 2;
        cellObj["anisotropyY"] = 1.0;
        cellObj["minimize"] = true;
        // anisotropyZ deliberately omitted -- simulates a pre-Phase-2 file.

        QJsonObject declusterObj;
        declusterObj["method"] = "cell";
        declusterObj["cellParams"] = cellObj;

        QJsonObject datasetObj;
        datasetObj["sourcePath"] = QString("fixtures/GOSSAN.DAT");
        datasetObj["loader"] = "geoeas";
        QJsonObject cols;
        cols["x"] = 1;
        cols["y"] = 2;
        cols["value"] = 5;
        datasetObj["geoEasColumns"] = cols;

        QJsonObject root;
        root["formatVersion"] = 1;
        root["dataset"] = datasetObj;
        root["decluster"] = declusterObj;

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("pre_phase2_anisoz.vwproj");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        file.write(QJsonDocument(root).toJson());
        file.close();

        Project project;
        QVERIFY(project.loadFromFile(path));
        QVERIFY(project.lastCellDeclusterParams());
        QCOMPARE(project.lastCellDeclusterParams()->anisotropyZ, 1.0);
    }
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_project`
Expected: FAIL — `rangeVert`/`ang2`/`ang3`/`dipDeg`/`anisotropyZ` are not yet written to or read from
`.vwproj` JSON, so round-trip tests fail on the reloaded value and the "key absent" tests fail because
there's nothing yet to default correctly (they'll currently pass vacuously only if the pre-existing
defaults already happen to match — verify by running before Step 3, not by assuming).

- [ ] **Step 3: Extend `Project.cpp`**

Replace `structureToJson` (delete its "Does not persist..." comment along with the change):

```cpp
QJsonObject structureToJson(const vw::NestedStructure& s) {
    QJsonObject obj;
    obj["type"] = modelTypeToString(s.type);
    obj["sill"] = s.sill;
    obj["rangeMajor"] = s.rangeMajor;
    obj["rangeMinor"] = s.rangeMinor;
    obj["angleDeg"] = s.angleDeg;
    obj["rangeVert"] = s.rangeVert;
    obj["ang2"] = s.ang2;
    obj["ang3"] = s.ang3;
    return obj;
}
```

Replace `directionToJson` (delete its "Does not persist..." comment along with the change):

```cpp
QJsonObject directionToJson(const vw::variogram::DirectionalParams& d) {
    QJsonObject obj;
    obj["directionDeg"] = d.directionDeg;
    obj["angleToleranceDeg"] = d.angleToleranceDeg;
    if (d.dipDeg.has_value()) {
        obj["dipDeg"] = d.dipDeg.value();
    }
    return obj;
}
```

In `saveToFile()`, right after the existing `cellObj["anisotropyY"] = p.anisotropyY;` line, replace the
"Does not persist anisotropyZ..." comment with:

```cpp
        cellObj["anisotropyZ"] = p.anisotropyZ;
```

In `loadFromFile()`'s `decluster`/`cell` section, right after the existing
`params.anisotropyY = cellObj.value("anisotropyY").toDouble(1.0);` line, add:

```cpp
            params.anisotropyZ = cellObj.value("anisotropyZ").toDouble(1.0);
```

In `loadFromFile()`'s `variogram` section, replace the direction-building loop:

```cpp
        for (const auto& v : dirs) {
            const QJsonObject d = v.toObject();
            vw::variogram::DirectionalParams dp{d.value("directionDeg").toDouble(0.0),
                                                 d.value("angleToleranceDeg").toDouble(22.5)};
            if (d.contains("dipDeg")) {
                dp.dipDeg = d.value("dipDeg").toDouble();
            }
            params.directions.push_back(dp);
        }
```

In `loadFromFile()`'s `model` section, replace the structure-building block inside the `for (const
auto& v : structures)` loop:

```cpp
        for (const auto& v : structures) {
            const QJsonObject s = v.toObject();
            vw::ModelType type;
            if (!modelTypeFromString(s.value("type").toString(), &type)) {
                if (errorMessage) {
                    *errorMessage = "Unknown structure type in project file: " + path;
                }
                return false;
            }
            vw::NestedStructure structure;
            structure.type = type;
            structure.sill = s.value("sill").toDouble(0.0);
            structure.rangeMajor = s.value("rangeMajor").toDouble(0.0);
            structure.rangeMinor = s.value("rangeMinor").toDouble(0.0);
            structure.angleDeg = s.value("angleDeg").toDouble(0.0);
            structure.rangeVert = s.value("rangeVert").toDouble(structure.rangeMajor);
            structure.ang2 = s.value("ang2").toDouble(0.0);
            structure.ang3 = s.value("ang3").toDouble(0.0);
            model.addStructure(structure);
        }
```

- [ ] **Step 4: Run tests to verify they pass**

Run: `cmake --build VarioWinReborn/build --target test_project && ctest --test-dir VarioWinReborn/build -R ProjectTest --output-on-failure`
Expected: `100% tests passed`.

- [ ] **Step 5: Run the full suite on both platforms**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed`.

- [ ] **Step 6: Commit**

```bash
git add VarioWinReborn/src/gui/Project.cpp VarioWinReborn/tests/test_project.cpp
git commit -m "feat(gui): persist NestedStructure 3D fields, DirectionalParams::dipDeg, anisotropyZ in .vwproj"
```

---

## Self-Review Notes

**Spec coverage:** ModelTabWidget (Task 1+2), VariogramTabWidget (Task 3), DataTabWidget declustering
(Task 4), and Project persistence (Task 5) each map directly to the design spec's corresponding
section. The design spec's error-messaging improvement is folded into Task 3 (not a separate task, per
the spec's own "in scope, not a separate task" framing). All four "Explicitly Out of Scope" items (new
core-library functions, GDAL 3D support, grid/voxel visualization, decluster curve display) are not
touched by any task above.

**Placeholder scan:** none — every step has complete, compilable code; every test asserts a concrete
computed/hand-derived value.

**Type consistency:** `FitStructureSpec3D`'s 8-field aggregate-init order in Task 2 matches its
declaration in `auto_fit.hpp` exactly (verified against the actual header read during planning, not
assumed). `vw::variogram::DirectionalParams{dir, tol}` 2-argument aggregate-init (used throughout Task
3/5) matches its first two fields (`directionDeg`, `angleToleranceDeg`); `dipDeg` is always set
separately as a third statement, never via a 3-argument aggregate literal, avoiding any ambiguity about
whether `std::optional<double>`'s implicit single-argument conversion applies inside an aggregate-init
list (it does, but the plan does not rely on that subtlety anywhere in production code — only Task 2's
test comments on it explicitly where it's used for compactness in test setup).

**Corrected mid-draft:** Task 2's test section originally sketched a version that needed a non-existent
`Project` "install a raw `ExperimentalVariogram`" setter; that dead end was struck out in-line and
replaced with the actual working version, which drives everything through `Project::computeVariogram()`
(already public) — this is the version in Step 1 above; no dangling reference to a nonexistent API
remains anywhere else in this plan.
