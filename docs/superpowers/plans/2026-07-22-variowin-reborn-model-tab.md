# VarioWin Reborn — Tab 3 Manual Model Fitting (Plan 3 of N) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the disabled "Model" placeholder tab from Plan 2 with a real Tab 3: build a
nested variogram model by hand (nugget + add/remove structures with type/sill/range), see it
live-overlaid on the experimental variogram from Tab 2, and export it to GSLIB parameter format.

**Architecture:** Extends `Project` (Plan 2) with a fourth piece of shared state — the fitted
`VariogramModel` — and adds `ModelTabWidget`, reusing `LineChartWidget` (Plan 2) for the overlay.
No new libraries: `vw::VariogramModel`/`NestedStructure`/`ModelType` (Plan 1, `vw_types`) already
has isotropic `evaluate()`; `vw::io::gslib::formatVariogramModel` (Plan 1, `vw_io_gslib`) already
produces the export text. This plan is pure GUI wiring over existing, tested math.

**Tech Stack:** Same as Plan 2 (C++20, Qt6 Widgets, `QT_QPA_PLATFORM=offscreen` for headless
widget tests).

**Explicitly out of scope:** auto-fit (Levenberg-Marquardt or cokriging) — manual-only, matching
how the original MODEL.EXE worked before any fitting automation. Anisotropy (structures are
isotropic here, matching `VariogramModel::evaluate()`'s current isotropic-only implementation —
adding anisotropic evaluation is a prerequisite for anisotropic UI and belongs with the auto-fit
plan, not here). Grid rasterization / Tab 4 — separate plan.

## Global Constraints

- Same as Plan 2's Global Constraints (C++20, Qt6 Widgets/Test, no new third-party dependency,
  headless widget tests via the offscreen platform plugin).
- **Known-working `ENVIRONMENT` pattern** (established across Plan 2's four tasks, do not use
  any simpler/older variant): every test executable linking `vw_gui_widgets` needs
  `set_tests_properties(<Name> PROPERTIES ENVIRONMENT
  "PATH=${_qt_bin_dir};$ENV{PATH};QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=${_qt_plugin_dir}/platforms;QT_PLUGIN_PATH=${_qt_plugin_dir}")`.
  `_qt_bin_dir` and `_qt_plugin_dir` are already defined earlier in `tests/CMakeLists.txt` —
  reuse them, don't redefine.
- File-dialog-driven actions (open/save) split into a testable method (does the actual work,
  takes a path) and a private slot (shows the dialog, then calls the testable method) — the same
  pattern `DataTabWidget::openFile`/`browseForFile` and `MainWindow::openDataFile` already use.

**Dependency map:** Task 1 (extend `Project`) blocks Task 2 (`ModelTabWidget` + `MainWindow`
wiring). Two tasks, both touch shared files (`Project.hpp/.cpp`, `MainWindow.cpp`,
`tests/CMakeLists.txt`) — run sequentially in one session, same as Plan 2.

---

## Task 1: Extend `Project` with Model State

**Files:**
- Modify: `VarioWinReborn/src/gui/Project.hpp`
- Modify: `VarioWinReborn/src/gui/Project.cpp`
- Modify: `VarioWinReborn/tests/test_project.cpp`

**Interfaces:**
- Consumes: `vw::VariogramModel` (Plan 1, `vw_types` — already a dependency of `vw_gui_widgets`
  via `Project`'s existing includes).
- Produces: `Project::setModel(const vw::VariogramModel&)`, `hasModel()`, `model()`,
  `modelChanged()` signal — consumed by Task 2's `ModelTabWidget`.

- [ ] **Step 1: Write the failing test**

Add to `VarioWinReborn/tests/test_project.cpp` (inside the existing `TestProject` class, before
the closing `};`):

```cpp
    void startsWithNoModel() {
        Project project;
        QVERIFY(!project.hasModel());
    }

    void setModelStoresItAndEmitsSignal() {
        Project project;
        QSignalSpy spy(&project, &Project::modelChanged);

        vw::VariogramModel model;
        model.setNugget(0.5);
        model.addStructure(vw::NestedStructure{vw::ModelType::Spherical, 2.0, 100.0, 100.0, 0.0});
        project.setModel(model);

        QVERIFY(project.hasModel());
        QCOMPARE(project.model()->nugget(), 0.5);
        QCOMPARE(project.model()->structures().size(), std::size_t(1));
        QCOMPARE(spy.count(), 1);
    }
```

Add `#include "vw/types/variogram_model.hpp"` to the top of `test_project.cpp` if not already
present via a transitive include.

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_project`
Expected: FAIL — `Project` has no `setModel`/`hasModel`/`model`/`modelChanged` yet.

- [ ] **Step 3: Extend the header**

Add to `VarioWinReborn/src/gui/Project.hpp`'s includes:

```cpp
#include "vw/types/variogram_model.hpp"
```

Add to the `Project` class's public section (after the `computeVariogram`/`variogram` block):

```cpp
    void setModel(const vw::VariogramModel& model);

    bool hasModel() const { return model_.has_value(); }
    const vw::VariogramModel* model() const { return model_ ? &*model_ : nullptr; }
```

Add to the `signals:` section:

```cpp
    void modelChanged();
```

Add to the `private:` section:

```cpp
    std::optional<vw::VariogramModel> model_;
```

- [ ] **Step 4: Extend the implementation**

Add to `VarioWinReborn/src/gui/Project.cpp`:

```cpp
void Project::setModel(const vw::VariogramModel& model) {
    model_ = model;
    emit modelChanged();
}
```

(Note: unlike `loadGeoEas`/`declusterCell`, setting the model does **not** clear the dataset or
experimental variogram — the model is downstream of those, not upstream. It also does not get
cleared when the dataset changes, deliberately: a user may want to keep fitting the same model
shape while trying different declustering settings. If this turns out to be the wrong call in
practice, it's a one-line change to add `model_.reset()` to `loadGeoEas`.)

- [ ] **Step 5: Build and run**

Run:
```bash
cmake --build VarioWinReborn/build --config Debug
ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R ProjectTest
```
Expected: `100% tests passed` (now 10 slots in `ProjectTest`).

- [ ] **Step 6: Commit**

```bash
git add VarioWinReborn/src/gui/Project.hpp VarioWinReborn/src/gui/Project.cpp VarioWinReborn/tests/test_project.cpp
git commit -m "feat(gui): extend Project with VariogramModel state"
```

---

## Task 2: `ModelTabWidget` and `MainWindow` Wiring

**Files:**
- Create: `VarioWinReborn/src/gui/ModelTabWidget.hpp`
- Create: `VarioWinReborn/src/gui/ModelTabWidget.cpp`
- Modify: `VarioWinReborn/src/gui/MainWindow.cpp`
- Modify: `VarioWinReborn/src/gui/CMakeLists.txt`
- Test: `VarioWinReborn/tests/test_model_tab_widget.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`
- Modify: `VarioWinReborn/tests/test_main_window.cpp`

**Interfaces:**
- Consumes: `Project` (extended in Task 1), `LineChartWidget` (Plan 2),
  `vw::io::gslib::formatVariogramModel` (Plan 1, `vw_io_gslib` — new library dependency for
  `vw_gui_widgets`).
- Produces: `ModelTabWidget`, replacing the Plan 2 disabled placeholder at tab index 2, now
  enabled.

- [ ] **Step 1: Write the failing test**

```cpp
// VarioWinReborn/tests/test_model_tab_widget.cpp
#include <QtTest>
#include <QDoubleSpinBox>
#include <QTableWidget>
#include <QTemporaryDir>
#include <fstream>
#include <sstream>

#include "LineChartWidget.hpp"
#include "ModelTabWidget.hpp"
#include "Project.hpp"

class TestModelTabWidget : public QObject {
    Q_OBJECT
private slots:
    void addingAStructureUpdatesProjectModel() {
        Project project;
        ModelTabWidget widget(&project);

        widget.findChild<QDoubleSpinBox*>("nuggetSpin")->setValue(0.3);
        widget.addStructure();

        auto* table = widget.findChild<QTableWidget*>("structureTable");
        QVERIFY(table != nullptr);
        QCOMPARE(table->rowCount(), 1);

        QVERIFY(project.hasModel());
        QCOMPARE(project.model()->nugget(), 0.3);
        QCOMPARE(project.model()->structures().size(), std::size_t(1));
    }

    void removingASelectedStructureUpdatesProjectModel() {
        Project project;
        ModelTabWidget widget(&project);
        widget.addStructure();
        widget.addStructure();

        auto* table = widget.findChild<QTableWidget*>("structureTable");
        table->selectRow(0);
        widget.removeSelectedStructure();

        QCOMPARE(table->rowCount(), 1);
        QCOMPARE(project.model()->structures().size(), std::size_t(1));
    }

    void chartShowsExperimentalAndModelSeriesWhenBothPresent() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 300.0;
        vparams.numLags = 5;
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5}};
        QVERIFY(project.computeVariogram(vparams));

        ModelTabWidget widget(&project);
        widget.addStructure();

        auto* chart = widget.findChild<LineChartWidget*>("modelChart");
        QVERIFY(chart != nullptr);
        QCOMPARE(chart->series().size(), 2); // Experimental + Model
    }

    void exportToGslibFileWritesExpectedContent() {
        Project project;
        ModelTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("nuggetSpin")->setValue(0.2);
        widget.addStructure();

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("model.par");

        const bool ok = widget.exportToGslibFile(path);
        QVERIFY(ok);

        std::ifstream in(path.toStdString());
        std::stringstream buffer;
        buffer << in.rdbuf();
        const std::string content = buffer.str();
        QVERIFY(content.find("0.2") != std::string::npos);
    }

    void exportWithoutAnyStructureFails() {
        Project project;
        ModelTabWidget widget(&project);
        QVERIFY(!widget.exportToGslibFile("unused.par"));
    }
};

QTEST_MAIN(TestModelTabWidget)
#include "test_model_tab_widget.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_model_tab_widget`
Expected: FAIL — target/header don't exist yet.

- [ ] **Step 3: Write the header**

```cpp
// VarioWinReborn/src/gui/ModelTabWidget.hpp
#pragma once

#include <QWidget>

class Project;
class QDoubleSpinBox;
class QTableWidget;
class QPushButton;
class QLabel;
class LineChartWidget;

class ModelTabWidget : public QWidget {
    Q_OBJECT

public:
    explicit ModelTabWidget(Project* project, QWidget* parent = nullptr);

public slots:
    void addStructure();
    void removeSelectedStructure();
    void rebuildModel();

    // Writes the current model to `path` in GSLIB parameter format. Returns
    // false (no file written) if there are no structures yet. Split from the
    // "Export..." button's QFileDialog so it's testable without a dialog.
    bool exportToGslibFile(const QString& path);

private slots:
    void browseAndExport();

private:
    void refreshChart();

    Project* project_;
    QDoubleSpinBox* nuggetSpin_;
    QTableWidget* structureTable_;
    QPushButton* addButton_;
    QPushButton* removeButton_;
    QPushButton* exportButton_;
    QLabel* statusLabel_;
    LineChartWidget* chart_;
};
```

- [ ] **Step 4: Write the implementation**

```cpp
// VarioWinReborn/src/gui/ModelTabWidget.cpp
#include "ModelTabWidget.hpp"
#include "LineChartWidget.hpp"
#include "Project.hpp"

#include "vw/io/gslib/variogram_export.hpp"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QTextStream>
#include <QVBoxLayout>
#include <algorithm>

namespace {

constexpr int kColumnType = 0;
constexpr int kColumnSill = 1;
constexpr int kColumnRange = 2;

vw::ModelType modelTypeForComboIndex(int index) {
    switch (index) {
        case 0: return vw::ModelType::Spherical;
        case 1: return vw::ModelType::Exponential;
        case 2: return vw::ModelType::Gaussian;
        case 3: return vw::ModelType::Power;
        default: return vw::ModelType::Spherical;
    }
}

} // namespace

ModelTabWidget::ModelTabWidget(Project* project, QWidget* parent)
    : QWidget(parent), project_(project) {
    nuggetSpin_ = new QDoubleSpinBox(this);
    nuggetSpin_->setObjectName("nuggetSpin");
    nuggetSpin_->setRange(0.0, 1e9);
    nuggetSpin_->setDecimals(4);

    structureTable_ = new QTableWidget(0, 3, this);
    structureTable_->setObjectName("structureTable");
    structureTable_->setHorizontalHeaderLabels({"Type", "Sill", "Range / Exponent"});
    structureTable_->horizontalHeader()->setStretchLastSection(true);
    structureTable_->setSelectionBehavior(QAbstractItemView::SelectRows);

    addButton_ = new QPushButton("Add Structure", this);
    removeButton_ = new QPushButton("Remove Selected", this);
    exportButton_ = new QPushButton("Export to GSLIB...", this);
    statusLabel_ = new QLabel(this);

    chart_ = new LineChartWidget(this);
    chart_->setObjectName("modelChart");

    auto* nuggetForm = new QFormLayout;
    nuggetForm->addRow("Nugget:", nuggetSpin_);

    auto* buttonRow = new QHBoxLayout;
    buttonRow->addWidget(addButton_);
    buttonRow->addWidget(removeButton_);
    buttonRow->addWidget(exportButton_);

    auto* layout = new QVBoxLayout(this);
    layout->addLayout(nuggetForm);
    layout->addWidget(structureTable_);
    layout->addLayout(buttonRow);
    layout->addWidget(statusLabel_);
    layout->addWidget(chart_);

    connect(nuggetSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            &ModelTabWidget::rebuildModel);
    connect(addButton_, &QPushButton::clicked, this, &ModelTabWidget::addStructure);
    connect(removeButton_, &QPushButton::clicked, this, &ModelTabWidget::removeSelectedStructure);
    connect(exportButton_, &QPushButton::clicked, this, &ModelTabWidget::browseAndExport);
}

void ModelTabWidget::addStructure() {
    const int row = structureTable_->rowCount();
    structureTable_->insertRow(row);

    auto* typeCombo = new QComboBox(structureTable_);
    typeCombo->addItems({"Spherical", "Exponential", "Gaussian", "Power"});
    structureTable_->setCellWidget(row, kColumnType, typeCombo);

    auto* sillSpin = new QDoubleSpinBox(structureTable_);
    sillSpin->setRange(0.0001, 1e9);
    sillSpin->setValue(1.0);
    sillSpin->setDecimals(4);
    structureTable_->setCellWidget(row, kColumnSill, sillSpin);

    auto* rangeSpin = new QDoubleSpinBox(structureTable_);
    rangeSpin->setRange(0.0001, 1e9);
    rangeSpin->setValue(100.0);
    rangeSpin->setDecimals(4);
    structureTable_->setCellWidget(row, kColumnRange, rangeSpin);

    connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &ModelTabWidget::rebuildModel);
    connect(sillSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            &ModelTabWidget::rebuildModel);
    connect(rangeSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            &ModelTabWidget::rebuildModel);

    rebuildModel();
}

void ModelTabWidget::removeSelectedStructure() {
    const int row = structureTable_->currentRow();
    if (row >= 0) {
        structureTable_->removeRow(row);
        rebuildModel();
    }
}

void ModelTabWidget::rebuildModel() {
    vw::VariogramModel model;
    model.setNugget(nuggetSpin_->value());

    for (int row = 0; row < structureTable_->rowCount(); ++row) {
        auto* typeCombo = qobject_cast<QComboBox*>(structureTable_->cellWidget(row, kColumnType));
        auto* sillSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnSill));
        auto* rangeSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRange));

        vw::NestedStructure structure;
        structure.type = modelTypeForComboIndex(typeCombo->currentIndex());
        structure.sill = sillSpin->value();
        structure.rangeMajor = rangeSpin->value();
        structure.rangeMinor = rangeSpin->value(); // isotropic only in this plan
        structure.angleDeg = 0.0;
        model.addStructure(structure);
    }

    project_->setModel(model);
    refreshChart();
}

void ModelTabWidget::refreshChart() {
    QVector<LineChartWidget::Series> series;

    double maxLag = 100.0;
    if (project_->hasVariogram() && !project_->variogram()->directions().empty()) {
        const auto& lags = project_->variogram()->directions()[0].lags;
        LineChartWidget::Series expSeries;
        expSeries.name = "Experimental";
        expSeries.color = Qt::red;
        for (const auto& lag : lags) {
            expSeries.points.push_back(QPointF(lag.meanDistance, lag.variogramValue));
            maxLag = std::max(maxLag, lag.meanDistance);
        }
        series.push_back(expSeries);
    }

    if (project_->hasModel()) {
        LineChartWidget::Series modelSeries;
        modelSeries.name = "Model";
        modelSeries.color = Qt::blue;
        constexpr int kSamples = 50;
        for (int i = 0; i <= kSamples; ++i) {
            const double h = maxLag * static_cast<double>(i) / kSamples;
            modelSeries.points.push_back(QPointF(h, project_->model()->evaluate(h)));
        }
        series.push_back(modelSeries);
    }

    chart_->setSeries(series);
}

bool ModelTabWidget::exportToGslibFile(const QString& path) {
    if (!project_->hasModel() || project_->model()->structures().empty()) {
        statusLabel_->setText("Nothing to export: add at least one structure first.");
        return false;
    }

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        statusLabel_->setText("Failed to open file for writing: " + path);
        return false;
    }

    const std::string text = vw::io::gslib::formatVariogramModel(*project_->model());
    QTextStream out(&file);
    out << QString::fromStdString(text);

    statusLabel_->setText("Exported to " + path);
    return true;
}

void ModelTabWidget::browseAndExport() {
    const QString path = QFileDialog::getSaveFileName(this, "Export GSLIB Parameters");
    if (!path.isEmpty()) {
        exportToGslibFile(path);
    }
}
```

- [ ] **Step 5: Wire `ModelTabWidget` into `MainWindow`**

In `VarioWinReborn/src/gui/MainWindow.cpp`, add `#include "ModelTabWidget.hpp"` and replace:

```cpp
    auto* modelPlaceholder = new QLabel("Model fitting — coming in a later plan.", tabs_);
    tabs_->addTab(modelPlaceholder, "Model");
    tabs_->setTabEnabled(2, false);
```

with:

```cpp
    modelTab_ = new ModelTabWidget(project_, tabs_);
    tabs_->addTab(modelTab_, "Model");
```

Add `ModelTabWidget* modelTab_;` to `MainWindow.hpp`'s private section (next to `variogramTab_`),
and forward-declare `class ModelTabWidget;` near the other forward declarations.

- [ ] **Step 6: Wire up CMake**

Edit `VarioWinReborn/src/gui/CMakeLists.txt`: add `ModelTabWidget.cpp` to `vw_gui_widgets`'s
sources, and add `vw_io_gslib` to its `target_link_libraries`.

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_model_tab_widget test_model_tab_widget.cpp)
target_link_libraries(test_model_tab_widget PRIVATE vw_gui_widgets Qt6::Test)
add_test(NAME ModelTabWidgetTest COMMAND test_model_tab_widget
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

if(WIN32)
    set_tests_properties(ModelTabWidgetTest PROPERTIES
        ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH};QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=${_qt_plugin_dir}/platforms;QT_PLUGIN_PATH=${_qt_plugin_dir}")
endif()
```

- [ ] **Step 7: Update `test_main_window.cpp`**

In `hasFourTabsWithCorrectEnabledState`, change `QVERIFY(!tabs->isTabEnabled(2));` to
`QVERIFY(tabs->isTabEnabled(2));` (Model tab is now enabled) and update the comment/assertion
count if the test counts enabled tabs explicitly. Tab index 3 (Grid Display) remains disabled —
don't touch that assertion.

- [ ] **Step 8: Build, run, and manually verify**

Run:
```bash
cmake --build VarioWinReborn/build --config Debug
ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure
```
Expected: full suite green, `100% tests passed, 0 tests failed out of 16` (Plan 1's 10 + Plan 2's
5 + Plan 3's 1 new executable, `ModelTabWidgetTest` — `ProjectTest` gains 2 new slots but stays
one executable, since Task 1 extended an existing test file rather than adding a new one).

Then launch `VarioWinReborn.exe`, load `GOSSAN.DAT`, compute a variogram in Tab 2, switch to Tab
3, add a structure, drag the sill/range values, confirm the model curve updates live against the
experimental points, and export to a `.par` file — confirm it opens as readable text matching
the GSLIB block format. Note the result in the task report; this manual step can't be automated.

- [ ] **Step 9: Commit**

```bash
git add VarioWinReborn/src/gui VarioWinReborn/tests
git commit -m "feat(gui): add Tab 3 manual model fitting with live overlay and GSLIB export"
```

---

## Self-Review Notes

**Spec coverage:** manual fitting (spec: "add/remove nested structures... drag sill/range... with
live overlay") — covered via the table + chart. GSLIB export (spec: Tab 3 export) — covered.
Auto-fit and anisotropy are explicitly out of scope per the plan header, matching the design
spec's own phasing note that auto-fit is a separate concern from manual fitting.

**Placeholder scan:** none. The Power model's "Range / Exponent" column label is a deliberate,
stated choice (not a stub) — same field reused for a different physical meaning per model type,
matching how `NestedStructure::rangeMajor` already works in Plan 1.

**Type consistency:** `Project::setModel`/`model`/`hasModel` (Task 1) used identically by Task 2.
`vw::io::gslib::formatVariogramModel` signature matches its Plan 1 definition exactly (verified
against `VarioWinReborn/src/io/gslib/include/vw/io/gslib/variogram_export.hpp`).

---

**Plan complete and saved to `docs/superpowers/plans/2026-07-22-variowin-reborn-model-tab.md`.**