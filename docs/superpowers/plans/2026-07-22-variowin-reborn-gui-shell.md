# VarioWin Reborn — GUI Shell + Data/Variogram Tabs (Plan 2 of N) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Turn the six headless libraries from Plan 1 (Foundation) into an actual running
desktop app: a `QMainWindow` with an office-style toolbar and a tabbed interface, with Tab 1
(Data: load, decluster) and Tab 2 (Variogram: compute, plot) fully functional end-to-end.

**Architecture:** New `src/gui` layer (Qt6 Widgets) on top of the existing `src/core`/`src/io`
libraries — no changes to those libraries. A `Project` class (`QObject`) is the shared document:
it owns the loaded `Dataset`, the last declustering result, and the last computed
`ExperimentalVariogram`, and emits Qt signals when any of those change so tab widgets can react.
Plotting is hand-rolled with `QPainter` in a small reusable `LineChartWidget` — the installed Qt
6.8.3 has no Qt Charts module (confirmed: no `chart` entries under
`C:\Qt\6.8.3\msvc2022_64\lib\cmake` or `include`), so adding it would mean a new,
unconfirmed-available dependency; a ~150-line custom widget avoids that for the simple
line/point plots these two tabs need.

**Tech Stack:** C++20, Qt6 Widgets (new dependency for this plan — Plan 1 only used Core+Test),
CMake, Qt6::Test with the `offscreen` QPA platform plugin for headless widget testing (confirmed
present: `qoffscreend.dll` under `C:\Qt\6.8.3\msvc2022_64\plugins\platforms`).

**Explicitly out of scope for this plan** (deferred to later plans, per the design spec):
Tab 3 (Model — needs manual-fit dragging UI and, later, auto-fit), Tab 4 (Grid Display —
needs grid rasterization + pixel-map rendering), polygonal declustering UI, any file export
UI (GSLIB/JPG/PNG/GRD — the underlying export libraries exist from Plan 1, but no GUI button
calls them yet), and packaging/deployment. Tab 3 and Tab 4 appear in the tab widget as disabled
placeholders so the shell's shape is visible, but are not implemented here.

## Global Constraints

- C++20, Qt6 (now including the `Widgets` component alongside `Core`/`Test`).
- No new third-party dependency beyond Qt6 itself (no Qt Charts, no third-party plotting lib) —
  see the plotting note above.
- GUI widget tests run headless via `QT_QPA_PLATFORM=offscreen`; a widget test must not require
  an interactive desktop session to pass in CI.
- Reuses the `_qt_bin_dir` / DLL-`PATH` fix from Plan 1's `tests/CMakeLists.txt` for every new
  Qt-linked test executable — same pattern, don't reinvent it.
- Windows-first (matches Plan 1); portable packaging remains a later-plan concern.

**Dependency map:** Task 1 (app scaffolding) is sequential and blocks the rest. Task 2 (`Project`
model) depends only on Task 1 plus the existing Plan 1 libraries — no dependency on Task 3/4.
Task 3 (Tab 1: Data) depends on Task 2. Task 4 (Tab 2: Variogram, plus final `MainWindow`
assembly) depends on Task 2 and Task 3 (it assembles both tabs into the window). Tasks 2 and 3
are **not** parallel-safe with each other in this plan despite the dependency map allowing it in
principle — both would touch `src/gui/CMakeLists.txt`'s target sources list the same way Plan 1's
tasks touched shared CMake files; given this plan is only 4 tasks, run them sequentially in one
session rather than paying worktree-isolation overhead for a two-way parallel wave.

---

## Task 1: GUI App Scaffolding

**Files:**
- Create: `VarioWinReborn/src/gui/CMakeLists.txt`
- Modify: `VarioWinReborn/CMakeLists.txt`
- Create: `VarioWinReborn/src/gui/MainWindow.hpp`
- Create: `VarioWinReborn/src/gui/MainWindow.cpp`
- Create: `VarioWinReborn/src/gui/main.cpp`
- Test: `VarioWinReborn/tests/test_main_window.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Produces: a `VarioWinReborn.exe` GUI application target, and a `MainWindow` class
  (`QMainWindow` subclass) with a fixed window title `"VarioWin Reborn"` and an empty
  `QTabWidget` as its central widget (`objectName` `"mainTabWidget"`, retrievable via
  `findChild<QTabWidget*>("mainTabWidget")` for later tasks/tests to attach tabs to without
  needing a new public getter per tab).

- [ ] **Step 1: Write the failing test**

```cpp
// VarioWinReborn/tests/test_main_window.cpp
#include <QtTest>
#include <QTabWidget>
#include "MainWindow.hpp"

class TestMainWindow : public QObject {
    Q_OBJECT
private slots:
    void hasExpectedTitle() {
        MainWindow window;
        QCOMPARE(window.windowTitle(), QString("VarioWin Reborn"));
    }

    void hasCentralTabWidget() {
        MainWindow window;
        auto* tabs = window.findChild<QTabWidget*>("mainTabWidget");
        QVERIFY(tabs != nullptr);
        QCOMPARE(window.centralWidget(), static_cast<QWidget*>(tabs));
    }
};

QTEST_MAIN(TestMainWindow)
#include "test_main_window.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_main_window`
Expected: FAIL — target/header don't exist yet.

- [ ] **Step 3: Write the header**

```cpp
// VarioWinReborn/src/gui/MainWindow.hpp
#pragma once

#include <QMainWindow>

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
};
```

- [ ] **Step 4: Write the implementation**

```cpp
// VarioWinReborn/src/gui/MainWindow.cpp
#include "MainWindow.hpp"

#include <QTabWidget>

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle("VarioWin Reborn");

    auto* tabs = new QTabWidget(this);
    tabs->setObjectName("mainTabWidget");
    setCentralWidget(tabs);

    resize(1000, 700);
}
```

- [ ] **Step 5: Write the application entry point**

```cpp
// VarioWinReborn/src/gui/main.cpp
#include <QApplication>

#include "MainWindow.hpp"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    MainWindow window;
    window.show();
    return app.exec();
}
```

- [ ] **Step 6: Wire up CMake**

```cmake
# VarioWinReborn/src/gui/CMakeLists.txt
add_library(vw_gui_widgets STATIC
    MainWindow.cpp
)
target_include_directories(vw_gui_widgets PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(vw_gui_widgets PUBLIC Qt6::Widgets)

add_executable(VarioWinReborn WIN32
    main.cpp
)
target_link_libraries(VarioWinReborn PRIVATE vw_gui_widgets Qt6::Widgets)
```

Edit `VarioWinReborn/CMakeLists.txt`:
1. Change `find_package(Qt6 REQUIRED COMPONENTS Core Test)` to
   `find_package(Qt6 REQUIRED COMPONENTS Core Widgets Test)`.
2. Add `add_subdirectory(src/gui)` after the existing `add_subdirectory(src/io)` line.

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_main_window test_main_window.cpp)
target_link_libraries(test_main_window PRIVATE vw_gui_widgets Qt6::Test)
add_test(NAME MainWindowTest COMMAND test_main_window)

if(WIN32)
    set_tests_properties(MainWindowTest PROPERTIES
        ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH};QT_QPA_PLATFORM=offscreen")
endif()
```

- [ ] **Step 7: Build and run**

Run:
```bash
cmake -S VarioWinReborn -B VarioWinReborn/build -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64 -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build VarioWinReborn/build --config Debug
ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R MainWindowTest
```
Expected: `100% tests passed, 0 tests failed out of 1`. If the test hangs or opens a visible
window instead of running headless, confirm the `QT_QPA_PLATFORM=offscreen` environment
variable actually reached the test process (print `qgetenv("QT_QPA_PLATFORM")` temporarily if
needed to debug) — this exact `ENVIRONMENT` string pattern (semicolon-joined `PATH=...;QT_QPA_PLATFORM=...`
in one quoted CMake property value) is new territory beyond Plan 1's single-`PATH` version, so
verify it actually works rather than assuming it does.

- [ ] **Step 8: Commit**

```bash
git add VarioWinReborn/src/gui VarioWinReborn/CMakeLists.txt VarioWinReborn/tests
git commit -m "feat(gui): add MainWindow shell and app entry point"
```

---

## Task 2: `Project` — Shared Document Model

**Files:**
- Create: `VarioWinReborn/src/gui/Project.hpp`
- Create: `VarioWinReborn/src/gui/Project.cpp`
- Modify: `VarioWinReborn/src/gui/CMakeLists.txt`
- Test: `VarioWinReborn/tests/test_project.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `vw::Dataset`/`vw::DataPoint`, `vw::ExperimentalVariogram` (Plan 1, `vw_types`);
  `vw::io::readGeoEas`, `vw::io::GeoEasTable` (Plan 1, `vw_io_legacy`);
  `vw::geometry::declusterCell`, `CellDeclusterParams`, `CellDeclusterResult` (Plan 1,
  `vw_geometry`); `vw::variogram::computeExperimentalVariogram`, `ComputeParams` (Plan 1,
  `vw_variogram`).
- Produces: `Project` (a `QObject`), consumed by Task 3 (Tab 1) and Task 4 (Tab 2). Single-variable
  only in this plan (loading picks one X column, one Y column, one value column — matches the
  scope of the tabs being built; multivariable/cross-variogram support is out of scope until the
  auto-fit plan).

- [ ] **Step 1: Write the failing test**

```cpp
// VarioWinReborn/tests/test_project.cpp
#include <QtTest>
#include <QSignalSpy>

#include "Project.hpp"
#include "vw/geometry/cell_declustering.hpp"
#include "vw/variogram/experimental_variogram.hpp"

class TestProject : public QObject {
    Q_OBJECT
private slots:
    void startsEmpty() {
        Project project;
        QVERIFY(!project.hasDataset());
        QVERIFY(!project.hasDeclusterResult());
        QVERIFY(!project.hasVariogram());
    }

    void loadGeoEasPopulatesDatasetAndEmitsSignal() {
        Project project;
        QSignalSpy spy(&project, &Project::datasetChanged);

        // GOSSAN.DAT columns: 0=sample,1=easting,2=northing,3=elevation,4=length,5=gold,6=silver
        const bool ok = project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5);

        QVERIFY(ok);
        QVERIFY(project.hasDataset());
        QCOMPARE(project.dataset()->pointCount(), std::size_t(546));
        QCOMPARE(spy.count(), 1);
    }

    void loadGeoEasFailsGracefullyOnBadPath() {
        Project project;
        QString error;
        const bool ok = project.loadGeoEas("fixtures/DOES_NOT_EXIST.DAT", 0, 1, 2, &error);

        QVERIFY(!ok);
        QVERIFY(!project.hasDataset());
        QVERIFY(!error.isEmpty());
    }

    void declusterRequiresDatasetFirst() {
        Project project;
        vw::geometry::CellDeclusterParams params;
        QVERIFY(!project.declusterCell(params));
        QVERIFY(!project.hasDeclusterResult());
    }

    void declusterCellPopulatesResultAndEmitsSignal() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        QSignalSpy spy(&project, &Project::declusterChanged);
        vw::geometry::CellDeclusterParams params;
        params.numCellSizes = 3;
        params.minCellSize = 50.0;
        params.maxCellSize = 500.0;
        params.numOffsets = 2;

        const bool ok = project.declusterCell(params);

        QVERIFY(ok);
        QVERIFY(project.hasDeclusterResult());
        QCOMPARE(project.declusterResult()->weights.size(), std::size_t(546));
        QCOMPARE(spy.count(), 1);
    }

    void computeVariogramRequiresDatasetFirst() {
        Project project;
        vw::variogram::ComputeParams params;
        QVERIFY(!project.computeVariogram(params));
        QVERIFY(!project.hasVariogram());
    }

    void computeVariogramPopulatesResultAndEmitsSignal() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        QSignalSpy spy(&project, &Project::variogramChanged);
        vw::variogram::ComputeParams params;
        params.lagSpacing = 300.0;
        params.numLags = 5;
        params.directions = {vw::variogram::DirectionalParams{0.0, 22.5}};

        const bool ok = project.computeVariogram(params);

        QVERIFY(ok);
        QVERIFY(project.hasVariogram());
        QCOMPARE(project.variogram()->directions().size(), std::size_t(1));
        QCOMPARE(spy.count(), 1);
    }

    void loadingNewDatasetInvalidatesDownstreamResults() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 300.0;
        vparams.numLags = 5;
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5}};
        QVERIFY(project.computeVariogram(vparams));
        QVERIFY(project.hasVariogram());

        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 6)); // reload, different value column
        QVERIFY(!project.hasVariogram()); // stale result must be cleared
    }
};

QTEST_MAIN(TestProject)
#include "test_project.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_project`
Expected: FAIL — target/header don't exist yet.

- [ ] **Step 3: Write the header**

```cpp
// VarioWinReborn/src/gui/Project.hpp
#pragma once

#include <QObject>
#include <QString>
#include <optional>

#include "vw/geometry/cell_declustering.hpp"
#include "vw/types/dataset.hpp"
#include "vw/types/experimental_variogram.hpp"
#include "vw/variogram/experimental_variogram.hpp"

class Project : public QObject {
    Q_OBJECT

public:
    explicit Project(QObject* parent = nullptr);

    // xColumn/yColumn/valueColumn are 0-based indices into the loaded file's
    // variable list. Returns false (and fills errorMessage if non-null) on
    // failure; on success, replaces any existing dataset and clears any
    // decluster/variogram results computed from the previous one.
    bool loadGeoEas(const QString& path, int xColumn, int yColumn, int valueColumn,
                     QString* errorMessage = nullptr);

    bool hasDataset() const { return dataset_.has_value(); }
    const vw::Dataset* dataset() const { return dataset_ ? &*dataset_ : nullptr; }

    // Returns false without effect if hasDataset() is false. On success,
    // applies the resulting weights back onto the dataset (per the spec's
    // data-flow: declustering weights become part of the Dataset) and clears
    // any variogram computed from the previous weighting.
    bool declusterCell(const vw::geometry::CellDeclusterParams& params);

    bool hasDeclusterResult() const { return declusterResult_.has_value(); }
    const vw::geometry::CellDeclusterResult* declusterResult() const {
        return declusterResult_ ? &*declusterResult_ : nullptr;
    }

    // Returns false without effect if hasDataset() is false.
    bool computeVariogram(const vw::variogram::ComputeParams& params);

    bool hasVariogram() const { return variogram_.has_value(); }
    const vw::ExperimentalVariogram* variogram() const {
        return variogram_ ? &*variogram_ : nullptr;
    }

signals:
    void datasetChanged();
    void declusterChanged();
    void variogramChanged();

private:
    std::optional<vw::Dataset> dataset_;
    std::optional<vw::geometry::CellDeclusterResult> declusterResult_;
    std::optional<vw::ExperimentalVariogram> variogram_;
};
```

- [ ] **Step 4: Write the implementation**

```cpp
// VarioWinReborn/src/gui/Project.cpp
#include "Project.hpp"

#include "vw/io/legacy/geoeas_reader.hpp"

Project::Project(QObject* parent) : QObject(parent) {}

bool Project::loadGeoEas(const QString& path, int xColumn, int yColumn, int valueColumn,
                          QString* errorMessage) {
    vw::io::GeoEasTable table;
    try {
        table = vw::io::readGeoEas(path.toStdString());
    } catch (const std::exception& e) {
        if (errorMessage) {
            *errorMessage = QString::fromStdString(e.what());
        }
        return false;
    }

    std::vector<vw::DataPoint> points;
    points.reserve(table.rows.size());
    for (const auto& row : table.rows) {
        points.push_back(vw::DataPoint{
            row[static_cast<std::size_t>(xColumn)],
            row[static_cast<std::size_t>(yColumn)],
            {row[static_cast<std::size_t>(valueColumn)]},
            1.0});
    }

    dataset_ = vw::Dataset({table.variableNames[static_cast<std::size_t>(valueColumn)]}, points);
    declusterResult_.reset();
    variogram_.reset();

    emit datasetChanged();
    emit declusterChanged();
    emit variogramChanged();
    return true;
}

bool Project::declusterCell(const vw::geometry::CellDeclusterParams& params) {
    if (!dataset_) {
        return false;
    }

    auto result = vw::geometry::declusterCell(*dataset_, 0, params);
    dataset_->setWeights(result.weights);
    declusterResult_ = std::move(result);
    variogram_.reset();

    emit datasetChanged();
    emit declusterChanged();
    emit variogramChanged();
    return true;
}

bool Project::computeVariogram(const vw::variogram::ComputeParams& params) {
    if (!dataset_) {
        return false;
    }

    variogram_ = vw::variogram::computeExperimentalVariogram(*dataset_, 0, params);
    emit variogramChanged();
    return true;
}
```

- [ ] **Step 5: Wire up CMake**

Edit `VarioWinReborn/src/gui/CMakeLists.txt`:

```cmake
add_library(vw_gui_widgets STATIC
    MainWindow.cpp
    Project.cpp
)
target_include_directories(vw_gui_widgets PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(vw_gui_widgets PUBLIC
    Qt6::Widgets
    vw_types
    vw_io_legacy
    vw_geometry
    vw_variogram
)
```

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_project test_project.cpp)
target_link_libraries(test_project PRIVATE vw_gui_widgets Qt6::Test)
add_test(NAME ProjectTest COMMAND test_project
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

if(WIN32)
    set_tests_properties(ProjectTest PROPERTIES
        ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH};QT_QPA_PLATFORM=offscreen")
endif()
```

- [ ] **Step 6: Build and run**

Run:
```bash
cmake --build VarioWinReborn/build --config Debug
ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R ProjectTest
```
Expected: `100% tests passed, 0 tests failed out of 1` (7 QtTest slots inside it).

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/gui VarioWinReborn/tests
git commit -m "feat(gui): add Project shared document model"
```

---

## Task 3: Tab 1 — Data Widget

**Files:**
- Modify: `VarioWinReborn/src/gui/Project.hpp`
- Modify: `VarioWinReborn/src/gui/Project.cpp`
- Create: `VarioWinReborn/src/gui/DataTabWidget.hpp`
- Create: `VarioWinReborn/src/gui/DataTabWidget.cpp`
- Modify: `VarioWinReborn/src/gui/CMakeLists.txt`
- Test: `VarioWinReborn/tests/test_data_tab_widget.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `Project` (Task 2) — extended with one new free function,
  `peekGeoEasVariableNames(const QString&, QString*)`, added to `Project.hpp`/`.cpp` in this
  task (it needs no `Project` instance state, but lives alongside `Project` since it wraps the
  same `vw::io::readGeoEas` call).
- Produces: `DataTabWidget`, a `QWidget` consumed by Task 4 (assembled into `MainWindow`'s
  tab widget). Its file-picker logic is split into `openFile(path)` (testable, no dialog) and a
  private "Browse..." button slot that shows `QFileDialog` then calls `openFile` — this is the
  same testable-shell pattern `Project` already uses for GUI-vs-logic separation.

- [ ] **Step 1: Add and test `peekGeoEasVariableNames`**

Add to `VarioWinReborn/src/gui/Project.hpp` (outside the `Project` class, same file):

```cpp
// Reads just the title/variable-name header of a GeoEAS file, without loading
// data rows — used to populate column pickers before a full load. Returns an
// empty list (and fills errorMessage if non-null) on failure.
QStringList peekGeoEasVariableNames(const QString& path, QString* errorMessage = nullptr);
```

Add to `VarioWinReborn/src/gui/Project.cpp`:

```cpp
QStringList peekGeoEasVariableNames(const QString& path, QString* errorMessage) {
    try {
        auto table = vw::io::readGeoEas(path.toStdString());
        QStringList names;
        names.reserve(static_cast<int>(table.variableNames.size()));
        for (const auto& name : table.variableNames) {
            names.push_back(QString::fromStdString(name));
        }
        return names;
    } catch (const std::exception& e) {
        if (errorMessage) {
            *errorMessage = QString::fromStdString(e.what());
        }
        return {};
    }
}
```

Add this test to `VarioWinReborn/tests/test_project.cpp` (extends Task 2's test file):

```cpp
    void peekReturnsVariableNamesWithoutLoadingData() {
        auto names = peekGeoEasVariableNames("fixtures/GOSSAN.DAT");
        QCOMPARE(names.size(), 7);
        QCOMPARE(names[0], QString("sample"));
    }
```

(Add the `#include <QStringList>` near the top of `Project.hpp` if not already pulled in
transitively.) Rebuild and run `ProjectTest` — expect `100% tests passed`, now 8 slots.

- [ ] **Step 2: Write the failing test for `DataTabWidget`**

```cpp
// VarioWinReborn/tests/test_data_tab_widget.cpp
#include <QtTest>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QSpinBox>
#include <QTableView>

#include "DataTabWidget.hpp"
#include "Project.hpp"

class TestDataTabWidget : public QObject {
    Q_OBJECT
private slots:
    void openFilePopulatesColumnCombos() {
        Project project;
        DataTabWidget widget(&project);

        widget.openFile("fixtures/GOSSAN.DAT");

        auto* xCombo = widget.findChild<QComboBox*>("xColumnCombo");
        QVERIFY(xCombo != nullptr);
        QCOMPARE(xCombo->count(), 7);
        QCOMPARE(xCombo->itemText(1), QString("easting   metres"));
    }

    void confirmLoadPopulatesTableAndProject() {
        Project project;
        DataTabWidget widget(&project);

        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        QVERIFY(project.hasDataset());
        QCOMPARE(project.dataset()->pointCount(), std::size_t(546));

        auto* table = widget.findChild<QTableView*>("dataTableView");
        QVERIFY(table != nullptr);
        QVERIFY(table->model() != nullptr);
        QCOMPARE(table->model()->rowCount(), 546);
        QCOMPARE(table->model()->columnCount(), 4); // x, y, value, weight
    }

    void runDeclusteringUpdatesProjectAndStatsLabel() {
        Project project;
        DataTabWidget widget(&project);
        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        widget.findChild<QSpinBox*>("numCellSizesSpin")->setValue(3);
        widget.findChild<QDoubleSpinBox*>("minCellSizeSpin")->setValue(50.0);
        widget.findChild<QDoubleSpinBox*>("maxCellSizeSpin")->setValue(500.0);
        widget.findChild<QSpinBox*>("numOffsetsSpin")->setValue(2);
        widget.runDeclustering();

        QVERIFY(project.hasDeclusterResult());
        auto* statsLabel = widget.findChild<QLabel*>("declusterStatsLabel");
        QVERIFY(statsLabel != nullptr);
        QVERIFY(!statsLabel->text().isEmpty());
    }
};

QTEST_MAIN(TestDataTabWidget)
#include "test_data_tab_widget.moc"
```

- [ ] **Step 3: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_data_tab_widget`
Expected: FAIL — target/header don't exist yet.

- [ ] **Step 4: Write the header**

```cpp
// VarioWinReborn/src/gui/DataTabWidget.hpp
#pragma once

#include <QWidget>

class Project;
class QComboBox;
class QLabel;
class QPushButton;
class QTableView;
class QSpinBox;
class QDoubleSpinBox;

class DataTabWidget : public QWidget {
    Q_OBJECT

public:
    explicit DataTabWidget(Project* project, QWidget* parent = nullptr);

public slots:
    // Loads a file's variable names into the column pickers. Split out from
    // the "Browse..." button's QFileDialog so it's testable without an
    // interactive dialog.
    void openFile(const QString& path);
    void confirmLoad();
    void runDeclustering();

private slots:
    void browseForFile();

private:
    void refreshTable();

    Project* project_;
    QString pendingFilePath_;

    QPushButton* browseButton_;
    QLabel* statusLabel_;
    QComboBox* xColumnCombo_;
    QComboBox* yColumnCombo_;
    QComboBox* valueColumnCombo_;
    QPushButton* confirmButton_;
    QTableView* tableView_;

    QSpinBox* numCellSizesSpin_;
    QDoubleSpinBox* minCellSizeSpin_;
    QDoubleSpinBox* maxCellSizeSpin_;
    QSpinBox* numOffsetsSpin_;
    QPushButton* declusterButton_;
    QLabel* declusterStatsLabel_;
};
```

- [ ] **Step 5: Write the implementation**

```cpp
// VarioWinReborn/src/gui/DataTabWidget.cpp
#include "DataTabWidget.hpp"
#include "Project.hpp"

#include <QAbstractTableModel>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTableView>
#include <QVBoxLayout>
#include <numeric>

namespace {

class DatasetTableModel : public QAbstractTableModel {
    Q_OBJECT

public:
    explicit DatasetTableModel(QObject* parent = nullptr) : QAbstractTableModel(parent) {}

    void setDataset(const vw::Dataset* dataset) {
        beginResetModel();
        dataset_ = dataset;
        endResetModel();
    }

    int rowCount(const QModelIndex& = {}) const override {
        return dataset_ ? static_cast<int>(dataset_->pointCount()) : 0;
    }

    int columnCount(const QModelIndex& = {}) const override { return 4; }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
            return {};
        }
        static const QStringList headers = {"X", "Y", "Value", "Weight"};
        return headers.value(section);
    }

    QVariant data(const QModelIndex& index, int role) const override {
        if (!dataset_ || role != Qt::DisplayRole) {
            return {};
        }
        const auto& p = dataset_->points()[static_cast<std::size_t>(index.row())];
        switch (index.column()) {
            case 0: return p.x;
            case 1: return p.y;
            case 2: return p.values.empty() ? QVariant() : QVariant(p.values[0]);
            case 3: return p.weight;
            default: return {};
        }
    }

private:
    const vw::Dataset* dataset_ = nullptr;
};

} // namespace

DataTabWidget::DataTabWidget(Project* project, QWidget* parent)
    : QWidget(parent), project_(project) {
    browseButton_ = new QPushButton("Browse...", this);
    statusLabel_ = new QLabel("No file loaded.", this);

    xColumnCombo_ = new QComboBox(this);
    xColumnCombo_->setObjectName("xColumnCombo");
    yColumnCombo_ = new QComboBox(this);
    yColumnCombo_->setObjectName("yColumnCombo");
    valueColumnCombo_ = new QComboBox(this);
    valueColumnCombo_->setObjectName("valueColumnCombo");

    confirmButton_ = new QPushButton("Load", this);
    confirmButton_->setEnabled(false);

    tableView_ = new QTableView(this);
    tableView_->setObjectName("dataTableView");
    tableView_->setModel(new DatasetTableModel(tableView_));

    numCellSizesSpin_ = new QSpinBox(this);
    numCellSizesSpin_->setObjectName("numCellSizesSpin");
    numCellSizesSpin_->setRange(1, 100);
    numCellSizesSpin_->setValue(10);

    minCellSizeSpin_ = new QDoubleSpinBox(this);
    minCellSizeSpin_->setObjectName("minCellSizeSpin");
    minCellSizeSpin_->setRange(0.01, 1e9);
    minCellSizeSpin_->setValue(1.0);

    maxCellSizeSpin_ = new QDoubleSpinBox(this);
    maxCellSizeSpin_->setObjectName("maxCellSizeSpin");
    maxCellSizeSpin_->setRange(0.01, 1e9);
    maxCellSizeSpin_->setValue(10.0);

    numOffsetsSpin_ = new QSpinBox(this);
    numOffsetsSpin_->setObjectName("numOffsetsSpin");
    numOffsetsSpin_->setRange(1, 20);
    numOffsetsSpin_->setValue(4);

    declusterButton_ = new QPushButton("Decluster", this);
    declusterStatsLabel_ = new QLabel(this);
    declusterStatsLabel_->setObjectName("declusterStatsLabel");

    auto* columnForm = new QFormLayout;
    columnForm->addRow("X column:", xColumnCombo_);
    columnForm->addRow("Y column:", yColumnCombo_);
    columnForm->addRow("Value column:", valueColumnCombo_);

    auto* declusterForm = new QFormLayout;
    declusterForm->addRow("Number of cell sizes:", numCellSizesSpin_);
    declusterForm->addRow("Min cell size:", minCellSizeSpin_);
    declusterForm->addRow("Max cell size:", maxCellSizeSpin_);
    declusterForm->addRow("Origin offsets:", numOffsetsSpin_);

    auto* declusterGroup = new QGroupBox("Cell Declustering", this);
    auto* declusterLayout = new QVBoxLayout(declusterGroup);
    declusterLayout->addLayout(declusterForm);
    declusterLayout->addWidget(declusterButton_);
    declusterLayout->addWidget(declusterStatsLabel_);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(browseButton_);
    layout->addWidget(statusLabel_);
    layout->addLayout(columnForm);
    layout->addWidget(confirmButton_);
    layout->addWidget(tableView_);
    layout->addWidget(declusterGroup);

    connect(browseButton_, &QPushButton::clicked, this, &DataTabWidget::browseForFile);
    connect(confirmButton_, &QPushButton::clicked, this, &DataTabWidget::confirmLoad);
    connect(declusterButton_, &QPushButton::clicked, this, &DataTabWidget::runDeclustering);
}

void DataTabWidget::browseForFile() {
    const QString path = QFileDialog::getOpenFileName(this, "Open Data File");
    if (!path.isEmpty()) {
        openFile(path);
    }
}

void DataTabWidget::openFile(const QString& path) {
    QString error;
    const QStringList names = peekGeoEasVariableNames(path, &error);
    if (names.isEmpty()) {
        statusLabel_->setText("Failed to read file: " + error);
        confirmButton_->setEnabled(false);
        return;
    }

    pendingFilePath_ = path;
    xColumnCombo_->clear();
    yColumnCombo_->clear();
    valueColumnCombo_->clear();
    xColumnCombo_->addItems(names);
    yColumnCombo_->addItems(names);
    valueColumnCombo_->addItems(names);

    statusLabel_->setText("Ready to load: " + path);
    confirmButton_->setEnabled(true);
}

void DataTabWidget::confirmLoad() {
    QString error;
    const bool ok = project_->loadGeoEas(pendingFilePath_, xColumnCombo_->currentIndex(),
                                          yColumnCombo_->currentIndex(),
                                          valueColumnCombo_->currentIndex(), &error);
    if (!ok) {
        statusLabel_->setText("Load failed: " + error);
        return;
    }

    statusLabel_->setText("Loaded " + QString::number(project_->dataset()->pointCount()) +
                           " points from " + pendingFilePath_);
    refreshTable();
}

void DataTabWidget::runDeclustering() {
    vw::geometry::CellDeclusterParams params;
    params.numCellSizes = numCellSizesSpin_->value();
    params.minCellSize = minCellSizeSpin_->value();
    params.maxCellSize = maxCellSizeSpin_->value();
    params.numOffsets = numOffsetsSpin_->value();

    if (!project_->declusterCell(params)) {
        declusterStatsLabel_->setText("Decluster failed: no data loaded.");
        return;
    }

    const auto* result = project_->declusterResult();
    const auto& points = project_->dataset()->points();
    double naiveSum = 0.0;
    for (const auto& p : points) {
        naiveSum += p.values[0];
    }
    const double naiveMean = points.empty() ? 0.0 : naiveSum / static_cast<double>(points.size());

    declusterStatsLabel_->setText(
        QString("Naive mean: %1  Declustered mean: %2  (cell size %3)")
            .arg(naiveMean)
            .arg(result->declusteredMean)
            .arg(result->bestCellSize));

    refreshTable();
}

void DataTabWidget::refreshTable() {
    auto* model = qobject_cast<DatasetTableModel*>(tableView_->model());
    model->setDataset(project_->dataset());
}

#include "DataTabWidget.moc"
```

- [ ] **Step 6: Wire up CMake**

Edit `VarioWinReborn/src/gui/CMakeLists.txt`, add to the `add_library` sources:

```cmake
add_library(vw_gui_widgets STATIC
    MainWindow.cpp
    Project.cpp
    DataTabWidget.cpp
)
```

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_data_tab_widget test_data_tab_widget.cpp)
target_link_libraries(test_data_tab_widget PRIVATE vw_gui_widgets Qt6::Test)
add_test(NAME DataTabWidgetTest COMMAND test_data_tab_widget
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

if(WIN32)
    set_tests_properties(DataTabWidgetTest PROPERTIES
        ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH};QT_QPA_PLATFORM=offscreen")
endif()
```

- [ ] **Step 7: Build and run**

Run:
```bash
cmake --build VarioWinReborn/build --config Debug
ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R "ProjectTest|DataTabWidgetTest"
```
Expected: both green, `100% tests passed`.

- [ ] **Step 8: Commit**

```bash
git add VarioWinReborn/src/gui VarioWinReborn/tests
git commit -m "feat(gui): add Tab 1 Data widget with load and cell declustering"
```

---

## Task 4: `LineChartWidget`, Tab 2 — Variogram Widget, and `MainWindow` Assembly

**Files:**
- Create: `VarioWinReborn/src/gui/LineChartWidget.hpp`
- Create: `VarioWinReborn/src/gui/LineChartWidget.cpp`
- Create: `VarioWinReborn/src/gui/VariogramTabWidget.hpp`
- Create: `VarioWinReborn/src/gui/VariogramTabWidget.cpp`
- Modify: `VarioWinReborn/src/gui/MainWindow.hpp`
- Modify: `VarioWinReborn/src/gui/MainWindow.cpp`
- Modify: `VarioWinReborn/src/gui/CMakeLists.txt`
- Test: `VarioWinReborn/tests/test_line_chart_widget.cpp`
- Test: `VarioWinReborn/tests/test_variogram_tab_widget.cpp`
- Modify: `VarioWinReborn/tests/test_main_window.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `Project`, `DataTabWidget` (Tasks 2-3); `vw::variogram::ComputeParams`,
  `DirectionalParams` (Plan 1, `vw_variogram`).
- Produces: `LineChartWidget` (a reusable `QPainter`-based plot, `setSeries`/`series()`),
  `VariogramTabWidget` (Tab 2), and the fully assembled `MainWindow` with a 4-tab layout (Data,
  Variogram, Model [disabled], Grid Display [disabled]) and an office-style toolbar.

- [ ] **Step 1: Write the failing test for `LineChartWidget`**

```cpp
// VarioWinReborn/tests/test_line_chart_widget.cpp
#include <QtTest>
#include <QPixmap>

#include "LineChartWidget.hpp"

class TestLineChartWidget : public QObject {
    Q_OBJECT
private slots:
    void startsWithNoSeries() {
        LineChartWidget chart;
        QCOMPARE(chart.series().size(), 0);
    }

    void setSeriesStoresData() {
        LineChartWidget chart;
        QVector<LineChartWidget::Series> series;
        series.push_back({"Direction 0", {{0.0, 0.0}, {10.0, 5.0}, {20.0, 8.0}}, Qt::blue});
        chart.setSeries(series);

        QCOMPARE(chart.series().size(), 1);
        QCOMPARE(chart.series()[0].points.size(), 3);
        QCOMPARE(chart.series()[0].name, QString("Direction 0"));
    }

    void paintsWithoutCrashingOnEmptyAndPopulatedData() {
        LineChartWidget chart;
        chart.resize(400, 300);

        QPixmap empty(400, 300);
        chart.render(&empty); // must not crash with zero series

        QVector<LineChartWidget::Series> series;
        series.push_back({"S", {{0.0, 1.0}, {1.0, 2.0}}, Qt::red});
        chart.setSeries(series);

        QPixmap populated(400, 300);
        chart.render(&populated); // must not crash with real data
    }
};

QTEST_MAIN(TestLineChartWidget)
#include "test_line_chart_widget.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_line_chart_widget`
Expected: FAIL — target/header don't exist yet.

- [ ] **Step 3: Write `LineChartWidget`'s header and implementation**

```cpp
// VarioWinReborn/src/gui/LineChartWidget.hpp
#pragma once

#include <QColor>
#include <QPointF>
#include <QString>
#include <QVector>
#include <QWidget>

class LineChartWidget : public QWidget {
    Q_OBJECT

public:
    struct Series {
        QString name;
        QVector<QPointF> points;
        QColor color;
    };

    explicit LineChartWidget(QWidget* parent = nullptr);

    void setSeries(const QVector<Series>& series);
    const QVector<Series>& series() const { return series_; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QVector<Series> series_;
};
```

```cpp
// VarioWinReborn/src/gui/LineChartWidget.cpp
#include "LineChartWidget.hpp"

#include <QPainter>
#include <algorithm>
#include <limits>

LineChartWidget::LineChartWidget(QWidget* parent) : QWidget(parent) {
    setMinimumSize(300, 200);
}

void LineChartWidget::setSeries(const QVector<Series>& series) {
    series_ = series;
    update();
}

void LineChartWidget::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), Qt::white);

    if (series_.isEmpty()) {
        return;
    }

    double xMin = std::numeric_limits<double>::max();
    double xMax = std::numeric_limits<double>::lowest();
    double yMin = std::numeric_limits<double>::max();
    double yMax = std::numeric_limits<double>::lowest();
    bool anyPoints = false;
    for (const auto& s : series_) {
        for (const auto& p : s.points) {
            anyPoints = true;
            xMin = std::min(xMin, p.x());
            xMax = std::max(xMax, p.x());
            yMin = std::min(yMin, p.y());
            yMax = std::max(yMax, p.y());
        }
    }
    if (!anyPoints || xMax <= xMin || yMax <= yMin) {
        return;
    }

    const int margin = 30;
    const QRectF plotArea(margin, margin, width() - 2 * margin, height() - 2 * margin);

    auto toWidget = [&](const QPointF& p) {
        const double nx = (p.x() - xMin) / (xMax - xMin);
        const double ny = (p.y() - yMin) / (yMax - yMin);
        return QPointF(plotArea.left() + nx * plotArea.width(),
                        plotArea.bottom() - ny * plotArea.height());
    };

    painter.setPen(Qt::black);
    painter.drawRect(plotArea);

    for (const auto& s : series_) {
        if (s.points.isEmpty()) {
            continue;
        }
        painter.setPen(QPen(s.color, 2));
        for (int i = 0; i + 1 < s.points.size(); ++i) {
            painter.drawLine(toWidget(s.points[i]), toWidget(s.points[i + 1]));
        }
        painter.setBrush(s.color);
        for (const auto& p : s.points) {
            painter.drawEllipse(toWidget(p), 3, 3);
        }
    }
}
```

- [ ] **Step 4: Wire up CMake and verify**

Add `LineChartWidget.cpp` to `vw_gui_widgets`'s sources in `VarioWinReborn/src/gui/CMakeLists.txt`.
Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_line_chart_widget test_line_chart_widget.cpp)
target_link_libraries(test_line_chart_widget PRIVATE vw_gui_widgets Qt6::Test)
add_test(NAME LineChartWidgetTest COMMAND test_line_chart_widget)

if(WIN32)
    set_tests_properties(LineChartWidgetTest PROPERTIES
        ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH};QT_QPA_PLATFORM=offscreen")
endif()
```

Build and run: `ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R LineChartWidgetTest`
Expected: `100% tests passed`.

- [ ] **Step 5: Write the failing test for `VariogramTabWidget`**

```cpp
// VarioWinReborn/tests/test_variogram_tab_widget.cpp
#include <QtTest>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QTableView>

#include "LineChartWidget.hpp"
#include "Project.hpp"
#include "VariogramTabWidget.hpp"

class TestVariogramTabWidget : public QObject {
    Q_OBJECT
private slots:
    void computePopulatesProjectChartAndTable() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        VariogramTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("lagSpacingSpin")->setValue(300.0);
        widget.findChild<QSpinBox*>("numLagsSpin")->setValue(5);
        widget.findChild<QDoubleSpinBox*>("directionSpin")->setValue(0.0);
        widget.findChild<QDoubleSpinBox*>("toleranceSpin")->setValue(22.5);

        widget.compute();

        QVERIFY(project.hasVariogram());
        QCOMPARE(project.variogram()->directions().size(), std::size_t(1));

        auto* chart = widget.findChild<LineChartWidget*>("variogramChart");
        QVERIFY(chart != nullptr);
        QCOMPARE(chart->series().size(), 1);
        QCOMPARE(chart->series()[0].points.size(), 5);

        auto* table = widget.findChild<QTableView*>("lagTableView");
        QVERIFY(table != nullptr);
        QVERIFY(table->model() != nullptr);
        QCOMPARE(table->model()->rowCount(), 5);
    }

    void computeWithoutDatasetLeavesChartEmpty() {
        Project project;
        VariogramTabWidget widget(&project);
        widget.compute();

        QVERIFY(!project.hasVariogram());
        auto* chart = widget.findChild<LineChartWidget*>("variogramChart");
        QCOMPARE(chart->series().size(), 0);
    }
};

QTEST_MAIN(TestVariogramTabWidget)
#include "test_variogram_tab_widget.moc"
```

- [ ] **Step 6: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_variogram_tab_widget`
Expected: FAIL — target/header don't exist yet.

- [ ] **Step 7: Write `VariogramTabWidget`'s header and implementation**

```cpp
// VarioWinReborn/src/gui/VariogramTabWidget.hpp
#pragma once

#include <QWidget>

class Project;
class QDoubleSpinBox;
class QSpinBox;
class QPushButton;
class QLabel;
class QTableView;
class LineChartWidget;

class VariogramTabWidget : public QWidget {
    Q_OBJECT

public:
    explicit VariogramTabWidget(Project* project, QWidget* parent = nullptr);

public slots:
    void compute();

private:
    Project* project_;
    QDoubleSpinBox* lagSpacingSpin_;
    QSpinBox* numLagsSpin_;
    QDoubleSpinBox* directionSpin_;
    QDoubleSpinBox* toleranceSpin_;
    QPushButton* computeButton_;
    QLabel* statusLabel_;
    LineChartWidget* chart_;
    QTableView* lagTableView_;
};
```

```cpp
// VarioWinReborn/src/gui/VariogramTabWidget.cpp
#include "VariogramTabWidget.hpp"
#include "LineChartWidget.hpp"
#include "Project.hpp"

#include <QAbstractTableModel>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTableView>
#include <QVBoxLayout>

namespace {

class LagTableModel : public QAbstractTableModel {
    Q_OBJECT

public:
    explicit LagTableModel(QObject* parent = nullptr) : QAbstractTableModel(parent) {}

    void setLags(const std::vector<vw::VariogramLagBin>& lags) {
        beginResetModel();
        lags_ = lags;
        endResetModel();
    }

    int rowCount(const QModelIndex& = {}) const override {
        return static_cast<int>(lags_.size());
    }

    int columnCount(const QModelIndex& = {}) const override { return 3; }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
            return {};
        }
        static const QStringList headers = {"Pairs", "Mean |h|", "Variogram"};
        return headers.value(section);
    }

    QVariant data(const QModelIndex& index, int role) const override {
        if (role != Qt::DisplayRole) {
            return {};
        }
        const auto& lag = lags_[static_cast<std::size_t>(index.row())];
        switch (index.column()) {
            case 0: return static_cast<qulonglong>(lag.pairCount);
            case 1: return lag.meanDistance;
            case 2: return lag.variogramValue;
            default: return {};
        }
    }

private:
    std::vector<vw::VariogramLagBin> lags_;
};

} // namespace

VariogramTabWidget::VariogramTabWidget(Project* project, QWidget* parent)
    : QWidget(parent), project_(project) {
    lagSpacingSpin_ = new QDoubleSpinBox(this);
    lagSpacingSpin_->setObjectName("lagSpacingSpin");
    lagSpacingSpin_->setRange(0.01, 1e9);
    lagSpacingSpin_->setValue(100.0);

    numLagsSpin_ = new QSpinBox(this);
    numLagsSpin_->setObjectName("numLagsSpin");
    numLagsSpin_->setRange(1, 100);
    numLagsSpin_->setValue(10);

    directionSpin_ = new QDoubleSpinBox(this);
    directionSpin_->setObjectName("directionSpin");
    directionSpin_->setRange(0.0, 360.0);
    directionSpin_->setValue(0.0);

    toleranceSpin_ = new QDoubleSpinBox(this);
    toleranceSpin_->setObjectName("toleranceSpin");
    toleranceSpin_->setRange(0.1, 90.0);
    toleranceSpin_->setValue(22.5);

    computeButton_ = new QPushButton("Compute", this);
    statusLabel_ = new QLabel(this);

    chart_ = new LineChartWidget(this);
    chart_->setObjectName("variogramChart");

    lagTableView_ = new QTableView(this);
    lagTableView_->setObjectName("lagTableView");
    lagTableView_->setModel(new LagTableModel(lagTableView_));

    auto* form = new QFormLayout;
    form->addRow("Lag spacing:", lagSpacingSpin_);
    form->addRow("Number of lags:", numLagsSpin_);
    form->addRow("Direction (deg, 0=East, CCW+):", directionSpin_);
    form->addRow("Angular tolerance (deg):", toleranceSpin_);

    auto* layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(computeButton_);
    layout->addWidget(statusLabel_);
    layout->addWidget(chart_);
    layout->addWidget(lagTableView_);

    connect(computeButton_, &QPushButton::clicked, this, &VariogramTabWidget::compute);
}

void VariogramTabWidget::compute() {
    vw::variogram::ComputeParams params;
    params.lagSpacing = lagSpacingSpin_->value();
    params.numLags = numLagsSpin_->value();
    params.directions = {vw::variogram::DirectionalParams{directionSpin_->value(),
                                                            toleranceSpin_->value()}};

    if (!project_->computeVariogram(params)) {
        statusLabel_->setText("Compute failed: no data loaded.");
        chart_->setSeries({});
        return;
    }

    const auto& direction = project_->variogram()->directions()[0];

    QVector<LineChartWidget::Series> series;
    LineChartWidget::Series s;
    s.name = QString("Direction %1").arg(direction.directionDeg);
    s.color = Qt::blue;
    for (const auto& lag : direction.lags) {
        s.points.push_back(QPointF(lag.meanDistance, lag.variogramValue));
    }
    series.push_back(s);
    chart_->setSeries(series);

    auto* model = qobject_cast<LagTableModel*>(lagTableView_->model());
    model->setLags(direction.lags);

    statusLabel_->setText(QString("Computed %1 lags.").arg(direction.lags.size()));
}

#include "VariogramTabWidget.moc"
```

- [ ] **Step 8: Assemble `MainWindow`**

Replace `VarioWinReborn/src/gui/MainWindow.hpp` with:

```cpp
// VarioWinReborn/src/gui/MainWindow.hpp
#pragma once

#include <QMainWindow>

class Project;
class DataTabWidget;
class VariogramTabWidget;
class QTabWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

private slots:
    void openDataFile();

private:
    Project* project_;
    QTabWidget* tabs_;
    DataTabWidget* dataTab_;
    VariogramTabWidget* variogramTab_;
};
```

Replace `VarioWinReborn/src/gui/MainWindow.cpp` with:

```cpp
// VarioWinReborn/src/gui/MainWindow.cpp
#include "MainWindow.hpp"
#include "DataTabWidget.hpp"
#include "Project.hpp"
#include "VariogramTabWidget.hpp"

#include <QFileDialog>
#include <QLabel>
#include <QStyle>
#include <QTabWidget>
#include <QToolBar>

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle("VarioWin Reborn");

    project_ = new Project(this);

    tabs_ = new QTabWidget(this);
    tabs_->setObjectName("mainTabWidget");
    setCentralWidget(tabs_);

    dataTab_ = new DataTabWidget(project_, tabs_);
    variogramTab_ = new VariogramTabWidget(project_, tabs_);
    tabs_->addTab(dataTab_, "Data");
    tabs_->addTab(variogramTab_, "Variogram");

    auto* modelPlaceholder = new QLabel("Model fitting — coming in a later plan.", tabs_);
    tabs_->addTab(modelPlaceholder, "Model");
    tabs_->setTabEnabled(2, false);

    auto* gridPlaceholder = new QLabel("Grid display — coming in a later plan.", tabs_);
    tabs_->addTab(gridPlaceholder, "Grid Display");
    tabs_->setTabEnabled(3, false);

    auto* toolbar = addToolBar("Main");
    toolbar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    auto* openAction = toolbar->addAction(
        style()->standardIcon(QStyle::SP_DialogOpenButton), "Open Data...");
    connect(openAction, &QAction::triggered, this, &MainWindow::openDataFile);

    resize(1000, 700);
}

void MainWindow::openDataFile() {
    const QString path = QFileDialog::getOpenFileName(this, "Open Data File");
    if (!path.isEmpty()) {
        dataTab_->openFile(path);
        tabs_->setCurrentIndex(0);
    }
}
```

- [ ] **Step 9: Update `test_main_window.cpp`**

Replace its contents with:

```cpp
// VarioWinReborn/tests/test_main_window.cpp
#include <QtTest>
#include <QTabWidget>
#include "DataTabWidget.hpp"
#include "MainWindow.hpp"
#include "VariogramTabWidget.hpp"

class TestMainWindow : public QObject {
    Q_OBJECT
private slots:
    void hasExpectedTitle() {
        MainWindow window;
        QCOMPARE(window.windowTitle(), QString("VarioWin Reborn"));
    }

    void hasFourTabsWithCorrectEnabledState() {
        MainWindow window;
        auto* tabs = window.findChild<QTabWidget*>("mainTabWidget");
        QVERIFY(tabs != nullptr);
        QCOMPARE(tabs->count(), 4);
        QCOMPARE(tabs->tabText(0), QString("Data"));
        QCOMPARE(tabs->tabText(1), QString("Variogram"));
        QVERIFY(tabs->isTabEnabled(0));
        QVERIFY(tabs->isTabEnabled(1));
        QVERIFY(!tabs->isTabEnabled(2));
        QVERIFY(!tabs->isTabEnabled(3));
    }

    void firstTwoTabsAreTheRealWidgets() {
        MainWindow window;
        auto* tabs = window.findChild<QTabWidget*>("mainTabWidget");
        QVERIFY(qobject_cast<DataTabWidget*>(tabs->widget(0)) != nullptr);
        QVERIFY(qobject_cast<VariogramTabWidget*>(tabs->widget(1)) != nullptr);
    }
};

QTEST_MAIN(TestMainWindow)
#include "test_main_window.moc"
```

- [ ] **Step 10: Wire up CMake and run everything**

Add `VariogramTabWidget.cpp` to `vw_gui_widgets`'s sources in `VarioWinReborn/src/gui/CMakeLists.txt`.
Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_variogram_tab_widget test_variogram_tab_widget.cpp)
target_link_libraries(test_variogram_tab_widget PRIVATE vw_gui_widgets Qt6::Test)
add_test(NAME VariogramTabWidgetTest COMMAND test_variogram_tab_widget
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

if(WIN32)
    set_tests_properties(VariogramTabWidgetTest PROPERTIES
        ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH};QT_QPA_PLATFORM=offscreen")
endif()
```

Run:
```bash
cmake --build VarioWinReborn/build --config Debug
ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure
```
Expected: every test in the suite (Plan 1's 10 plus this plan's 5: MainWindowTest, ProjectTest,
DataTabWidgetTest, LineChartWidgetTest, VariogramTabWidgetTest) passes — `100% tests passed, 0
tests failed out of 15`.

Then actually launch the app once, interactively, to confirm it's real: `VarioWinReborn/build/bin/Debug/VarioWinReborn.exe` — load `tests/fixtures/GOSSAN.DAT` (easting/northing/gold columns), run declustering, switch to the Variogram tab, compute, and confirm a plot renders. This is the one step in this plan that can't be automated — do it and note the result in the task report.

- [ ] **Step 11: Commit**

```bash
git add VarioWinReborn/src/gui VarioWinReborn/tests
git commit -m "feat(gui): add LineChartWidget, Tab 2 Variogram widget, assemble MainWindow"
```

---

## Self-Review Notes

**Spec coverage:** Task 1 covers the app shell (spec: "office-style toolbar"). Task 2 covers the
shared `Project` document model (spec: shared state flowing between tabs, invalidation on
upstream change). Task 3 covers Tab 1 (spec: load + cell declustering + naive-vs-declustered
stats). Task 4 covers Tab 2 (spec: experimental variogram) plus final assembly into the 4-tab
shell with Tab 3/Tab 4 visibly present but disabled, matching this plan's explicit scope
boundary. Polygonal declustering, manual/auto model fitting, grid display, and all export UI are
out of scope here by design (stated in the plan header) — not gaps.

**Placeholder scan:** no TBD/TODO. The Model/Grid Display tabs are literal `QLabel` placeholders
by design (stated explicitly, not silently stubbed) — the plan's own text calls this out rather
than leaving it implicit.

**Type consistency:** `Project` (Task 2) consumed identically by Tasks 3 and 4.
`LineChartWidget::Series` (Task 4) has one producer and one consumer, both in Task 4. No drift.

**External review (fable model, full pass before execution):** verified every library call in
this plan (`declusterCell`, `computeExperimentalVariogram`, `Dataset`, `ExperimentalVariogram`,
etc.) against the real Plan-1 headers and confirmed correct signatures/field names throughout;
confirmed `GOSSAN.DAT`'s real column layout matches Task 3's hardcoded values and indices;
confirmed the `#include "Foo.moc"` pattern for `.cpp`-local `Q_OBJECT` table models works under
this project's global `CMAKE_AUTOMOC ON`; assessed the new `ENVIRONMENT
"PATH=...;QT_QPA_PLATFORM=offscreen"` pattern as sound (same CMake list-splitting behavior Plan
1 already relies on, just with one more well-formed entry appended) — flagged that a passing
test doesn't by itself prove offscreen rendering was active, so Task 1's verification step
should confirm the env var actually reached the process, not just that the test passed. One
compile-blocking issue found and fixed: `test_data_tab_widget.cpp` (Task 3) used
`findChild<QSpinBox*>`/`findChild<QDoubleSpinBox*>` without including those headers — added.

---

**Plan complete and saved to `docs/superpowers/plans/2026-07-22-variowin-reborn-gui-shell.md`.**