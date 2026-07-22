# VarioWin Reborn — GDAL Modern I/O (Plan 9 of N) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Read modern vector formats (CSV, Shapefile, GeoPackage) via GDAL/OGR and read/write
GeoTIFF rasters, completing the "modern format bridge" the design spec called for — the legacy
GeoEAS `.DAT` and Surfer `.GRD` formats (Plan 1) remain fully supported; this adds the
alternatives.

**Scope decisions, made explicitly:**
- **Vector reading relies on GDAL's own geometry/column auto-detection, not a custom field-name
  picker UI.** Shapefile and GeoPackage always work correctly (they carry real point geometry —
  no ambiguity). CSV works when its X/Y columns use GDAL's OGR CSV driver's auto-detected names
  (`X`/`Y` or `Longitude`/`Latitude`) — arbitrary CSV column naming (like the GeoEAS reader's
  explicit column-index picker supports) is a real, deferred enhancement, not silently broken;
  it's noted here rather than discovered later.
- **The loaded "value" field is the first non-geometry attribute field, chosen automatically —
  no manual field picker in this plan.** This mirrors the vector-format scope cut above: a full
  second peek-and-pick UI flow (duplicating the GeoEAS reader's `openFile`/column-combo pattern)
  is real additional work, deferred rather than attempted under time pressure.
- **GeoTIFF has no ground-truth file to validate against** (the original 1996 VARIOWIN never
  used it) — validated via write-then-read round-trip, the same approach Plan 1's Surfer `.GRD`
  writer used for its own write path (its *reader* had `MODEL.GRD` as real ground truth; its
  writer did not, and was round-trip tested).

**Architecture:** New library `vw_io_gdal` (`src/io/gdal`) — `vw::io::gdal::readVectorPoints`
(GDAL C++ API, `GDALDataset`/`OGRLayer`/`OGRFeature`, unified across CSV/SHP/GeoPackage since
GDAL's `GDALDataset::Open` auto-detects format from content/extension) and
`vw::io::gdal::readGeoTiff`/`writeGeoTiff` (GDAL raster API, `GDALRasterBand::RasterIO`).
**Uses GDAL's C++ API directly** (unlike Plan 6's GEOS work, which deliberately avoided GEOS's
C++ API due to its explicit non-ABI-stability guarantee) — GDAL's C++ API is the API most
GDAL-consuming projects use directly and doesn't carry that same caveat.

**Tech Stack:** Adds GDAL as a new dependency. Confirmed available on both platforms via a
modern CMake config package exporting a `GDAL::GDAL` target: `C:\vcpkg\installed\x64-windows\
share\gdal\` (Windows, vcpkg) and `/usr/lib/x86_64-linux-gnu/cmake/gdal/` (Linux, `libgdal-dev`,
GDAL 3.12.2 on both — confirmed matching versions).

## Global Constraints

Same dual-platform practice as Plans 6-8:
- Windows: `cmake --build VarioWinReborn/build --config Debug` then `ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure` (from `VarioWinReborn/tests/`).
- Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`.
- A task is not done until both pass. **No manual launching of `VarioWinReborn.exe`/the Linux
  binary** — `ctest` only.
- `GDALAllRegister()` must be called once before any GDAL I/O — guarded with a `std::call_once`
  or static-init pattern so it's safe regardless of call order/threading (there is none here,
  but the guard costs nothing and avoids relying on caller discipline).

**Dependency map:** Task 1 (GDAL CMake wiring + smoke test) blocks Tasks 2 and 3 (both need
`GDAL::GDAL` linkable). Tasks 2 (vector I/O) and 3 (raster I/O + GUI wiring) are independent of
each other (different files, different GDAL subsystems) but both touch `vw_io_gdal`'s
`CMakeLists.txt` — small plan, run sequentially in one session rather than paying
worktree-isolation overhead, same reasoning as every prior GUI-adjacent plan.

---

## Task 1: GDAL CMake Wiring

**Files:**
- Modify: `VarioWinReborn/CMakeLists.txt`
- Create: `VarioWinReborn/src/io/gdal/CMakeLists.txt`
- Modify: `VarioWinReborn/src/io/CMakeLists.txt`
- Test: `VarioWinReborn/tests/test_gdal_smoke.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Produces: a `vw_io_gdal` library target linked against `GDAL::GDAL`, confirmed linkable via a
  trivial smoke test before Tasks 2-3's real logic.

- [ ] **Step 1: Write the failing test**

```cpp
// VarioWinReborn/tests/test_gdal_smoke.cpp
#include <QtTest>
#include <gdal_version.h>
#include <gdal.h>

class TestGdalSmoke : public QObject {
    Q_OBJECT
private slots:
    void gdalVersionIsNonEmpty() {
        const char* version = GDALVersionInfo("RELEASE_NAME");
        QVERIFY(version != nullptr);
        QVERIFY(QString(version).length() > 0);
    }
};

QTEST_APPLESS_MAIN(TestGdalSmoke)
#include "test_gdal_smoke.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_gdal_smoke`
Expected: FAIL — `GDAL::GDAL` isn't linked into anything yet, target doesn't exist.

- [ ] **Step 3: Wire up CMake**

Add to the top-level `VarioWinReborn/CMakeLists.txt`, near the existing
`find_package(GEOS REQUIRED)` call:

```cmake
find_package(GDAL REQUIRED)
```

Add `add_subdirectory(gdal)` to `VarioWinReborn/src/io/CMakeLists.txt`.

```cmake
# VarioWinReborn/src/io/gdal/CMakeLists.txt
add_library(vw_io_gdal STATIC
    # sources added by Tasks 2-3
)
target_include_directories(vw_io_gdal PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(vw_io_gdal PUBLIC vw_types GDAL::GDAL)
set_target_properties(vw_io_gdal PROPERTIES LINKER_LANGUAGE CXX)
```

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_gdal_smoke test_gdal_smoke.cpp)
target_link_libraries(test_gdal_smoke PRIVATE GDAL::GDAL Qt6::Test)
add_test(NAME GdalSmokeTest COMMAND test_gdal_smoke)

if(WIN32)
    set_tests_properties(GdalSmokeTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()
```

- [ ] **Step 4: Build and test on Windows, then Linux**

Windows: `cmake -S VarioWinReborn -B VarioWinReborn/build -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64 -DVCPKG_TARGET_TRIPLET=x64-windows && cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R GdalSmokeTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake -S . -B build-linux -G Ninja && cmake --build build-linux -j\$(nproc) --target test_gdal_smoke && cd build-linux && ctest --output-on-failure -R GdalSmokeTest"`
Expected on both: `100% tests passed`.

- [ ] **Step 5: Commit**

```bash
git add VarioWinReborn/CMakeLists.txt VarioWinReborn/src/io/gdal VarioWinReborn/src/io/CMakeLists.txt VarioWinReborn/tests/test_gdal_smoke.cpp VarioWinReborn/tests/CMakeLists.txt
git commit -m "build: add GDAL dependency, confirmed linkable on Windows and Linux"
```

---

## Task 2: Vector I/O — `readVectorPoints`

**Files:**
- Create: `VarioWinReborn/src/io/gdal/include/vw/io/gdal/vector_reader.hpp`
- Create: `VarioWinReborn/src/io/gdal/src/vector_reader.cpp`
- Modify: `VarioWinReborn/src/io/gdal/CMakeLists.txt`
- Test: `VarioWinReborn/tests/test_gdal_vector_reader.cpp`
- Test fixture: `VarioWinReborn/tests/fixtures/points.csv`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: GDAL C++ API (`GDALDataset`, `OGRLayer`, `OGRFeature`, `OGRPoint`) via `GDAL::GDAL`
  (Task 1).
- Produces: `vw::io::gdal::VectorPoint { x, y, attributes }`,
  `vw::io::gdal::VectorTable { fieldNames, points }`,
  `vw::io::gdal::readVectorPoints(const std::string& path) -> VectorTable`. Throws
  `std::runtime_error` on open/read failure. Consumed by Task 3's GUI wiring.

- [ ] **Step 1: Create the CSV fixture**

```
X,Y,value
0.0,0.0,10.5
10.0,0.0,12.3
0.0,10.0,9.8
10.0,10.0,15.1
```

Save as `VarioWinReborn/tests/fixtures/points.csv`. Column names `X`/`Y` are deliberate — these
are two of GDAL's OGR CSV driver's auto-detected geometry column names (documented behavior:
`X`/`Y` or `Longitude`/`Latitude`), so this fixture exercises the real auto-detection path this
plan relies on, not a hint/workaround.

- [ ] **Step 2: Write the failing test**

```cpp
// VarioWinReborn/tests/test_gdal_vector_reader.cpp
#include <QtTest>

#include "vw/io/gdal/vector_reader.hpp"

using vw::io::gdal::readVectorPoints;

class TestGdalVectorReader : public QObject {
    Q_OBJECT
private slots:
    void readsCsvWithAutoDetectedXYColumns() {
        auto table = readVectorPoints("fixtures/points.csv");

        QCOMPARE(table.points.size(), std::size_t(4));
        QVERIFY(qAbs(table.points[0].x - 0.0) < 1e-9);
        QVERIFY(qAbs(table.points[0].y - 0.0) < 1e-9);
        QVERIFY(qAbs(table.points[1].x - 10.0) < 1e-9);

        // "value" must be the ONLY attribute field -- X/Y must NOT leak
        // through as ordinary attributes alongside the geometry (that would
        // silently break "first attribute = the value column" callers like
        // Project::loadVectorFile). This is the exact bug an external review
        // caught: without KEEP_GEOM_COLUMNS=NO, fieldNames would be
        // [X, Y, value] instead of just [value].
        QCOMPARE(table.fieldNames.size(), std::size_t(1));
        QCOMPARE(QString::fromStdString(table.fieldNames[0]), QString("value"));
        QCOMPARE(table.points[0].attributes.size(), std::size_t(1));
        QCOMPARE(QString::fromStdString(table.points[0].attributes[0].first), QString("value"));
        QVERIFY(qAbs(table.points[0].attributes[0].second - 10.5) < 1e-9);
    }

    void readsGeoPackageWrittenByGdalItself() {
        // No pre-made binary fixture needed: create a tiny real GeoPackage
        // using GDAL's own writer, then confirm readVectorPoints reads it
        // back correctly via the exact same code path CSV/SHP use -- this
        // validates the reader against a real, GDAL-authored GeoPackage
        // file, not just a format our own code both wrote and read.
        GDALAllRegister();
        GDALDriver* driver = GetGDALDriverManager()->GetDriverByName("GPKG");
        QVERIFY(driver != nullptr);

        const QString path = QDir::temp().filePath("vw_test_points.gpkg");
        QFile::remove(path); // GPKG creation fails if the file already exists
        GDALDataset* ds = driver->Create(path.toStdString().c_str(), 0, 0, 0, GDT_Unknown, nullptr);
        QVERIFY(ds != nullptr);

        OGRLayer* layer = ds->CreateLayer("points", nullptr, wkbPoint, nullptr);
        QVERIFY(layer != nullptr);
        OGRFieldDefn valueField("value", OFTReal);
        layer->CreateField(&valueField);

        auto addPoint = [&](double x, double y, double v) {
            OGRFeature* feature = OGRFeature::CreateFeature(layer->GetLayerDefn());
            OGRPoint pt(x, y);
            feature->SetGeometry(&pt);
            feature->SetField("value", v);
            layer->CreateFeature(feature);
            OGRFeature::DestroyFeature(feature);
        };
        addPoint(1.0, 2.0, 42.0);
        addPoint(3.0, 4.0, 43.0);
        GDALClose(ds);

        auto table = readVectorPoints(path.toStdString());
        QCOMPARE(table.points.size(), std::size_t(2));
        QVERIFY(qAbs(table.points[0].x - 1.0) < 1e-9);
        QVERIFY(qAbs(table.points[0].y - 2.0) < 1e-9);

        QFile::remove(path);
    }

    void throwsOnMissingFile() {
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, readVectorPoints("fixtures/DOES_NOT_EXIST.csv"));
    }
};

QTEST_APPLESS_MAIN(TestGdalVectorReader)
#include "test_gdal_vector_reader.moc"
```

- [ ] **Step 3: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_gdal_vector_reader`
Expected: FAIL — target/header don't exist yet.

- [ ] **Step 4: Write the header**

```cpp
// VarioWinReborn/src/io/gdal/include/vw/io/gdal/vector_reader.hpp
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace vw::io::gdal {

struct VectorPoint {
    double x = 0.0;
    double y = 0.0;
    std::vector<std::pair<std::string, double>> attributes; // field name -> value
};

struct VectorTable {
    std::vector<std::string> fieldNames; // non-geometry attribute field names
    std::vector<VectorPoint> points;
};

// Reads point features from any GDAL/OGR-supported vector format (Shapefile,
// GeoPackage, or CSV with X/Y or Longitude/Latitude columns -- GDAL's OGR CSV
// driver auto-detects those specific names; arbitrary CSV column naming is
// not supported in this version). Format is auto-detected from the file by
// GDAL, not from the extension by this code. Only Point-geometry features are
// included; non-point features in a mixed-geometry layer are skipped.
// Throws std::runtime_error on open failure or if the layer has no readable
// point features.
VectorTable readVectorPoints(const std::string& path);

} // namespace vw::io::gdal
```

- [ ] **Step 5: Write the implementation**

```cpp
// VarioWinReborn/src/io/gdal/src/vector_reader.cpp
#include "vw/io/gdal/vector_reader.hpp"

#include <gdal_priv.h>
#include <ogrsf_frmts.h>

#include <mutex>
#include <stdexcept>

namespace vw::io::gdal {

namespace {

void ensureGdalRegistered() {
    static std::once_flag flag;
    std::call_once(flag, []() { GDALAllRegister(); });
}

} // namespace

VectorTable readVectorPoints(const std::string& path) {
    ensureGdalRegistered();

    // KEEP_GEOM_COLUMNS=NO: the OGR CSV driver's default is YES, which keeps
    // the auto-detected X/Y (or Longitude/Latitude) columns as ordinary
    // attribute fields IN ADDITION TO synthesizing point geometry from them.
    // Without this, readGeoEas's caller (Project::loadVectorFile, which picks
    // the *first* attribute field as the value column) would silently pick
    // up the X coordinate as the "value" for any CSV loaded this way -- a
    // real bug an external review caught before this code was ever run.
    // Other drivers (Shapefile, GeoPackage) ignore this option; it's a no-op
    // for them since they don't duplicate geometry into attribute fields.
    const char* openOptions[] = {"KEEP_GEOM_COLUMNS=NO", nullptr};
    GDALDataset* dataset = static_cast<GDALDataset*>(
        GDALOpenEx(path.c_str(), GDAL_OF_VECTOR | GDAL_OF_READONLY, nullptr, openOptions,
                   nullptr));
    if (!dataset) {
        throw std::runtime_error("readVectorPoints: could not open file: " + path);
    }

    OGRLayer* layer = dataset->GetLayer(0);
    if (!layer) {
        GDALClose(dataset);
        throw std::runtime_error("readVectorPoints: no layers in file: " + path);
    }

    VectorTable table;
    OGRFeatureDefn* layerDefn = layer->GetLayerDefn();
    const int fieldCount = layerDefn->GetFieldCount();
    for (int i = 0; i < fieldCount; ++i) {
        table.fieldNames.emplace_back(layerDefn->GetFieldDefn(i)->GetNameRef());
    }

    layer->ResetReading();
    for (OGRFeature* feature = layer->GetNextFeature(); feature != nullptr;
         feature = layer->GetNextFeature()) {
        const OGRGeometry* geometry = feature->GetGeometryRef();
        if (geometry && wkbFlatten(geometry->getGeometryType()) == wkbPoint) {
            const auto* point = geometry->toPoint();
            VectorPoint vp;
            vp.x = point->getX();
            vp.y = point->getY();
            for (int i = 0; i < fieldCount; ++i) {
                if (feature->IsFieldSetAndNotNull(i)) {
                    vp.attributes.emplace_back(table.fieldNames[static_cast<std::size_t>(i)],
                                                feature->GetFieldAsDouble(i));
                }
            }
            table.points.push_back(std::move(vp));
        }
        OGRFeature::DestroyFeature(feature);
    }

    GDALClose(dataset);

    if (table.points.empty()) {
        throw std::runtime_error("readVectorPoints: no point features found in: " + path);
    }
    return table;
}

} // namespace vw::io::gdal
```

- [ ] **Step 6: Wire up CMake**

Edit `VarioWinReborn/src/io/gdal/CMakeLists.txt`, add `src/vector_reader.cpp` to the
`add_library` sources.

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_gdal_vector_reader test_gdal_vector_reader.cpp)
target_link_libraries(test_gdal_vector_reader PRIVATE vw_io_gdal Qt6::Test)
add_test(NAME GdalVectorReaderTest COMMAND test_gdal_vector_reader
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

if(WIN32)
    set_tests_properties(GdalVectorReaderTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()
```

The GeoPackage round-trip test uses `QDir`/`QFile` (from `<QtTest>`'s transitive Qt Core include)
and raw GDAL/OGR types (`GDALDriver`, `OGRLayer`, `OGRFeature`, `OGRFieldDefn`, `OGRPoint`) — add
`#include <ogrsf_frmts.h>` and `#include <QDir>`/`#include <QFile>` to the test file's includes
if the brief's snippet above doesn't already show them explicitly (it uses them without a visible
include block — add one).

- [ ] **Step 7: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R GdalVectorReaderTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_gdal_vector_reader && cd build-linux && ctest --output-on-failure -R GdalVectorReaderTest"`
Expected on both: `100% tests passed, 0 tests failed out of 1` (3 QtTest slots).

- [ ] **Step 8: Commit**

```bash
git add VarioWinReborn/src/io/gdal VarioWinReborn/tests
git commit -m "feat(io/gdal): add readVectorPoints for CSV/SHP/GeoPackage via GDAL/OGR"
```

---

## Task 3: Raster I/O (GeoTIFF) and GUI Wiring

**Files:**
- Create: `VarioWinReborn/src/io/gdal/include/vw/io/gdal/raster_io.hpp`
- Create: `VarioWinReborn/src/io/gdal/src/raster_io.cpp`
- Modify: `VarioWinReborn/src/io/gdal/CMakeLists.txt`
- Modify: `VarioWinReborn/src/gui/Project.hpp`
- Modify: `VarioWinReborn/src/gui/Project.cpp`
- Modify: `VarioWinReborn/src/gui/DataTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/DataTabWidget.cpp`
- Modify: `VarioWinReborn/src/gui/GridTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/GridTabWidget.cpp`
- Modify: `VarioWinReborn/src/gui/CMakeLists.txt`
- Test: `VarioWinReborn/tests/test_gdal_raster_io.cpp`
- Modify: `VarioWinReborn/tests/test_project.cpp`
- Modify: `VarioWinReborn/tests/test_grid_tab_widget.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `vw::Grid2D` (Plan 1), `vw::io::gdal::readVectorPoints` (Task 2).
- Produces: `vw::io::gdal::readGeoTiff(const std::string&) -> Grid2D`,
  `vw::io::gdal::writeGeoTiff(const std::string&, const Grid2D&)`; `Project::loadVectorFile(path)
  -> bool` (mirrors `loadGeoEas`'s pattern: replaces the dataset, clears downstream
  declustering/variogram/model state, emits the same three signals — the value column is the
  first attribute field, chosen automatically per this plan's stated scope); a "Load Vector File
  (SHP/GeoPackage/CSV)..." button in `DataTabWidget`; a GeoTIFF option alongside JPG/PNG in
  `GridTabWidget`'s export dialogs.

**Coordinate convention for the GeoTIFF geotransform**: `Grid2D` stores cell *centers*
(`xmin`/`ymin` are the first cell's center, matching Surfer `.GRD`'s node-grid convention — see
Plan 1), while GeoTIFF's geotransform describes the *corner* of the upper-left pixel. Converting
requires a half-cell offset in both axes, and a vertical flip (GeoTIFF rows go north-to-south
from the origin; `Grid2D`'s `iy=0` is south, matching `PixelMapWidget`'s existing display flip
from Plan 4 — same direction of flip, same reasoning, different code path).

- [ ] **Step 1: Write the failing test for raster I/O**

```cpp
// VarioWinReborn/tests/test_gdal_raster_io.cpp
#include <QtTest>
#include <QTemporaryDir>

#include "vw/io/gdal/raster_io.hpp"

using vw::Grid2D;
using vw::io::gdal::readGeoTiff;
using vw::io::gdal::writeGeoTiff;

class TestGdalRasterIO : public QObject {
    Q_OBJECT
private slots:
    void writeThenReadRoundTrips() {
        Grid2D grid(3, 2, 100.0, 200.0, 5.0, 10.0);
        grid.set(0, 0, 1.5);
        grid.set(1, 0, 2.5);
        grid.set(2, 0, 3.5);
        grid.set(0, 1, 4.5);
        grid.set(1, 1, Grid2D::blankValue());
        grid.set(2, 1, 6.5);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("test.tif");

        writeGeoTiff(path.toStdString(), grid);
        auto readBack = readGeoTiff(path.toStdString());

        QCOMPARE(readBack.nx(), std::size_t(3));
        QCOMPARE(readBack.ny(), std::size_t(2));
        QVERIFY(qAbs(readBack.xmin() - 100.0) < 1e-6);
        QVERIFY(qAbs(readBack.ymin() - 200.0) < 1e-6);
        QVERIFY(qAbs(readBack.xsize() - 5.0) < 1e-6);
        QVERIFY(qAbs(readBack.ysize() - 10.0) < 1e-6);
        QVERIFY(qAbs(readBack.at(2, 0) - 3.5) < 1e-5);
        QVERIFY(qAbs(readBack.at(0, 1) - 4.5) < 1e-5);
        QVERIFY(qAbs(readBack.at(1, 1) - Grid2D::blankValue()) < 1e30);
    }

    void throwsOnMissingFile() {
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, readGeoTiff("fixtures/DOES_NOT_EXIST.tif"));
    }
};

QTEST_APPLESS_MAIN(TestGdalRasterIO)
#include "test_gdal_raster_io.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_gdal_raster_io`
Expected: FAIL — target/header don't exist yet.

- [ ] **Step 3: Write the header**

```cpp
// VarioWinReborn/src/io/gdal/include/vw/io/gdal/raster_io.hpp
#pragma once

#include <string>

#include "vw/types/grid2d.hpp"

namespace vw::io::gdal {

// Reads a single-band GeoTIFF into a Grid2D. The raster's NoData value (or
// Grid2D::blankValue() if none is set) maps to Grid2D::blankValue() cells.
// Throws std::runtime_error on open/read failure.
vw::Grid2D readGeoTiff(const std::string& path);

// Writes a Grid2D as a single-band Float64 GeoTIFF, with
// Grid2D::blankValue() cells written as the raster's NoData value.
void writeGeoTiff(const std::string& path, const vw::Grid2D& grid);

} // namespace vw::io::gdal
```

- [ ] **Step 4: Write the implementation**

```cpp
// VarioWinReborn/src/io/gdal/src/raster_io.cpp
#include "vw/io/gdal/raster_io.hpp"

#include <gdal_priv.h>

#include <mutex>
#include <stdexcept>
#include <vector>

namespace vw::io::gdal {

namespace {

void ensureGdalRegistered() {
    static std::once_flag flag;
    std::call_once(flag, []() { GDALAllRegister(); });
}

} // namespace

vw::Grid2D readGeoTiff(const std::string& path) {
    ensureGdalRegistered();

    GDALDataset* dataset =
        static_cast<GDALDataset*>(GDALOpen(path.c_str(), GA_ReadOnly));
    if (!dataset) {
        throw std::runtime_error("readGeoTiff: could not open file: " + path);
    }

    const int nx = dataset->GetRasterXSize();
    const int ny = dataset->GetRasterYSize();
    if (nx < 1 || ny < 1 || dataset->GetRasterCount() < 1) {
        GDALClose(dataset);
        throw std::runtime_error("readGeoTiff: no readable raster band in: " + path);
    }

    double geoTransform[6];
    if (dataset->GetGeoTransform(geoTransform) != CE_None) {
        GDALClose(dataset);
        throw std::runtime_error("readGeoTiff: missing geotransform in: " + path);
    }
    const double pixelWidth = geoTransform[1];
    const double pixelHeight = -geoTransform[5]; // geotransform's [5] is negative for north-up
    // Corner (geotransform origin) -> Grid2D's cell-center convention:
    // half-pixel inward, and Grid2D's ymin is the SOUTH edge's row center,
    // while the geotransform origin is the NORTH edge -- flip needed on read.
    const double xmin = geoTransform[0] + pixelWidth / 2.0;
    const double ymax = geoTransform[3] - pixelHeight / 2.0; // center of the top row

    GDALRasterBand* band = dataset->GetRasterBand(1);
    int hasNoData = 0;
    const double noData = band->GetNoDataValue(&hasNoData);

    std::vector<double> buffer(static_cast<std::size_t>(nx) * static_cast<std::size_t>(ny));
    const CPLErr err = band->RasterIO(GF_Read, 0, 0, nx, ny, buffer.data(), nx, ny, GDT_Float64,
                                       0, 0);
    GDALClose(dataset);
    if (err != CE_None) {
        throw std::runtime_error("readGeoTiff: RasterIO read failed for: " + path);
    }

    const double ymin = ymax - static_cast<double>(ny - 1) * pixelHeight;
    vw::Grid2D grid(static_cast<std::size_t>(nx), static_cast<std::size_t>(ny), xmin, ymin,
                     pixelWidth, pixelHeight);

    for (int row = 0; row < ny; ++row) {
        // GDAL row 0 = north (top); Grid2D iy=0 = south -- flip.
        const std::size_t iy = static_cast<std::size_t>(ny - 1 - row);
        for (int col = 0; col < nx; ++col) {
            const double value = buffer[static_cast<std::size_t>(row) * nx + col];
            if (hasNoData && value == noData) {
                continue; // leave at Grid2D's default blankValue()
            }
            grid.set(static_cast<std::size_t>(col), iy, value);
        }
    }

    return grid;
}

void writeGeoTiff(const std::string& path, const vw::Grid2D& grid) {
    ensureGdalRegistered();

    GDALDriver* driver = GetGDALDriverManager()->GetDriverByName("GTiff");
    if (!driver) {
        throw std::runtime_error("writeGeoTiff: GTiff driver unavailable");
    }

    const int nx = static_cast<int>(grid.nx());
    const int ny = static_cast<int>(grid.ny());
    GDALDataset* dataset =
        driver->Create(path.c_str(), nx, ny, 1, GDT_Float64, nullptr);
    if (!dataset) {
        throw std::runtime_error("writeGeoTiff: could not create file: " + path);
    }

    // Grid2D's cell-center convention -> geotransform's upper-left-CORNER
    // convention: half-pixel outward, and geotransform origin is the NORTH
    // edge while Grid2D's ymin is the south row's center -- flip on write.
    const double originX = grid.xmin() - grid.xsize() / 2.0;
    const double topRowCenterY = grid.ymin() + static_cast<double>(grid.ny() - 1) * grid.ysize();
    const double originY = topRowCenterY + grid.ysize() / 2.0;

    const double geoTransform[6] = {originX, grid.xsize(), 0.0,
                                     originY, 0.0,          -grid.ysize()};
    dataset->SetGeoTransform(const_cast<double*>(geoTransform));

    GDALRasterBand* band = dataset->GetRasterBand(1);
    band->SetNoDataValue(vw::Grid2D::blankValue());

    std::vector<double> buffer(static_cast<std::size_t>(nx) * static_cast<std::size_t>(ny));
    for (int row = 0; row < ny; ++row) {
        const std::size_t iy = static_cast<std::size_t>(ny - 1 - row); // north-to-south write order
        for (int col = 0; col < nx; ++col) {
            buffer[static_cast<std::size_t>(row) * nx + col] =
                grid.at(static_cast<std::size_t>(col), iy);
        }
    }

    const CPLErr err = band->RasterIO(GF_Write, 0, 0, nx, ny, buffer.data(), nx, ny, GDT_Float64,
                                       0, 0);
    GDALClose(dataset);
    if (err != CE_None) {
        throw std::runtime_error("writeGeoTiff: RasterIO write failed for: " + path);
    }
}

} // namespace vw::io::gdal
```

- [ ] **Step 5: Wire up CMake and verify raster I/O alone**

Edit `VarioWinReborn/src/io/gdal/CMakeLists.txt`, add `src/raster_io.cpp` to the `add_library`
sources.

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_gdal_raster_io test_gdal_raster_io.cpp)
target_link_libraries(test_gdal_raster_io PRIVATE vw_io_gdal Qt6::Test)
add_test(NAME GdalRasterIOTest COMMAND test_gdal_raster_io)

if(WIN32)
    set_tests_properties(GdalRasterIOTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()
```

Build and run on both platforms (same commands pattern as prior steps), targeting
`GdalRasterIOTest` only, before moving to GUI wiring — confirm the round-trip test passes on its
own first.

- [ ] **Step 6: Extend `Project` with `loadVectorFile`**

Add to `VarioWinReborn/src/gui/Project.hpp`, near `loadGeoEas`:

```cpp
    // Loads points from a GDAL/OGR-supported vector file (SHP, GeoPackage,
    // or CSV with auto-detected X/Y columns). The value column is the first
    // non-geometry attribute field found (no manual field picker in this
    // version). Returns false (and fills errorMessage if non-null) on
    // failure; on success, behaves exactly like loadGeoEas -- replaces the
    // dataset, resets declusterResult_/variogram_ (NOT model_ -- loadGeoEas
    // doesn't touch it either; a user may want to keep the same model shape
    // across a data reload, per Project.cpp's existing documented rationale).
    bool loadVectorFile(const QString& path, QString* errorMessage = nullptr);
```

Add to `VarioWinReborn/src/gui/Project.cpp` (needs `#include "vw/io/gdal/vector_reader.hpp"`):

```cpp
bool Project::loadVectorFile(const QString& path, QString* errorMessage) {
    vw::io::gdal::VectorTable table;
    try {
        table = vw::io::gdal::readVectorPoints(path.toStdString());
    } catch (const std::exception& e) {
        if (errorMessage) {
            *errorMessage = QString::fromStdString(e.what());
        }
        return false;
    }

    if (table.points.empty() || table.points[0].attributes.empty()) {
        if (errorMessage) {
            *errorMessage = "No usable attribute field found to use as the value column.";
        }
        return false;
    }

    const std::string valueFieldName = table.points[0].attributes[0].first;
    std::vector<vw::DataPoint> points;
    points.reserve(table.points.size());
    for (const auto& p : table.points) {
        double value = 0.0;
        for (const auto& [name, v] : p.attributes) {
            if (name == valueFieldName) {
                value = v;
                break;
            }
        }
        points.push_back(vw::DataPoint{p.x, p.y, {value}, 1.0});
    }

    dataset_ = vw::Dataset({valueFieldName}, points);
    declusterResult_.reset();
    variogram_.reset();

    emit datasetChanged();
    emit declusterChanged();
    emit variogramChanged();
    return true;
}
```

- [ ] **Step 7: Write the failing `Project` test**

Add to `VarioWinReborn/tests/test_project.cpp`, inside `TestProject`:

```cpp
    void loadVectorFileLoadsCsvPoints() {
        Project project;
        const bool ok = project.loadVectorFile("fixtures/points.csv");
        QVERIFY(ok);
        QVERIFY(project.hasDataset());
        QCOMPARE(project.dataset()->pointCount(), std::size_t(4));
        // The loaded variable must be "value", not the X coordinate --
        // regression coverage for the KEEP_GEOM_COLUMNS bug caught in review.
        QCOMPARE(QString::fromStdString(project.dataset()->variableNames()[0]), QString("value"));
        QVERIFY(qAbs(project.dataset()->points()[0].values[0] - 10.5) < 1e-9);
    }

    void loadVectorFileFailsGracefullyOnBadPath() {
        Project project;
        QString error;
        QVERIFY(!project.loadVectorFile("fixtures/DOES_NOT_EXIST.csv", &error));
        QVERIFY(!error.isEmpty());
    }
```

- [ ] **Step 8: Add the GUI buttons**

In `DataTabWidget`, add a `QPushButton* loadVectorButton_` near `browseButton_`, labeled "Load
Vector File (SHP/GeoPackage/CSV)...", connected to a new private slot `browseAndLoadVectorFile()`
that shows `QFileDialog::getOpenFileName` (filter: `"Vector files (*.shp *.gpkg *.csv)"`) and, if
a path is chosen, calls `project_->loadVectorFile(path, &error)` directly (this path has no
column-picker step the way GeoEAS loading does, so it doesn't need the
`openFile`/`confirmLoad` two-step split — call `loadVectorFile` straight from the dialog result),
then `refreshTable()` on success or a status-label error message on failure — read the current
`DataTabWidget.cpp` first and follow its existing button/status-label conventions.

In `GridTabWidget`, extend all three existing export `QFileDialog::getSaveFileName` filter
strings (`browseAndExportLoaded`/`browseAndExportModel`/`browseAndExportExperimental`, currently
`"Images (*.png *.jpg)"`) to also accept `.tif`, and in `exportLoadedGridToImage`/
`exportModelGridToImage`/`exportExperimentalGridToImage`, branch on the path's extension: if it
ends in `.tif`/`.tiff` (case-insensitive), call `vw::io::gdal::writeGeoTiff` instead of
`renderToImage().save(path)` — read the current `GridTabWidget.cpp` first, since all three
export methods share a similar shape and the branch should be added consistently across them
(needs `#include "vw/io/gdal/raster_io.hpp"` and access to the underlying `Grid2D`, which each
of `loadedGrid_`/`modelGrid_`/`experimentalGrid_` already is — export the grid member directly,
not the `PixelMapWidget`'s rendered image, when writing GeoTIFF, since GeoTIFF should carry the
real numeric grid values, not a color-mapped picture).

- [ ] **Step 9: Add a GUI test for the new export path**

Add to `VarioWinReborn/tests/test_grid_tab_widget.cpp`, inside `TestGridTabWidget`:

```cpp
    void exportLoadedGridToGeoTiffWritesRealFile() {
        Project project;
        GridTabWidget widget(&project);
        QVERIFY(widget.loadGrid("fixtures/MODEL.GRD"));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("out.tif");

        QVERIFY(widget.exportLoadedGridToImage(path));
        QVERIFY(QFile::exists(path));
    }
```

(This assumes `exportLoadedGridToImage` is the single method that now branches on extension per
Step 8 — if the implementation instead added separate methods for image vs. GeoTIFF export,
adapt this test to call whichever method actually handles `.tif`, and update this plan's Task 3
"Produces" description to match what was actually built, since that's a legitimate
implementation-detail choice the brief left open.)

- [ ] **Step 10: Wire up remaining CMake and build/test on both platforms**

`vw_gui_widgets` needs `vw_io_gdal` added to its `target_link_libraries` in
`VarioWinReborn/src/gui/CMakeLists.txt`.

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 26` (23 existing + `GdalSmokeTest` +
`GdalVectorReaderTest` + `GdalRasterIOTest` — plus additions to existing `ProjectTest`/
`GridTabWidgetTest`, no further new executables).

- [ ] **Step 11: Commit**

```bash
git add VarioWinReborn/src/io/gdal VarioWinReborn/src/gui VarioWinReborn/tests
git commit -m "feat(io/gdal): add GeoTIFF read/write and wire GDAL vector/raster I/O into the GUI"
```

---

## Self-Review Notes

**Spec coverage:** "modern format bridge (GDAL/OGR)" (spec: CSV/SHP/GeoPackage vector, GeoTIFF
raster) — covered, with the two scope cuts (CSV auto-detected columns only, automatic
first-attribute-field value selection) stated explicitly rather than discovered later.

**Placeholder scan:** none. The half-pixel-offset/vertical-flip geotransform math is derived and
commented, not left as a guess — validated via round-trip (write→read must reproduce the exact
`Grid2D` extent/values), which is the correct validation method given no external GeoTIFF ground
truth exists for this project.

**Type consistency:** `readVectorPoints`'s `VectorTable`/`VectorPoint` (Task 2) consumed by
`Project::loadVectorFile` (Task 3) via the exact field names/types declared. `readGeoTiff`/
`writeGeoTiff`'s `Grid2D` parameter/return matches Plan 1's type exactly.

**Cross-platform:** verified on both Windows and Linux per task, same practice as Plans 6-8.
GDAL 3.12.2 confirmed identical on both platforms (not just "a recent version"), reducing the
chance of format-support or behavior drift between them.

---

**Plan complete and saved to `docs/superpowers/plans/2026-07-22-variowin-reborn-gdal-io.md`.**