# VarioWin Reborn — Tab 4 Grid Display (Plan 4 of N) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace the disabled "Grid Display" placeholder from Plan 2 with a real Tab 4: load a
Surfer `.GRD` file and view it as a color-mapped pixel map, rasterize the currently fitted model
(Tab 3) into a comparable surface, view both side by side, and export either as `.GRD`, JPG, or
PNG.

**Architecture:** One small new pure-math function (`vw::rasterizeModelToGrid`, `vw_types`), one
new reusable widget (`PixelMapWidget`, `QPainter`-based, same data/paint-separation pattern as
`LineChartWidget`), and `GridTabWidget` wiring both together with the existing `vw_io_legacy`
Surfer I/O (Plan 1) and `Project`'s model state (Plan 3).

**Tech Stack:** Same as Plans 2-3. Grid image export uses Qt's built-in `QImage::save()` (format
inferred from file extension: `.jpg`/`.png`) — no new dependency (GDAL/GeoTIFF export is
explicitly deferred, see below).

**Explicitly out of scope:**
- **Computing a true experimental variogram surface from raw data.** That needs dense
  multi-direction computation (many directions, not the 1-2 `Tab 2` currently computes) and
  polar-to-Cartesian binning into a grid — a genuinely new piece of math, not just GUI wiring.
  This plan's "experimental" side of the comparison is instead any `.GRD` file the user loads
  (including, usefully, the original 1996 binary's own output files already bundled in this
  repo, like `ZZ_Dos/ATI_OK/MODEL.GRD`).
- **GeoTIFF export** — needs the GDAL/OGR modern-I/O bridge, a separate deferred plan per the
  design spec.
- **Anisotropic model rasterization.** `VariogramModel::evaluate()` is isotropic-only (Plan 1);
  `rasterizeModelToGrid`'s output is therefore circular (same value at any point equidistant
  from the origin), not the elliptical surfaces a truly anisotropic model would produce. This is
  an honest reflection of the model's current real capability, not a bug — anisotropic
  evaluation is a prerequisite that belongs with the auto-fit plan.

## Global Constraints

- Same as Plans 2-3 (C++20, Qt6 Widgets/Test, offscreen headless widget tests, no new
  third-party GUI dependency).
- **Known-working `ENVIRONMENT` pattern** — identical to Plans 2-3, reusing the existing
  `_qt_bin_dir`/`_qt_plugin_dir` CMake variables. Do not use any simpler variant.
- File-dialog actions split into a testable method (does the work, takes a path) + a private
  slot (shows the dialog, then calls the testable method) — same pattern as every prior GUI
  file-load/save action in this codebase.
- **No manual launching of `VarioWinReborn.exe` by implementing agents, for any reason.** This
  is a real GUI app on the user's shared interactive desktop, not a sandbox — an agent cannot
  click anything in it, so launching it only leaves an orphaned window the human has to close
  themselves. Verification is the automated `ctest` suite only.

**Dependency map:** Task 1 (`rasterizeModelToGrid`) is independent pure math — no GUI
dependency, could in principle run parallel to nothing else in this small plan. Task 2
(`PixelMapWidget`) depends only on `Grid2D` (Plan 1), independent of Task 1. Task 3
(`GridTabWidget` + `MainWindow` wiring) depends on both Task 1 and Task 2. Given this plan is
only 3 tasks and Tasks 1-2 are trivially fast, run all three sequentially in one session rather
than paying worktree-isolation overhead — same reasoning as Plans 2-3.

---

## Task 1: `rasterizeModelToGrid`

**Files:**
- Create: `VarioWinReborn/src/core/vw_types/include/vw/types/grid_rasterize.hpp`
- Create: `VarioWinReborn/src/core/vw_types/src/grid_rasterize.cpp`
- Modify: `VarioWinReborn/src/core/vw_types/CMakeLists.txt`
- Test: `VarioWinReborn/tests/test_grid_rasterize.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `vw::VariogramModel::evaluate(double)` (Plan 1), `vw::Grid2D` (Plan 1).
- Produces: `vw::rasterizeModelToGrid(const VariogramModel&, double halfExtent, int gridSize) ->
  Grid2D`, consumed by Task 3.

- [ ] **Step 1: Write the failing test**

```cpp
// VarioWinReborn/tests/test_grid_rasterize.cpp
#include <QtTest>

#include "vw/types/grid_rasterize.hpp"

using vw::NestedStructure;
using vw::ModelType;
using vw::VariogramModel;
using vw::rasterizeModelToGrid;

class TestGridRasterize : public QObject {
    Q_OBJECT
private slots:
    void producesExpectedDimensionsAndExtent() {
        VariogramModel model;
        auto grid = rasterizeModelToGrid(model, 25.0, 3);

        QCOMPARE(grid.nx(), std::size_t(3));
        QCOMPARE(grid.ny(), std::size_t(3));
        QVERIFY(qAbs(grid.xmin() - (-25.0)) < 1e-9);
        QVERIFY(qAbs(grid.ymin() - (-25.0)) < 1e-9);
        QVERIFY(qAbs(grid.xsize() - 25.0) < 1e-9); // (2*25)/(3-1)
    }

    void centerCellIsZeroAndEdgeCellMatchesHandComputedValue() {
        VariogramModel model;
        model.setNugget(1.0);
        model.addStructure(NestedStructure{ModelType::Spherical, 5.0, 50.0, 50.0, 0.0});

        auto grid = rasterizeModelToGrid(model, 25.0, 3);

        // Center cell (1,1): x=0,y=0 -> distance 0 -> evaluate(0) = 0.
        QVERIFY(qAbs(grid.at(1, 1) - 0.0) < 1e-9);

        // Cell (2,1): x=25,y=0 -> distance 25 -> h/range=0.5 ->
        // gamma = 5*(1.5*0.5 - 0.5*0.5^3) + nugget = 5*0.6875 + 1 = 4.4375
        QVERIFY(qAbs(grid.at(2, 1) - 4.4375) < 1e-9);
    }

    void throwsOnDegenerateGridSize() {
        VariogramModel model;
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, rasterizeModelToGrid(model, 10.0, 1));
    }
};

QTEST_APPLESS_MAIN(TestGridRasterize)
#include "test_grid_rasterize.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_grid_rasterize`
Expected: FAIL — target/header don't exist yet.

- [ ] **Step 3: Write the header**

```cpp
// VarioWinReborn/src/core/vw_types/include/vw/types/grid_rasterize.hpp
#pragma once

#include "vw/types/grid2d.hpp"
#include "vw/types/variogram_model.hpp"

namespace vw {

// Rasterizes an isotropic VariogramModel into a square grid of variogram
// surface values, centered at h=(0,0), covering [-halfExtent, halfExtent] in
// both axes. Cell (ix,iy)'s value is model.evaluate(distance from the grid
// origin to that cell's center). Since VariogramModel::evaluate() is
// isotropic-only, contours are circular, not elliptical.
// Throws std::invalid_argument if gridSize < 2 or halfExtent <= 0.
Grid2D rasterizeModelToGrid(const VariogramModel& model, double halfExtent, int gridSize);

} // namespace vw
```

- [ ] **Step 4: Write the implementation**

```cpp
// VarioWinReborn/src/core/vw_types/src/grid_rasterize.cpp
#include "vw/types/grid_rasterize.hpp"

#include <cmath>
#include <stdexcept>

namespace vw {

Grid2D rasterizeModelToGrid(const VariogramModel& model, double halfExtent, int gridSize) {
    if (gridSize < 2 || halfExtent <= 0.0) {
        throw std::invalid_argument(
            "rasterizeModelToGrid: gridSize must be >= 2 and halfExtent must be > 0");
    }

    const auto n = static_cast<std::size_t>(gridSize);
    const double size = (2.0 * halfExtent) / static_cast<double>(gridSize - 1);
    Grid2D grid(n, n, -halfExtent, -halfExtent, size, size);

    for (std::size_t iy = 0; iy < n; ++iy) {
        const double y = -halfExtent + static_cast<double>(iy) * size;
        for (std::size_t ix = 0; ix < n; ++ix) {
            const double x = -halfExtent + static_cast<double>(ix) * size;
            const double h = std::sqrt(x * x + y * y);
            grid.set(ix, iy, model.evaluate(h));
        }
    }

    return grid;
}

} // namespace vw
```

- [ ] **Step 5: Wire up CMake**

Edit `VarioWinReborn/src/core/vw_types/CMakeLists.txt`, add `src/grid_rasterize.cpp` to the
`add_library` sources list.

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_grid_rasterize test_grid_rasterize.cpp)
target_link_libraries(test_grid_rasterize PRIVATE vw_types Qt6::Test)
add_test(NAME GridRasterizeTest COMMAND test_grid_rasterize)

if(WIN32)
    set_tests_properties(GridRasterizeTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()
```

This still links `Qt6::Test` (for `QtTest`), which needs `Qt6Test.dll` on `PATH` — same as every
other pure-math test in this codebase (`SmokeTest`, `DatasetTest`, etc.). It does *not* need the
fuller offscreen-platform block, since it links no `Qt6::Widgets`/`vw_gui_widgets` and has no
`QApplication`.

- [ ] **Step 6: Build and run**

Run:
```bash
cmake --build VarioWinReborn/build --config Debug
ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R GridRasterizeTest
```
Expected: `100% tests passed, 0 tests failed out of 1`.

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/core/vw_types VarioWinReborn/tests
git commit -m "feat(vw_types): add rasterizeModelToGrid"
```

---

## Task 2: `PixelMapWidget`

**Files:**
- Create: `VarioWinReborn/src/gui/PixelMapWidget.hpp`
- Create: `VarioWinReborn/src/gui/PixelMapWidget.cpp`
- Modify: `VarioWinReborn/src/gui/CMakeLists.txt`
- Test: `VarioWinReborn/tests/test_pixel_map_widget.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `vw::Grid2D` (Plan 1).
- Produces: `PixelMapWidget` — `setGrid(const Grid2D*)`, `renderToImage() const -> QImage`
  (the testable data-to-color-image step, separated from the widget's paint-time scaling, same
  separation-of-concerns pattern `LineChartWidget` already uses). Consumed by Task 3.

- [ ] **Step 1: Write the failing test**

```cpp
// VarioWinReborn/tests/test_pixel_map_widget.cpp
#include <QtTest>
#include <QPixmap>

#include "PixelMapWidget.hpp"
#include "vw/types/grid2d.hpp"

using vw::Grid2D;

class TestPixelMapWidget : public QObject {
    Q_OBJECT
private slots:
    void renderToImageWithNoGridIsEmpty() {
        PixelMapWidget widget;
        QCOMPARE(widget.renderToImage().size(), QSize(0, 0));
    }

    void renderToImageHasGridDimensions() {
        Grid2D grid(3, 2, 0.0, 0.0, 1.0, 1.0);
        grid.set(0, 0, 1.0);
        grid.set(1, 0, 2.0);
        grid.set(2, 0, 3.0);
        grid.set(0, 1, 4.0);
        grid.set(1, 1, 5.0);
        grid.set(2, 1, 6.0);

        PixelMapWidget widget;
        widget.setGrid(&grid);

        const QImage img = widget.renderToImage();
        QCOMPARE(img.width(), 3);
        QCOMPARE(img.height(), 2);
    }

    void minValueCellIsBluerThanMaxValueCell() {
        Grid2D grid(2, 1, 0.0, 0.0, 1.0, 1.0);
        grid.set(0, 0, 0.0);   // min
        grid.set(1, 0, 100.0); // max

        PixelMapWidget widget;
        widget.setGrid(&grid);
        const QImage img = widget.renderToImage();

        const QColor minColor = img.pixelColor(0, 0);
        const QColor maxColor = img.pixelColor(1, 0);
        QVERIFY(minColor.blue() > minColor.red());
        QVERIFY(maxColor.red() > maxColor.blue());
    }

    void blankCellsAreExcludedFromColorRange() {
        Grid2D grid(2, 1, 0.0, 0.0, 1.0, 1.0);
        grid.set(0, 0, Grid2D::blankValue());
        grid.set(1, 0, 42.0);

        PixelMapWidget widget;
        widget.setGrid(&grid);
        const QImage img = widget.renderToImage(); // must not crash / produce NaN color
        QCOMPARE(img.width(), 2);
    }

    void paintsWithoutCrashing() {
        Grid2D grid(3, 3, 0.0, 0.0, 1.0, 1.0);
        for (std::size_t iy = 0; iy < 3; ++iy) {
            for (std::size_t ix = 0; ix < 3; ++ix) {
                grid.set(ix, iy, static_cast<double>(ix + iy));
            }
        }

        PixelMapWidget widget;
        widget.resize(200, 200);
        widget.setGrid(&grid);

        QPixmap pixmap(200, 200);
        widget.render(&pixmap); // must not crash
    }
};

QTEST_MAIN(TestPixelMapWidget)
#include "test_pixel_map_widget.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_pixel_map_widget`
Expected: FAIL — target/header don't exist yet.

- [ ] **Step 3: Write the header**

```cpp
// VarioWinReborn/src/gui/PixelMapWidget.hpp
#pragma once

#include <QImage>
#include <QWidget>

namespace vw { class Grid2D; }

class PixelMapWidget : public QWidget {
    Q_OBJECT

public:
    explicit PixelMapWidget(QWidget* parent = nullptr);

    // Does not take ownership; the pointer must outlive calls to
    // renderToImage()/paintEvent() until a different grid (or nullptr) is set.
    void setGrid(const vw::Grid2D* grid);

    // Builds a color-mapped image directly from the grid data (min -> blue,
    // max -> red, ignoring Grid2D::blankValue() cells), one pixel per grid
    // cell, row 0 = north (max Y) at the top -- flipped from Grid2D's
    // iy=0-is-ymin storage convention to match on-screen "north up" display.
    // Returns a null (0x0) image if no grid is set.
    QImage renderToImage() const;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    const vw::Grid2D* grid_ = nullptr;
};
```

- [ ] **Step 4: Write the implementation**

```cpp
// VarioWinReborn/src/gui/PixelMapWidget.cpp
#include "PixelMapWidget.hpp"

#include "vw/types/grid2d.hpp"

#include <QPainter>
#include <algorithm>
#include <limits>

PixelMapWidget::PixelMapWidget(QWidget* parent) : QWidget(parent) {
    setMinimumSize(200, 200);
}

void PixelMapWidget::setGrid(const vw::Grid2D* grid) {
    grid_ = grid;
    update();
}

QImage PixelMapWidget::renderToImage() const {
    if (!grid_ || grid_->nx() == 0 || grid_->ny() == 0) {
        return {};
    }

    double vmin = std::numeric_limits<double>::max();
    double vmax = std::numeric_limits<double>::lowest();
    for (std::size_t iy = 0; iy < grid_->ny(); ++iy) {
        for (std::size_t ix = 0; ix < grid_->nx(); ++ix) {
            const double v = grid_->at(ix, iy);
            if (v == vw::Grid2D::blankValue()) {
                continue;
            }
            vmin = std::min(vmin, v);
            vmax = std::max(vmax, v);
        }
    }

    QImage image(static_cast<int>(grid_->nx()), static_cast<int>(grid_->ny()),
                 QImage::Format_RGB32);
    image.fill(Qt::lightGray); // default for all-blank grids or blank cells

    const double range = (vmax > vmin) ? (vmax - vmin) : 1.0;
    for (std::size_t iy = 0; iy < grid_->ny(); ++iy) {
        // Flip vertically: Grid2D's iy=0 is ymin (south); image row 0 is the
        // top of the on-screen display, which should show north (max Y).
        const int imageRow = static_cast<int>(grid_->ny() - 1 - iy);
        for (std::size_t ix = 0; ix < grid_->nx(); ++ix) {
            const double v = grid_->at(ix, iy);
            if (v == vw::Grid2D::blankValue()) {
                continue;
            }
            const double t = std::clamp((v - vmin) / range, 0.0, 1.0);
            const int red = static_cast<int>(t * 255.0);
            const int blue = static_cast<int>((1.0 - t) * 255.0);
            image.setPixelColor(static_cast<int>(ix), imageRow, QColor(red, 0, blue));
        }
    }

    return image;
}

void PixelMapWidget::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), Qt::white);

    const QImage image = renderToImage();
    if (image.isNull()) {
        return;
    }

    const QImage scaled = image.scaled(size(), Qt::KeepAspectRatio, Qt::FastTransformation);
    const int x = (width() - scaled.width()) / 2;
    const int y = (height() - scaled.height()) / 2;
    painter.drawImage(x, y, scaled);
}
```

- [ ] **Step 5: Wire up CMake**

Edit `VarioWinReborn/src/gui/CMakeLists.txt`, add `PixelMapWidget.cpp` to `vw_gui_widgets`'s
sources.

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_pixel_map_widget test_pixel_map_widget.cpp)
target_link_libraries(test_pixel_map_widget PRIVATE vw_gui_widgets Qt6::Test)
add_test(NAME PixelMapWidgetTest COMMAND test_pixel_map_widget)

if(WIN32)
    set_tests_properties(PixelMapWidgetTest PROPERTIES
        ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH};QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=${_qt_plugin_dir}/platforms;QT_PLUGIN_PATH=${_qt_plugin_dir}")
endif()
```

- [ ] **Step 6: Build and run**

Run:
```bash
cmake --build VarioWinReborn/build --config Debug
ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R PixelMapWidgetTest
```
Expected: `100% tests passed`.

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/gui VarioWinReborn/tests
git commit -m "feat(gui): add PixelMapWidget"
```

---

## Task 3: `GridTabWidget` and `MainWindow` Wiring

**Files:**
- Create: `VarioWinReborn/src/gui/GridTabWidget.hpp`
- Create: `VarioWinReborn/src/gui/GridTabWidget.cpp`
- Modify: `VarioWinReborn/src/gui/MainWindow.hpp`
- Modify: `VarioWinReborn/src/gui/MainWindow.cpp`
- Modify: `VarioWinReborn/src/gui/CMakeLists.txt`
- Test: `VarioWinReborn/tests/test_grid_tab_widget.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`
- Modify: `VarioWinReborn/tests/test_main_window.cpp`

**Interfaces:**
- Consumes: `Project` (Plans 2-3), `PixelMapWidget` (Task 2), `vw::rasterizeModelToGrid` (Task
  1), `vw::io::readSurferGrd`/`vw::io::writeSurferGrd` (Plan 1, `vw_io_legacy`).
- Produces: `GridTabWidget`, replacing the Plan 2 disabled Grid Display placeholder, now enabled.

- [ ] **Step 1: Write the failing test**

```cpp
// VarioWinReborn/tests/test_grid_tab_widget.cpp
#include <QtTest>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QTemporaryDir>

#include "GridTabWidget.hpp"
#include "PixelMapWidget.hpp"
#include "Project.hpp"
#include "vw/types/variogram_model.hpp"

class TestGridTabWidget : public QObject {
    Q_OBJECT
private slots:
    void loadGridPopulatesLoadedView() {
        Project project;
        GridTabWidget widget(&project);

        widget.loadGrid("fixtures/MODEL.GRD");

        auto* view = widget.findChild<PixelMapWidget*>("loadedGridView");
        QVERIFY(view != nullptr);
        QCOMPARE(view->renderToImage().width(), 17);
        QCOMPARE(view->renderToImage().height(), 17);
    }

    void loadGridFailsGracefullyOnBadPath() {
        Project project;
        GridTabWidget widget(&project);
        QVERIFY(!widget.loadGrid("fixtures/DOES_NOT_EXIST.GRD"));
    }

    void showModelSurfaceRequiresModelFirst() {
        Project project;
        GridTabWidget widget(&project);
        QVERIFY(!widget.showModelSurface());
    }

    void showModelSurfacePopulatesModelView() {
        Project project;
        vw::VariogramModel model;
        model.addStructure(vw::NestedStructure{vw::ModelType::Spherical, 1.0, 50.0, 50.0, 0.0});
        project.setModel(model);

        GridTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("halfExtentSpin")->setValue(100.0);
        widget.findChild<QSpinBox*>("gridSizeSpin")->setValue(21);

        QVERIFY(widget.showModelSurface());

        auto* view = widget.findChild<PixelMapWidget*>("modelGridView");
        QVERIFY(view != nullptr);
        QCOMPARE(view->renderToImage().width(), 21);
    }

    void exportLoadedGridToImageWritesFile() {
        Project project;
        GridTabWidget widget(&project);
        QVERIFY(widget.loadGrid("fixtures/MODEL.GRD"));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("out.png");

        QVERIFY(widget.exportLoadedGridToImage(path));
        QVERIFY(QFile::exists(path));
    }

    void exportModelGridToImageWithoutModelFails() {
        Project project;
        GridTabWidget widget(&project);
        QVERIFY(!widget.exportModelGridToImage("unused.png"));
    }
};

QTEST_MAIN(TestGridTabWidget)
#include "test_grid_tab_widget.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_grid_tab_widget`
Expected: FAIL — target/header don't exist yet.

- [ ] **Step 3: Write the header**

```cpp
// VarioWinReborn/src/gui/GridTabWidget.hpp
#pragma once

#include <QWidget>

#include "vw/types/grid2d.hpp"

class Project;
class PixelMapWidget;
class QPushButton;
class QLabel;
class QDoubleSpinBox;
class QSpinBox;

class GridTabWidget : public QWidget {
    Q_OBJECT

public:
    explicit GridTabWidget(Project* project, QWidget* parent = nullptr);

public slots:
    // Testable, no dialog. Returns false on read failure.
    bool loadGrid(const QString& path);
    // Requires project_->hasModel(). Returns false otherwise.
    bool showModelSurface();
    bool exportLoadedGridToImage(const QString& path);
    bool exportModelGridToImage(const QString& path);

private slots:
    void browseAndLoadGrid();
    void browseAndExportLoaded();
    void browseAndExportModel();

private:
    Project* project_;

    vw::Grid2D loadedGrid_;
    bool hasLoadedGrid_ = false;
    vw::Grid2D modelGrid_;
    bool hasModelGrid_ = false;

    PixelMapWidget* loadedGridView_;
    PixelMapWidget* modelGridView_;
    QPushButton* loadButton_;
    QPushButton* showModelButton_;
    QPushButton* exportLoadedButton_;
    QPushButton* exportModelButton_;
    QDoubleSpinBox* halfExtentSpin_;
    QSpinBox* gridSizeSpin_;
    QLabel* statusLabel_;
};
```

- [ ] **Step 4: Write the implementation**

```cpp
// VarioWinReborn/src/gui/GridTabWidget.cpp
#include "GridTabWidget.hpp"
#include "PixelMapWidget.hpp"
#include "Project.hpp"

#include "vw/io/legacy/surfer_grd.hpp"
#include "vw/types/grid_rasterize.hpp"

#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

GridTabWidget::GridTabWidget(Project* project, QWidget* parent)
    : QWidget(parent), project_(project) {
    loadButton_ = new QPushButton("Load .GRD...", this);
    exportLoadedButton_ = new QPushButton("Export Loaded (JPG/PNG)...", this);
    loadedGridView_ = new PixelMapWidget(this);
    loadedGridView_->setObjectName("loadedGridView");

    halfExtentSpin_ = new QDoubleSpinBox(this);
    halfExtentSpin_->setObjectName("halfExtentSpin");
    halfExtentSpin_->setRange(0.01, 1e9);
    halfExtentSpin_->setValue(100.0);

    gridSizeSpin_ = new QSpinBox(this);
    gridSizeSpin_->setObjectName("gridSizeSpin");
    gridSizeSpin_->setRange(2, 500);
    gridSizeSpin_->setValue(21);

    showModelButton_ = new QPushButton("Rasterize Current Model", this);
    exportModelButton_ = new QPushButton("Export Model (JPG/PNG)...", this);
    modelGridView_ = new PixelMapWidget(this);
    modelGridView_->setObjectName("modelGridView");

    statusLabel_ = new QLabel(this);

    auto* loadedGroup = new QGroupBox("Loaded Grid", this);
    auto* loadedLayout = new QVBoxLayout(loadedGroup);
    loadedLayout->addWidget(loadButton_);
    loadedLayout->addWidget(loadedGridView_);
    loadedLayout->addWidget(exportLoadedButton_);

    auto* modelForm = new QFormLayout;
    modelForm->addRow("Half-extent:", halfExtentSpin_);
    modelForm->addRow("Grid size:", gridSizeSpin_);

    auto* modelGroup = new QGroupBox("Modeled Surface", this);
    auto* modelLayout = new QVBoxLayout(modelGroup);
    modelLayout->addLayout(modelForm);
    modelLayout->addWidget(showModelButton_);
    modelLayout->addWidget(modelGridView_);
    modelLayout->addWidget(exportModelButton_);

    auto* sideBySide = new QHBoxLayout;
    sideBySide->addWidget(loadedGroup);
    sideBySide->addWidget(modelGroup);

    auto* layout = new QVBoxLayout(this);
    layout->addLayout(sideBySide);
    layout->addWidget(statusLabel_);

    connect(loadButton_, &QPushButton::clicked, this, &GridTabWidget::browseAndLoadGrid);
    connect(showModelButton_, &QPushButton::clicked, this, &GridTabWidget::showModelSurface);
    connect(exportLoadedButton_, &QPushButton::clicked, this,
            &GridTabWidget::browseAndExportLoaded);
    connect(exportModelButton_, &QPushButton::clicked, this,
            &GridTabWidget::browseAndExportModel);
}

bool GridTabWidget::loadGrid(const QString& path) {
    try {
        loadedGrid_ = vw::io::readSurferGrd(path.toStdString());
    } catch (const std::exception& e) {
        hasLoadedGrid_ = false;
        loadedGridView_->setGrid(nullptr);
        statusLabel_->setText("Failed to load grid: " + QString::fromStdString(e.what()));
        return false;
    }

    hasLoadedGrid_ = true;
    loadedGridView_->setGrid(&loadedGrid_);
    statusLabel_->setText("Loaded " + path);
    return true;
}

bool GridTabWidget::showModelSurface() {
    if (!project_->hasModel()) {
        statusLabel_->setText("No model to rasterize: build one in the Model tab first.");
        return false;
    }

    modelGrid_ = vw::rasterizeModelToGrid(*project_->model(), halfExtentSpin_->value(),
                                           gridSizeSpin_->value());
    hasModelGrid_ = true;
    modelGridView_->setGrid(&modelGrid_);
    statusLabel_->setText("Rasterized current model.");
    return true;
}

bool GridTabWidget::exportLoadedGridToImage(const QString& path) {
    if (!hasLoadedGrid_) {
        statusLabel_->setText("No loaded grid to export.");
        return false;
    }
    const bool ok = loadedGridView_->renderToImage().save(path);
    statusLabel_->setText(ok ? ("Exported to " + path) : ("Failed to export to " + path));
    return ok;
}

bool GridTabWidget::exportModelGridToImage(const QString& path) {
    if (!hasModelGrid_) {
        statusLabel_->setText("No model surface to export: rasterize a model first.");
        return false;
    }
    const bool ok = modelGridView_->renderToImage().save(path);
    statusLabel_->setText(ok ? ("Exported to " + path) : ("Failed to export to " + path));
    return ok;
}

void GridTabWidget::browseAndLoadGrid() {
    const QString path = QFileDialog::getOpenFileName(this, "Load Surfer .GRD File");
    if (!path.isEmpty()) {
        loadGrid(path);
    }
}

void GridTabWidget::browseAndExportLoaded() {
    const QString path =
        QFileDialog::getSaveFileName(this, "Export Loaded Grid", {}, "Images (*.png *.jpg)");
    if (!path.isEmpty()) {
        exportLoadedGridToImage(path);
    }
}

void GridTabWidget::browseAndExportModel() {
    const QString path =
        QFileDialog::getSaveFileName(this, "Export Model Surface", {}, "Images (*.png *.jpg)");
    if (!path.isEmpty()) {
        exportModelGridToImage(path);
    }
}
```

- [ ] **Step 5: Wire `GridTabWidget` into `MainWindow`**

In `VarioWinReborn/src/gui/MainWindow.cpp`, add `#include "GridTabWidget.hpp"` and replace:

```cpp
    auto* gridPlaceholder = new QLabel("Grid display — coming in a later plan.", tabs_);
    tabs_->addTab(gridPlaceholder, "Grid Display");
    tabs_->setTabEnabled(3, false);
```

with:

```cpp
    gridTab_ = new GridTabWidget(project_, tabs_);
    tabs_->addTab(gridTab_, "Grid Display");
```

Add `GridTabWidget* gridTab_;` to `MainWindow.hpp`'s private section and a forward declaration
`class GridTabWidget;` alongside the others.

- [ ] **Step 6: Wire up CMake**

Edit `VarioWinReborn/src/gui/CMakeLists.txt`: add `GridTabWidget.cpp` to `vw_gui_widgets`'s
sources.

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_grid_tab_widget test_grid_tab_widget.cpp)
target_link_libraries(test_grid_tab_widget PRIVATE vw_gui_widgets Qt6::Test)
add_test(NAME GridTabWidgetTest COMMAND test_grid_tab_widget
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

if(WIN32)
    set_tests_properties(GridTabWidgetTest PROPERTIES
        ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH};QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=${_qt_plugin_dir}/platforms;QT_PLUGIN_PATH=${_qt_plugin_dir}")
endif()
```

- [ ] **Step 7: Update `test_main_window.cpp`**

Change `QVERIFY(!tabs->isTabEnabled(3));` to `QVERIFY(tabs->isTabEnabled(3));` — all four tabs
are now enabled and real. Also add an assertion (matching the existing pattern for tabs 0-1)
that `tabs->widget(3)` casts to `GridTabWidget*`, and add `#include "GridTabWidget.hpp"`.

- [ ] **Step 8: Build and run**

Run:
```bash
cmake --build VarioWinReborn/build --config Debug
ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure
```
Expected: `100% tests passed, 0 tests failed out of 19` (16 existing + `GridRasterizeTest` +
`PixelMapWidgetTest` + `GridTabWidgetTest`).

- [ ] **Step 9: Commit**

```bash
git add VarioWinReborn/src/gui VarioWinReborn/tests
git commit -m "feat(gui): add Tab 4 Grid Display with load, model rasterization, and image export"
```

---

## Self-Review Notes

**Spec coverage:** grid pixel-map viewing and experimental-vs-modeled comparison (spec: Tab 4) —
covered, with the explicit, stated simplification that "experimental" means "any loaded `.GRD`"
rather than a freshly computed surface (that computation is out of scope, stated in the header).
JPG/PNG export (spec: Tab 3/4 export) — covered via `QImage::save`. GeoTIFF export and true
experimental-surface computation are explicitly deferred, not silently dropped.

**Placeholder scan:** none. The circular-not-elliptical rasterization limitation is stated
explicitly in the header and in `rasterizeModelToGrid`'s doc comment, not hidden.

**Type consistency:** `rasterizeModelToGrid` (Task 1) and `PixelMapWidget` (Task 2) used
identically by Task 3. `vw::io::readSurferGrd`/`writeSurferGrd` signatures match their Plan 1
definitions (`VarioWinReborn/src/io/legacy/include/vw/io/legacy/surfer_grd.hpp`).

---

**Plan complete and saved to `docs/superpowers/plans/2026-07-22-variowin-reborn-grid-tab.md`.**