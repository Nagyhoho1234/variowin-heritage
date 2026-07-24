# Decluster Curve Chart Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Surface `vw::geometry::CellDeclusterResult::curve` (already computed, currently discarded)
as a chart in `DataTabWidget`'s decluster group.

**Architecture:** Reuse the existing `LineChartWidget` exactly as `ModelTabWidget::refreshChart()`
already does — build one `Series` from `Project::declusterResult()->curve` and call `setSeries()`.

**Tech Stack:** C++20, Qt6 Widgets, no new dependencies.

## Global Constraints

- Dual-platform: verified on both Windows (vcpkg) and Linux (WSL/apt) via a clean rebuild + full
  `ctest` run.
- No manual launching of the GUI executable under any circumstances — `ctest` only.
- Every existing test must continue to pass unchanged with its original expected values.

---

### Task 1: Decluster Curve Chart

**Files:**
- Modify: `VarioWinReborn/src/gui/DataTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/DataTabWidget.cpp`
- Test: `VarioWinReborn/tests/test_data_tab_widget.cpp`

**Interfaces:**
- Consumes: `vw::geometry::CellDeclusterResult::curve` (`std::vector<std::pair<double,double>>`,
  already exists, populated by both the 2D and 3D `declusterCell` paths), `Project::declusterResult()`
  (already exists, returns `const vw::geometry::CellDeclusterResult*`, `nullptr` if none computed
  yet), `LineChartWidget::Series`/`setSeries()` (already exists — `struct Series { QString name;
  QVector<QPointF> points; QColor color; }`, `void setSeries(const QVector<Series>&)`).
- Produces: `DataTabWidget` gains a `LineChartWidget* declusterCurveChart_` member, object name
  `"declusterCurveChart"`. Nothing outside this file depends on it.

- [ ] **Step 1: Write the failing tests**

Add to `VarioWinReborn/tests/test_data_tab_widget.cpp`, inside `TestDataTabWidget`'s `private
slots:` block. Add `#include "LineChartWidget.hpp"` to the file's includes if not already present
(check first).

```cpp
    void runDeclusteringPopulatesCurveChartWithNumCellSizesPlusOnePoints() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        DataTabWidget widget(&project);
        widget.findChild<QSpinBox*>("numCellSizesSpin")->setValue(5);

        widget.runDeclustering();

        auto* chart = widget.findChild<LineChartWidget*>("declusterCurveChart");
        QVERIFY(chart);
        QCOMPARE(chart->series().size(), 1);
        QCOMPARE(chart->series()[0].points.size(), 6); // numCellSizes(5) + 1 candidate sizes

        // Cross-check against Project's own already-computed result, not a
        // separately re-derived expectation: the chart must show exactly
        // what declusterResult()->curve contains, point for point.
        const auto& curve = project.declusterResult()->curve;
        QCOMPARE(chart->series()[0].points.size(), static_cast<int>(curve.size()));
        for (int i = 0; i < chart->series()[0].points.size(); ++i) {
            QCOMPARE(chart->series()[0].points[i].x(), curve[static_cast<std::size_t>(i)].first);
            QCOMPARE(chart->series()[0].points[i].y(), curve[static_cast<std::size_t>(i)].second);
        }
    }

    void declusterCurveChartClearsOnFailedDecluster() {
        Project project; // no dataset loaded
        DataTabWidget widget(&project);

        widget.runDeclustering();

        auto* chart = widget.findChild<LineChartWidget*>("declusterCurveChart");
        QVERIFY(chart->series().isEmpty());
    }
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_data_tab_widget`
Expected: FAIL — `findChild<LineChartWidget*>("declusterCurveChart")` returns `nullptr` (the object
doesn't exist yet), causing the first test's `QVERIFY(chart)` to fail and the second test to crash
on `chart->series()`.

- [ ] **Step 3: Add the member to `DataTabWidget.hpp`**

Add `class LineChartWidget;` to the forward-declaration block at the top of
`VarioWinReborn/src/gui/DataTabWidget.hpp` (alongside the existing `class QComboBox;` etc.). Add to
the private member list, right after `QLabel* declusterStatsLabel_;`:

```cpp
    LineChartWidget* declusterCurveChart_;
```

- [ ] **Step 4: Extend `DataTabWidget.cpp`**

Add `#include "LineChartWidget.hpp"` to the top of `VarioWinReborn/src/gui/DataTabWidget.cpp`,
alongside the existing `#include "Project.hpp"`.

In the constructor, right after `declusterStatsLabel_->setObjectName("declusterStatsLabel");`, add:

```cpp
    declusterCurveChart_ = new LineChartWidget(this);
    declusterCurveChart_->setObjectName("declusterCurveChart");
```

In the constructor, change the `declusterLayout` block to also add the chart:

```cpp
    auto* declusterGroup = new QGroupBox("Cell Declustering", this);
    auto* declusterLayout = new QVBoxLayout(declusterGroup);
    declusterLayout->addLayout(declusterForm);
    declusterLayout->addWidget(declusterButton_);
    declusterLayout->addWidget(declusterStatsLabel_);
    declusterLayout->addWidget(declusterCurveChart_);
```

(This replaces the existing 4-line `declusterLayout` construction with the same 4 lines plus the new
chart row — the first 4 are unchanged, shown here for placement context.)

In `runDeclustering()`, replace the failure branch:

```cpp
    if (!ok) {
        declusterStatsLabel_->setText(
            "Decluster failed: no data loaded, or a computation error occurred.");
        declusterCurveChart_->setSeries({});
        return;
    }
```

In `runDeclustering()`, right after the existing
`declusterStatsLabel_->setText(QString("Naive mean: %1  Declustered mean: %2")...)` line and before
`refreshTable();`, add:

```cpp
    if (const auto* result = project_->declusterResult()) {
        LineChartWidget::Series curveSeries;
        curveSeries.name = "Declustered mean vs. cell size";
        curveSeries.color = Qt::blue;
        for (const auto& [cellSize, mean] : result->curve) {
            curveSeries.points.push_back(QPointF(cellSize, mean));
        }
        declusterCurveChart_->setSeries({curveSeries});
    } else {
        // Polygonal declustering has no cell-size sweep -- declusterResult()
        // returns nullptr for it (Project::declusterPolygon() resets
        // declusterResult_), so the chart stays empty for that method.
        declusterCurveChart_->setSeries({});
    }
```

- [ ] **Step 5: Run tests to verify they pass**

Run: `cmake --build VarioWinReborn/build --target test_data_tab_widget && ctest --test-dir VarioWinReborn/build -R DataTabWidgetTest --output-on-failure`
Expected: `100% tests passed`.

- [ ] **Step 6: Run the full suite on both platforms**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed`, no existing test's expected values changed.

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/gui/DataTabWidget.hpp VarioWinReborn/src/gui/DataTabWidget.cpp VarioWinReborn/tests/test_data_tab_widget.cpp
git commit -m "feat(gui): display the cell-declustering curve (cell size vs. declustered mean) as a chart"
```

---

## Self-Review Notes

**Spec coverage:** the single task covers the spec's entire scope (chart added, populated on
success, cleared on failure, polygonal method correctly leaves it empty since `declusterResult()`
returns `nullptr` after `declusterPolygon()`).

**Placeholder scan:** none — complete code in every step, both tests assert concrete values (one
cross-checked directly against `Project`'s own computed result rather than a separately hand-derived
number, appropriate since this task is pure display plumbing with no new computation to independently
verify).

**Type consistency:** `LineChartWidget::Series`/`setSeries()` signatures match the existing,
already-in-use API exactly (no new methods added to `LineChartWidget` itself).
