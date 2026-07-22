# VarioWin Reborn — Foundation & Core Engine (Plan 1 of N) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Stand up the VarioWinReborn repo's shared core types, legacy GeoEAS/Surfer file I/O,
cell declustering, experimental variogram computation, and variogram model evaluation/GSLIB
export — validated against ground-truth outputs from the original 1996 VARIOWIN binary and
GSLIB Reborn's `declus`, all bundled in this repo.

**Architecture:** Per `docs/superpowers/specs/2026-07-22-variowin-reborn-design.md`: a headless
`src/core`/`src/io` layer with no GUI dependency, built as small static libraries around four
shared types (`Dataset`, `Grid2D`, `ExperimentalVariogram`, `VariogramModel`). This plan covers
those shared types plus the first computational vertical slice. GUI (Tab 1-4), polygonal
declustering, univariate/cross-variogram auto-fit, JPG/PNG export, and the modern GDAL/OGR I/O
bridge are **out of scope for this plan** and will be separate follow-on plans once this
foundation is reviewed and merged — this keeps each plan a size a reviewer (human or agent)
can actually hold in their head, and lets later plans build on real, tested types instead of
assumed ones.

**Tech Stack:** C++20, CMake ≥ 3.24, Qt6 (Core + Test components only — no Widgets/GUI in this
plan), vcpkg toolchain.

**Dependency map (for parallel scheduling) — corrected after fable-model plan review found the
original version wrong (Task 6 was miscategorized as parallel with 8/9/10, when 8/9/10 all
either link `vw_io_legacy` or edit a CMake file Task 6 creates):**
- **Wave 1 (sequential, blocks everything):** Task 1.
- **Wave 2 (parallel once Wave 1 lands; mutually independent):** Tasks 2, 3, 4, 5, 6. Task 6
  (GeoEAS reader) does *not* depend on Task 2's `Dataset` type — it's a standalone raw-table
  parser — so it belongs in this wave, not gated behind Task 2.
- **Wave 3 (parallel once Wave 2 lands):**
  - Task 7 (cell declustering) depends on Task 2 (`Dataset`).
  - Task 8 (experimental variogram computation) depends on Task 2 (`Dataset`), Task 4
    (`ExperimentalVariogram`), **and Task 6** (its test links the `vw_io_legacy` library and
    reads the `PCA.DAT` fixture Task 6 copies in).
  - Task 9 (GSLIB export) depends on Task 5 (`VariogramModel`) **and Task 6** (Task 9 Step 3
    edits `src/io/CMakeLists.txt`, a file Task 6 creates).
  - Task 10 (Surfer `.GRD` reader/writer) depends on Task 3 (`Grid2D`) **and Task 6** (Task 10
    adds a source file to the `vw_io_legacy` library and edits
    `src/io/legacy/CMakeLists.txt`, both owned by Task 6).

**Shared-file coordination note:** within Wave 3, Task 7 and Task 8 both append one line to
`src/core/CMakeLists.txt` (their own `add_subdirectory(...)` call). Those are the *only* two
tasks in this plan that touch that specific file concurrently — if running them as genuinely
parallel subagents (e.g. separate worktrees), serialize just that one-line append between them
(apply whichever finishes first, then the other) rather than letting both write the whole file
independently. Every other file touched by more than one task across this plan is touched by
tasks in different waves, so ordinary wave sequencing already prevents collisions.

## Global Constraints

- C++20 standard (from spec: cpp-dev mode / MyTerrsetImprovement convention).
- Qt6 via the existing vcpkg/Qt install used by MyTerrsetImprovement and GSLIB Reborn.
- Test framework: Qt6::Test (QtTest), matching `C:\Terrset64\tests` convention — not
  GoogleTest/Catch2.
- No GUI, no Widgets, no GDAL dependency in this plan — those arrive in later plans.
- Ground-truth regression testing: wherever the original VARIOWIN binary or GSLIB Reborn's
  `declus` already produced a documented output for bundled sample data, tests assert against
  those real numbers, not synthetic fixtures invented for this plan.
- Portable, no-installer packaging is a later-plan concern (packaging isn't touched here).

---

## Task 1: Project Scaffolding

**Files:**
- Create: `VarioWinReborn/CMakeLists.txt`
- Create: `VarioWinReborn/src/core/vw_types/CMakeLists.txt`
- Create: `VarioWinReborn/src/core/CMakeLists.txt`
- Create: `VarioWinReborn/tests/CMakeLists.txt`
- Create: `VarioWinReborn/tests/smoke_test.cpp`

**Interfaces:**
- Produces: a configurable, buildable CMake project with `ctest` wired up and passing 0
  meaningful assertions (smoke test only). Later tasks add `add_subdirectory` calls and real
  libraries under `src/core/vw_types`.

- [ ] **Step 1: Create the top-level CMakeLists.txt**

```cmake
# VarioWinReborn/CMakeLists.txt
cmake_minimum_required(VERSION 3.24)
project(VarioWinReborn
    VERSION 0.1.0
    DESCRIPTION "Modern reimplementation of VARIOWIN (Pannatier, 1996)"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

find_package(Qt6 REQUIRED COMPONENTS Core Test)

add_subdirectory(src/core)

option(BUILD_TESTS "Build unit tests" ON)
if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
```

- [ ] **Step 2: Create `src/core/CMakeLists.txt`**

```cmake
# VarioWinReborn/src/core/CMakeLists.txt
add_subdirectory(vw_types)
```

- [ ] **Step 3: Create the `vw_types` library skeleton**

```cmake
# VarioWinReborn/src/core/vw_types/CMakeLists.txt
add_library(vw_types STATIC
    # sources added by Tasks 2-5
)
target_include_directories(vw_types PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(vw_types PUBLIC Qt6::Core)
set_target_properties(vw_types PROPERTIES LINKER_LANGUAGE CXX)
```

- [ ] **Step 4: Create `include/vw/types/` placeholder so CMake has a valid include dir**

Create an empty marker file so the directory exists in git (git doesn't track empty dirs):

Create: `VarioWinReborn/src/core/vw_types/include/vw/types/.gitkeep` (empty file).

- [ ] **Step 5: Create the smoke test**

```cpp
// VarioWinReborn/tests/smoke_test.cpp
#include <QtTest>

class SmokeTest : public QObject {
    Q_OBJECT
private slots:
    void buildSucceeded() {
        QVERIFY(true);
    }
};

QTEST_APPLESS_MAIN(SmokeTest)
#include "smoke_test.moc"
```

```cmake
# VarioWinReborn/tests/CMakeLists.txt
add_executable(smoke_test smoke_test.cpp)
target_link_libraries(smoke_test PRIVATE vw_types Qt6::Test)
add_test(NAME SmokeTest COMMAND smoke_test)
```

- [ ] **Step 6: Configure and build**

Run:
```bash
cmake -S VarioWinReborn -B VarioWinReborn/build -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake
cmake --build VarioWinReborn/build
```
Expected: configure succeeds, build succeeds, produces `smoke_test` executable.

- [ ] **Step 7: Run ctest**

Run: `ctest --test-dir VarioWinReborn/build --output-on-failure`
Expected: `100% tests passed, 0 tests failed out of 1`

- [ ] **Step 8: Commit**

```bash
git add VarioWinReborn/CMakeLists.txt VarioWinReborn/src VarioWinReborn/tests
git commit -m "chore: scaffold VarioWinReborn CMake project with smoke test"
```

---

## Task 2: Dataset Type

**Files:**
- Create: `VarioWinReborn/src/core/vw_types/include/vw/types/dataset.hpp`
- Create: `VarioWinReborn/src/core/vw_types/src/dataset.cpp`
- Modify: `VarioWinReborn/src/core/vw_types/CMakeLists.txt`
- Test: `VarioWinReborn/tests/test_dataset.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Produces: `vw::DataPoint { double x, y; std::vector<double> values; double weight; }`,
  `vw::Dataset` with `variableNames()`, `points()`, `variableCount()`, `pointCount()`,
  `setWeights(const std::vector<double>&)`. Consumed by Task 6 (GeoEAS reader), Task 7
  (declustering), Task 8 (variogram computation).

- [ ] **Step 1: Write the failing test**

```cpp
// VarioWinReborn/tests/test_dataset.cpp
#include <QtTest>
#include "vw/types/dataset.hpp"

using vw::DataPoint;
using vw::Dataset;

class TestDataset : public QObject {
    Q_OBJECT
private slots:
    void constructsWithPoints() {
        std::vector<std::string> names{"gold", "silver"};
        std::vector<DataPoint> pts{
            {0.0, 0.0, {0.77, 31.42}, 1.0},
            {10.0, 5.0, {0.30, 24.50}, 1.0},
        };
        Dataset ds(names, pts);

        QCOMPARE(ds.variableCount(), std::size_t(2));
        QCOMPARE(ds.pointCount(), std::size_t(2));
        QCOMPARE(QString::fromStdString(ds.variableNames()[1]), QString("silver"));
        QCOMPARE(ds.points()[1].x, 10.0);
        QCOMPARE(ds.points()[1].values[0], 0.30);
    }

    void defaultWeightIsOne() {
        Dataset ds({"v"}, {{1.0, 1.0, {5.0}, 1.0}});
        QCOMPARE(ds.points()[0].weight, 1.0);
    }

    void setWeightsOverridesPerPoint() {
        Dataset ds({"v"}, {{0, 0, {1.0}, 1.0}, {1, 1, {2.0}, 1.0}});
        ds.setWeights({0.5, 1.5});
        QCOMPARE(ds.points()[0].weight, 0.5);
        QCOMPARE(ds.points()[1].weight, 1.5);
    }

    void setWeightsThrowsOnSizeMismatch() {
        Dataset ds({"v"}, {{0, 0, {1.0}, 1.0}});
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, ds.setWeights({0.5, 1.5}));
    }
};

QTEST_APPLESS_MAIN(TestDataset)
#include "test_dataset.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_dataset`
Expected: FAIL — `vw/types/dataset.hpp` not found (target doesn't exist yet either; this
step fails at the "add the CMake target" level, confirmed by Step 3 wiring it up and
re-running).

- [ ] **Step 3: Write the header**

```cpp
// VarioWinReborn/src/core/vw_types/include/vw/types/dataset.hpp
#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

namespace vw {

struct DataPoint {
    double x = 0.0;
    double y = 0.0;
    std::vector<double> values;
    double weight = 1.0;
};

class Dataset {
public:
    Dataset() = default;
    Dataset(std::vector<std::string> variableNames, std::vector<DataPoint> points);

    const std::vector<std::string>& variableNames() const { return variableNames_; }
    const std::vector<DataPoint>& points() const { return points_; }
    std::vector<DataPoint>& points() { return points_; }

    std::size_t variableCount() const { return variableNames_.size(); }
    std::size_t pointCount() const { return points_.size(); }

    // Throws std::invalid_argument if weights.size() != pointCount().
    void setWeights(const std::vector<double>& weights);

private:
    std::vector<std::string> variableNames_;
    std::vector<DataPoint> points_;
};

} // namespace vw
```

- [ ] **Step 4: Write the implementation**

```cpp
// VarioWinReborn/src/core/vw_types/src/dataset.cpp
#include "vw/types/dataset.hpp"

namespace vw {

Dataset::Dataset(std::vector<std::string> variableNames, std::vector<DataPoint> points)
    : variableNames_(std::move(variableNames)), points_(std::move(points)) {}

void Dataset::setWeights(const std::vector<double>& weights) {
    if (weights.size() != points_.size()) {
        throw std::invalid_argument(
            "Dataset::setWeights: weights.size() must equal pointCount()");
    }
    for (std::size_t i = 0; i < points_.size(); ++i) {
        points_[i].weight = weights[i];
    }
}

} // namespace vw
```

- [ ] **Step 5: Wire up CMake**

Edit `VarioWinReborn/src/core/vw_types/CMakeLists.txt`, replace the `add_library` call:

```cmake
add_library(vw_types STATIC
    src/dataset.cpp
)
```

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_dataset test_dataset.cpp)
target_link_libraries(test_dataset PRIVATE vw_types Qt6::Test)
add_test(NAME DatasetTest COMMAND test_dataset)
```

- [ ] **Step 6: Build and run**

Run:
```bash
cmake --build VarioWinReborn/build
ctest --test-dir VarioWinReborn/build --output-on-failure -R DatasetTest
```
Expected: `100% tests passed, 0 tests failed out of 1`

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/core/vw_types VarioWinReborn/tests
git commit -m "feat(vw_types): add Dataset/DataPoint"
```

---

## Task 3: Grid2D Type

**Files:**
- Create: `VarioWinReborn/src/core/vw_types/include/vw/types/grid2d.hpp`
- Create: `VarioWinReborn/src/core/vw_types/src/grid2d.cpp`
- Modify: `VarioWinReborn/src/core/vw_types/CMakeLists.txt`
- Test: `VarioWinReborn/tests/test_grid2d.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Produces: `vw::Grid2D(nx, ny, xmin, ymin, xsize, ysize)`, `at(ix, iy)`, `set(ix, iy, value)`,
  `blankValue()` (Surfer DSAA's blank-cell sentinel, `1.70141e38`). Consumed by Task 10
  (Surfer `.GRD` reader/writer) and later grid-comparison/export work.

- [ ] **Step 1: Write the failing test**

```cpp
// VarioWinReborn/tests/test_grid2d.cpp
#include <QtTest>
#include "vw/types/grid2d.hpp"

using vw::Grid2D;

class TestGrid2D : public QObject {
    Q_OBJECT
private slots:
    void constructsWithDimensions() {
        Grid2D g(3, 2, -80000.0, -80000.0, 10000.0, 10000.0);
        QCOMPARE(g.nx(), std::size_t(3));
        QCOMPARE(g.ny(), std::size_t(2));
        QCOMPARE(g.xmin(), -80000.0);
        QCOMPARE(g.ysize(), 10000.0);
    }

    void setAndGetRoundTrips() {
        Grid2D g(3, 2, 0.0, 0.0, 1.0, 1.0);
        g.set(2, 1, 42.5);
        QCOMPARE(g.at(2, 1), 42.5);
    }

    void defaultsToBlankValue() {
        Grid2D g(2, 2, 0.0, 0.0, 1.0, 1.0);
        QCOMPARE(g.at(0, 0), Grid2D::blankValue());
    }

    void atThrowsOutOfRange() {
        Grid2D g(2, 2, 0.0, 0.0, 1.0, 1.0);
        QVERIFY_THROWS_EXCEPTION(std::out_of_range, g.at(5, 0));
    }
};

QTEST_APPLESS_MAIN(TestGrid2D)
#include "test_grid2d.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_grid2d`
Expected: FAIL — target doesn't exist yet.

- [ ] **Step 3: Write the header**

```cpp
// VarioWinReborn/src/core/vw_types/include/vw/types/grid2d.hpp
#pragma once

#include <cstddef>
#include <limits>
#include <stdexcept>
#include <vector>

namespace vw {

class Grid2D {
public:
    Grid2D() = default;
    Grid2D(std::size_t nx, std::size_t ny, double xmin, double ymin,
           double xsize, double ysize);

    std::size_t nx() const { return nx_; }
    std::size_t ny() const { return ny_; }
    double xmin() const { return xmin_; }
    double ymin() const { return ymin_; }
    double xsize() const { return xsize_; }
    double ysize() const { return ysize_; }

    // Throws std::out_of_range if ix >= nx() or iy >= ny().
    double at(std::size_t ix, std::size_t iy) const;
    void set(std::size_t ix, std::size_t iy, double value);

    // Surfer DSAA ASCII grid's documented sentinel for a blank/no-data cell.
    static constexpr double blankValue() { return 1.70141e38; }

private:
    std::size_t index(std::size_t ix, std::size_t iy) const;

    std::size_t nx_ = 0;
    std::size_t ny_ = 0;
    double xmin_ = 0.0;
    double ymin_ = 0.0;
    double xsize_ = 0.0;
    double ysize_ = 0.0;
    std::vector<double> values_;
};

} // namespace vw
```

- [ ] **Step 4: Write the implementation**

```cpp
// VarioWinReborn/src/core/vw_types/src/grid2d.cpp
#include "vw/types/grid2d.hpp"

namespace vw {

Grid2D::Grid2D(std::size_t nx, std::size_t ny, double xmin, double ymin,
               double xsize, double ysize)
    : nx_(nx), ny_(ny), xmin_(xmin), ymin_(ymin), xsize_(xsize), ysize_(ysize),
      values_(nx * ny, blankValue()) {}

std::size_t Grid2D::index(std::size_t ix, std::size_t iy) const {
    if (ix >= nx_ || iy >= ny_) {
        throw std::out_of_range("Grid2D: index out of range");
    }
    return iy * nx_ + ix;
}

double Grid2D::at(std::size_t ix, std::size_t iy) const {
    return values_[index(ix, iy)];
}

void Grid2D::set(std::size_t ix, std::size_t iy, double value) {
    values_[index(ix, iy)] = value;
}

} // namespace vw
```

- [ ] **Step 5: Wire up CMake**

Edit `VarioWinReborn/src/core/vw_types/CMakeLists.txt`, add to the `add_library` sources:

```cmake
add_library(vw_types STATIC
    src/dataset.cpp
    src/grid2d.cpp
)
```

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_grid2d test_grid2d.cpp)
target_link_libraries(test_grid2d PRIVATE vw_types Qt6::Test)
add_test(NAME Grid2DTest COMMAND test_grid2d)
```

- [ ] **Step 6: Build and run**

Run:
```bash
cmake --build VarioWinReborn/build
ctest --test-dir VarioWinReborn/build --output-on-failure -R Grid2DTest
```
Expected: `100% tests passed, 0 tests failed out of 1`

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/core/vw_types VarioWinReborn/tests
git commit -m "feat(vw_types): add Grid2D"
```

---

## Task 4: ExperimentalVariogram Type

**Files:**
- Create: `VarioWinReborn/src/core/vw_types/include/vw/types/experimental_variogram.hpp`
- Create: `VarioWinReborn/src/core/vw_types/src/experimental_variogram.cpp`
- Modify: `VarioWinReborn/src/core/vw_types/CMakeLists.txt`
- Test: `VarioWinReborn/tests/test_experimental_variogram.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Produces: `vw::VariogramLagBin { pairCount, meanDistance, variogramValue }`,
  `vw::DirectionalVariogram { directionDeg, lags }` (direction in math convention: 0° = East,
  increasing counterclockwise — see spec's GSLIB angle-conversion note), `vw::ExperimentalVariogram`
  with `directions()` / `addDirection(...)`. Consumed by Task 8 (variogram computation) as its
  output type, and later by Tab 2/3 GUI work.

- [ ] **Step 1: Write the failing test**

```cpp
// VarioWinReborn/tests/test_experimental_variogram.cpp
#include <QtTest>
#include "vw/types/experimental_variogram.hpp"

using vw::DirectionalVariogram;
using vw::ExperimentalVariogram;
using vw::VariogramLagBin;

class TestExperimentalVariogram : public QObject {
    Q_OBJECT
private slots:
    void startsEmpty() {
        ExperimentalVariogram ev;
        QCOMPARE(ev.directions().size(), std::size_t(0));
    }

    void addDirectionAppends() {
        ExperimentalVariogram ev;
        DirectionalVariogram east;
        east.directionDeg = 0.0;
        east.lags.push_back(VariogramLagBin{29, 3103.32, 8077.02});
        ev.addDirection(east);

        DirectionalVariogram north;
        north.directionDeg = 90.0;
        ev.addDirection(north);

        QCOMPARE(ev.directions().size(), std::size_t(2));
        QCOMPARE(ev.directions()[0].directionDeg, 0.0);
        QCOMPARE(ev.directions()[0].lags[0].pairCount, std::size_t(29));
        QCOMPARE(ev.directions()[1].directionDeg, 90.0);
    }
};

QTEST_APPLESS_MAIN(TestExperimentalVariogram)
#include "test_experimental_variogram.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_experimental_variogram`
Expected: FAIL — target doesn't exist yet.

- [ ] **Step 3: Write the header**

```cpp
// VarioWinReborn/src/core/vw_types/include/vw/types/experimental_variogram.hpp
#pragma once

#include <cstddef>
#include <vector>

namespace vw {

struct VariogramLagBin {
    std::size_t pairCount = 0;
    double meanDistance = 0.0;
    double variogramValue = 0.0;
};

struct DirectionalVariogram {
    // Math convention: 0 = East (+X), increasing counterclockwise.
    double directionDeg = 0.0;
    std::vector<VariogramLagBin> lags;
};

class ExperimentalVariogram {
public:
    ExperimentalVariogram() = default;
    explicit ExperimentalVariogram(std::vector<DirectionalVariogram> directions);

    const std::vector<DirectionalVariogram>& directions() const { return directions_; }
    void addDirection(DirectionalVariogram direction);

private:
    std::vector<DirectionalVariogram> directions_;
};

} // namespace vw
```

- [ ] **Step 4: Write the implementation**

```cpp
// VarioWinReborn/src/core/vw_types/src/experimental_variogram.cpp
#include "vw/types/experimental_variogram.hpp"
#include <utility>

namespace vw {

ExperimentalVariogram::ExperimentalVariogram(std::vector<DirectionalVariogram> directions)
    : directions_(std::move(directions)) {}

void ExperimentalVariogram::addDirection(DirectionalVariogram direction) {
    directions_.push_back(std::move(direction));
}

} // namespace vw
```

- [ ] **Step 5: Wire up CMake**

Edit `VarioWinReborn/src/core/vw_types/CMakeLists.txt`, add to the `add_library` sources:

```cmake
add_library(vw_types STATIC
    src/dataset.cpp
    src/grid2d.cpp
    src/experimental_variogram.cpp
)
```

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_experimental_variogram test_experimental_variogram.cpp)
target_link_libraries(test_experimental_variogram PRIVATE vw_types Qt6::Test)
add_test(NAME ExperimentalVariogramTest COMMAND test_experimental_variogram)
```

- [ ] **Step 6: Build and run**

Run:
```bash
cmake --build VarioWinReborn/build
ctest --test-dir VarioWinReborn/build --output-on-failure -R ExperimentalVariogramTest
```
Expected: `100% tests passed, 0 tests failed out of 1`

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/core/vw_types VarioWinReborn/tests
git commit -m "feat(vw_types): add ExperimentalVariogram"
```

---

## Task 5: VariogramModel Type

**Files:**
- Create: `VarioWinReborn/src/core/vw_types/include/vw/types/variogram_model.hpp`
- Create: `VarioWinReborn/src/core/vw_types/src/variogram_model.cpp`
- Modify: `VarioWinReborn/src/core/vw_types/CMakeLists.txt`
- Test: `VarioWinReborn/tests/test_variogram_model.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Produces: `vw::ModelType` enum `{Nugget, Spherical, Exponential, Gaussian, Power}`,
  `vw::gslibModelCode(ModelType)` (throws `std::invalid_argument` for `Nugget`),
  `vw::NestedStructure { type, sill, rangeMajor, rangeMinor, angleDeg }`, `vw::VariogramModel`
  with `nugget()`/`setNugget()`, `structures()`/`addStructure()`/`clearStructures()`, and
  `evaluate(double lag) const` — **isotropic only** in this task (uses `rangeMajor`; ignores
  `rangeMinor`/`angleDeg` — directional/anisotropic evaluation is deferred to the model-fitting
  plan, where it's actually exercised by auto-fit). Consumed by Task 9 (GSLIB export).
- For the `Power` model type, `rangeMajor` holds the exponent (0 < exponent < 2), matching
  GSLIB's own reuse of the `aa` parameter slot for that model — see spec's file-format section.

- [ ] **Step 1: Write the failing test**

```cpp
// VarioWinReborn/tests/test_variogram_model.cpp
#include <QtTest>
#include <cmath>
#include "vw/types/variogram_model.hpp"

using vw::gslibModelCode;
using vw::ModelType;
using vw::NestedStructure;
using vw::VariogramModel;

class TestVariogramModel : public QObject {
    Q_OBJECT
private slots:
    void gslibCodesMatchGslibConvention() {
        QCOMPARE(gslibModelCode(ModelType::Spherical), 1);
        QCOMPARE(gslibModelCode(ModelType::Exponential), 2);
        QCOMPARE(gslibModelCode(ModelType::Gaussian), 3);
        QCOMPARE(gslibModelCode(ModelType::Power), 4);
    }

    void gslibCodeThrowsForNugget() {
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, gslibModelCode(ModelType::Nugget));
    }

    void evaluateIsZeroAtLagZero() {
        VariogramModel m;
        m.setNugget(2.0);
        m.addStructure(NestedStructure{ModelType::Spherical, 10.0, 100.0, 100.0, 0.0});
        QCOMPARE(m.evaluate(0.0), 0.0);
    }

    void evaluateSphericalMatchesHandComputedValue() {
        VariogramModel m;
        m.setNugget(2.0);
        m.addStructure(NestedStructure{ModelType::Spherical, 10.0, 100.0, 100.0, 0.0});
        // h=50: 1.5*(0.5) - 0.5*(0.5)^3 = 0.6875 -> 6.875 sill contribution + 2.0 nugget
        QVERIFY(qAbs(m.evaluate(50.0) - 8.875) < 1e-9);
        // h=150 (beyond range): full sill (10.0) + nugget
        QVERIFY(qAbs(m.evaluate(150.0) - 12.0) < 1e-9);
    }

    void evaluateExponentialMatchesGslibConvention() {
        // GSLIB convention: cova = c*exp(-3h/a), so gamma(h) = c*(1 - exp(-3h/a))
        VariogramModel m;
        m.addStructure(NestedStructure{ModelType::Exponential, 5.0, 60.0, 60.0, 0.0});
        QVERIFY(qAbs(m.evaluate(20.0) - 3.1606027941) < 1e-6);
    }

    void evaluateGaussianMatchesGslibConvention() {
        // GSLIB convention: cova = c*exp(-3*(h/a)^2)
        VariogramModel m;
        m.addStructure(NestedStructure{ModelType::Gaussian, 8.0, 40.0, 40.0, 0.0});
        QVERIFY(qAbs(m.evaluate(20.0) - 4.2210676) < 1e-6);
    }

    void evaluatePowerUsesRangeMajorAsExponent() {
        VariogramModel m;
        m.addStructure(NestedStructure{ModelType::Power, 1.5, 1.2, 1.2, 0.0});
        QVERIFY(qAbs(m.evaluate(10.0) - 23.7733979) < 1e-3);
    }

    void evaluateSumsMultipleStructures() {
        VariogramModel m;
        m.setNugget(1.0);
        m.addStructure(NestedStructure{ModelType::Spherical, 10.0, 100.0, 100.0, 0.0});
        m.addStructure(NestedStructure{ModelType::Spherical, 5.0, 100.0, 100.0, 0.0});
        QVERIFY(qAbs(m.evaluate(150.0) - (1.0 + 10.0 + 5.0)) < 1e-9);
    }
};

QTEST_APPLESS_MAIN(TestVariogramModel)
#include "test_variogram_model.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_variogram_model`
Expected: FAIL — target doesn't exist yet.

- [ ] **Step 3: Write the header**

```cpp
// VarioWinReborn/src/core/vw_types/include/vw/types/variogram_model.hpp
#pragma once

#include <vector>

namespace vw {

enum class ModelType { Nugget, Spherical, Exponential, Gaussian, Power };

// GSLIB structure-type codes: spherical=1, exponential=2, gaussian=3, power=4.
// Throws std::invalid_argument for ModelType::Nugget — nugget is represented by
// VariogramModel::nugget(), not as a nested structure, matching GSLIB's own
// separation of c0 from the (it, cc, ...) structure list.
int gslibModelCode(ModelType type);

struct NestedStructure {
    ModelType type = ModelType::Spherical;
    double sill = 0.0;
    // For Power, rangeMajor holds the exponent (0 < exponent < 2) instead of a
    // distance, matching GSLIB's reuse of the aa parameter slot for that model.
    double rangeMajor = 0.0;
    double rangeMinor = 0.0;
    // Math convention: 0 = East (+X), increasing counterclockwise. Unused by
    // evaluate() in this isotropic-only version.
    double angleDeg = 0.0;
};

class VariogramModel {
public:
    VariogramModel() = default;

    double nugget() const { return nugget_; }
    void setNugget(double value) { nugget_ = value; }

    const std::vector<NestedStructure>& structures() const { return structures_; }
    void addStructure(NestedStructure structure);
    void clearStructures() { structures_.clear(); }

    // Isotropic evaluation only: uses each structure's rangeMajor as the range
    // (Power: as the exponent), ignores rangeMinor/angleDeg.
    double evaluate(double lag) const;

private:
    double nugget_ = 0.0;
    std::vector<NestedStructure> structures_;
};

} // namespace vw
```

- [ ] **Step 4: Write the implementation**

```cpp
// VarioWinReborn/src/core/vw_types/src/variogram_model.cpp
#include "vw/types/variogram_model.hpp"

#include <cmath>
#include <stdexcept>

namespace vw {

int gslibModelCode(ModelType type) {
    switch (type) {
        case ModelType::Spherical:   return 1;
        case ModelType::Exponential: return 2;
        case ModelType::Gaussian:    return 3;
        case ModelType::Power:       return 4;
        case ModelType::Nugget:
            throw std::invalid_argument(
                "gslibModelCode: nugget has no GSLIB structure code; "
                "use VariogramModel::nugget() instead");
    }
    throw std::invalid_argument("gslibModelCode: unrecognized ModelType");
}

namespace {

double evaluateStructure(const NestedStructure& s, double h) {
    if (h <= 0.0) {
        return 0.0;
    }
    switch (s.type) {
        case ModelType::Spherical: {
            if (h >= s.rangeMajor) {
                return s.sill;
            }
            const double hr = h / s.rangeMajor;
            return s.sill * (1.5 * hr - 0.5 * hr * hr * hr);
        }
        case ModelType::Exponential:
            return s.sill * (1.0 - std::exp(-3.0 * h / s.rangeMajor));
        case ModelType::Gaussian: {
            const double hr = h / s.rangeMajor;
            return s.sill * (1.0 - std::exp(-3.0 * hr * hr));
        }
        case ModelType::Power:
            return s.sill * std::pow(h, s.rangeMajor);
        case ModelType::Nugget:
            return 0.0;
    }
    return 0.0;
}

} // namespace

void VariogramModel::addStructure(NestedStructure structure) {
    structures_.push_back(structure);
}

double VariogramModel::evaluate(double lag) const {
    if (lag <= 0.0) {
        return 0.0;
    }
    double total = nugget_;
    for (const auto& s : structures_) {
        total += evaluateStructure(s, lag);
    }
    return total;
}

} // namespace vw
```

- [ ] **Step 5: Wire up CMake**

Edit `VarioWinReborn/src/core/vw_types/CMakeLists.txt`, add to the `add_library` sources:

```cmake
add_library(vw_types STATIC
    src/dataset.cpp
    src/grid2d.cpp
    src/experimental_variogram.cpp
    src/variogram_model.cpp
)
```

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_variogram_model test_variogram_model.cpp)
target_link_libraries(test_variogram_model PRIVATE vw_types Qt6::Test)
add_test(NAME VariogramModelTest COMMAND test_variogram_model)
```

- [ ] **Step 6: Build and run**

Run:
```bash
cmake --build VarioWinReborn/build
ctest --test-dir VarioWinReborn/build --output-on-failure -R VariogramModelTest
```
Expected: `100% tests passed, 0 tests failed out of 1`

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/core/vw_types VarioWinReborn/tests
git commit -m "feat(vw_types): add VariogramModel with isotropic evaluate()"
```

---

## Task 6: GeoEAS `.DAT` Reader

**Files:**
- Create: `VarioWinReborn/src/io/legacy/CMakeLists.txt`
- Modify: `VarioWinReborn/src/io/CMakeLists.txt` (create if absent, per Step 1)
- Create: `VarioWinReborn/src/io/legacy/include/vw/io/legacy/geoeas_reader.hpp`
- Create: `VarioWinReborn/src/io/legacy/src/geoeas_reader.cpp`
- Modify: `VarioWinReborn/CMakeLists.txt`
- Test: `VarioWinReborn/tests/test_geoeas_reader.cpp`
- Test fixtures: `VarioWinReborn/tests/fixtures/PCA.DAT`, `VarioWinReborn/tests/fixtures/GOSSAN.DAT`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: nothing from other Task-6-10 siblings; standalone parser.
- Produces: `vw::io::GeoEasTable { title, variableNames, rows }` and
  `vw::io::readGeoEas(const std::string& path) -> GeoEasTable` (throws `std::runtime_error`
  with a descriptive message on malformed input). This is the raw-table reader; mapping chosen
  columns into a `vw::Dataset` (x/y/value column selection) is GUI-driven and belongs to the
  Tab 1 plan, not here.

The GeoEAS format (confirmed directly from `ZZ_Dos/ATI_OK/PCA.dat` and
`ZZ_Dos/VARIOWIN/GOSSAN.DAT`, both plain ASCII, CRLF line endings): line 1 = title (kept
verbatim, not parsed); line 2 = variable count `N` (leading/trailing whitespace ignored); next
`N` lines = one variable name per line, kept verbatim (these can contain trailing free-text
commentary, as seen in `EXAMPLE.DAT` — GSLIB-family readers never parse beyond first line
boundary here, so neither do we); remaining lines = whitespace-separated numeric rows, exactly
`N` values each. Blank lines anywhere in the data section are skipped (VARIOWIN's own changelog
notes support for "empty lines at the end of the file").

- [ ] **Step 1: Copy the fixture files**

```bash
mkdir -p VarioWinReborn/tests/fixtures
cp "ZZ_Dos/ATI_OK/PCA.dat" VarioWinReborn/tests/fixtures/PCA.DAT
cp "ZZ_Dos/VARIOWIN/GOSSAN.DAT" VarioWinReborn/tests/fixtures/GOSSAN.DAT
```

- [ ] **Step 2: Write the failing test**

```cpp
// VarioWinReborn/tests/test_geoeas_reader.cpp
#include <QtTest>
#include "vw/io/legacy/geoeas_reader.hpp"

using vw::io::readGeoEas;

class TestGeoEasReader : public QObject {
    Q_OBJECT
private slots:
    void readsPcaDatHeaderAndRowCount() {
        auto table = readGeoEas("fixtures/PCA.DAT");
        QCOMPARE(QString::fromStdString(table.title), QString("DATA PCA SCORES SZURT"));
        QCOMPARE(table.variableNames.size(), std::size_t(8));
        QCOMPARE(QString::fromStdString(table.variableNames[0]), QString("ID"));
        QCOMPARE(QString::fromStdString(table.variableNames[2]), QString("EEOVY"));
        QCOMPARE(QString::fromStdString(table.variableNames[3]), QString("X1"));
        QCOMPARE(table.rows.size(), std::size_t(207));
    }

    void readsPcaDatFirstAndLastRowValues() {
        auto table = readGeoEas("fixtures/PCA.DAT");
        const auto& first = table.rows.front();
        const auto& last = table.rows.back();
        QCOMPARE(first.size(), std::size_t(8));
        QVERIFY(qAbs(first[0] - 2284.0) < 1e-9);
        QVERIFY(qAbs(first[1] - 158150.0) < 1e-9);
        QVERIFY(qAbs(first[3] - (-38.101738671607)) < 1e-9);
        QVERIFY(qAbs(last[0] - 4563.0) < 1e-9);
        QVERIFY(qAbs(last[3] - (-22.003409000478)) < 1e-9);
    }

    void readsGossanDatRowCount() {
        auto table = readGeoEas("fixtures/GOSSAN.DAT");
        QCOMPARE(table.variableNames.size(), std::size_t(7));
        QCOMPARE(QString::fromStdString(table.variableNames[0]), QString("sample"));
        QCOMPARE(table.rows.size(), std::size_t(546));
        QVERIFY(qAbs(table.rows.front()[0] - 577.0) < 1e-9);
        QVERIFY(qAbs(table.rows.back()[0] - 93.0) < 1e-9);
    }

    void throwsOnMissingFile() {
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, readGeoEas("fixtures/DOES_NOT_EXIST.DAT"));
    }
};

QTEST_APPLESS_MAIN(TestGeoEasReader)
#include "test_geoeas_reader.moc"
```

- [ ] **Step 3: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_geoeas_reader`
Expected: FAIL — target/library don't exist yet.

- [ ] **Step 4: Create `src/io/CMakeLists.txt`**

```cmake
# VarioWinReborn/src/io/CMakeLists.txt
add_subdirectory(legacy)
```

Add `add_subdirectory(src/io)` to `VarioWinReborn/CMakeLists.txt` right after the existing
`add_subdirectory(src/core)` line.

- [ ] **Step 5: Write the header**

```cpp
// VarioWinReborn/src/io/legacy/include/vw/io/legacy/geoeas_reader.hpp
#pragma once

#include <string>
#include <vector>

namespace vw::io {

struct GeoEasTable {
    std::string title;
    std::vector<std::string> variableNames;
    std::vector<std::vector<double>> rows;
};

// Throws std::runtime_error (with a message identifying the file path and the
// specific problem) if the file can't be opened, the variable-count line isn't
// a valid integer, or any data row doesn't have exactly variableNames.size()
// whitespace-separated numeric tokens.
GeoEasTable readGeoEas(const std::string& path);

} // namespace vw::io
```

- [ ] **Step 6: Write the implementation**

```cpp
// VarioWinReborn/src/io/legacy/src/geoeas_reader.cpp
#include "vw/io/legacy/geoeas_reader.hpp"

#include <fstream>
#include <sstream>
#include <stdexcept>

namespace vw::io {

namespace {

std::string trimTrailing(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n')) {
        s.pop_back();
    }
    return s;
}

bool isBlank(const std::string& s) {
    for (char c : s) {
        if (!std::isspace(static_cast<unsigned char>(c))) {
            return false;
        }
    }
    return true;
}

} // namespace

GeoEasTable readGeoEas(const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        throw std::runtime_error("readGeoEas: could not open file: " + path);
    }

    GeoEasTable table;
    std::string line;

    if (!std::getline(in, line)) {
        throw std::runtime_error("readGeoEas: file is empty: " + path);
    }
    table.title = trimTrailing(line);

    if (!std::getline(in, line)) {
        throw std::runtime_error("readGeoEas: missing variable-count line: " + path);
    }
    line = trimTrailing(line);
    int varCount = 0;
    try {
        varCount = std::stoi(line);
    } catch (const std::exception&) {
        throw std::runtime_error(
            "readGeoEas: variable-count line is not an integer ('" + line + "'): " + path);
    }
    if (varCount <= 0) {
        throw std::runtime_error("readGeoEas: variable count must be positive: " + path);
    }

    table.variableNames.reserve(static_cast<std::size_t>(varCount));
    for (int i = 0; i < varCount; ++i) {
        if (!std::getline(in, line)) {
            throw std::runtime_error("readGeoEas: missing variable name line " +
                                      std::to_string(i + 1) + ": " + path);
        }
        table.variableNames.push_back(trimTrailing(line));
    }

    while (std::getline(in, line)) {
        line = trimTrailing(line);
        if (isBlank(line)) {
            continue;
        }
        std::istringstream tokens(line);
        std::vector<double> row;
        row.reserve(static_cast<std::size_t>(varCount));
        double value = 0.0;
        while (tokens >> value) {
            row.push_back(value);
        }
        if (row.size() != static_cast<std::size_t>(varCount)) {
            throw std::runtime_error(
                "readGeoEas: data row has " + std::to_string(row.size()) +
                " values, expected " + std::to_string(varCount) + ": " + path +
                " (line: '" + line + "')");
        }
        table.rows.push_back(std::move(row));
    }

    return table;
}

} // namespace vw::io
```

- [ ] **Step 7: Wire up CMake**

```cmake
# VarioWinReborn/src/io/legacy/CMakeLists.txt
add_library(vw_io_legacy STATIC
    src/geoeas_reader.cpp
)
target_include_directories(vw_io_legacy PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(vw_io_legacy PUBLIC Qt6::Core)
```

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_geoeas_reader test_geoeas_reader.cpp)
target_link_libraries(test_geoeas_reader PRIVATE vw_io_legacy Qt6::Test)
add_test(NAME GeoEasReaderTest COMMAND test_geoeas_reader
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
```

The `WORKING_DIRECTORY` setting is what makes the test's relative `"fixtures/PCA.DAT"` paths
resolve regardless of the build's output directory.

- [ ] **Step 8: Build and run**

Run:
```bash
cmake --build VarioWinReborn/build
ctest --test-dir VarioWinReborn/build --output-on-failure -R GeoEasReaderTest
```
Expected: `100% tests passed, 0 tests failed out of 1`

- [ ] **Step 9: Commit**

```bash
git add VarioWinReborn/src/io VarioWinReborn/CMakeLists.txt VarioWinReborn/tests
git commit -m "feat(io/legacy): add GeoEAS .DAT reader"
```

---

## Task 7: Cell Declustering

**Files:**
- Create: `VarioWinReborn/src/core/vw_geometry/CMakeLists.txt`
- Modify: `VarioWinReborn/src/core/CMakeLists.txt`
- Create: `VarioWinReborn/src/core/vw_geometry/include/vw/geometry/cell_declustering.hpp`
- Create: `VarioWinReborn/src/core/vw_geometry/src/cell_declustering.cpp`
- Test: `VarioWinReborn/tests/test_cell_declustering.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `vw::Dataset`, `vw::DataPoint` (Task 2).
- Produces: `vw::geometry::cellWeightsForSize(points, cellSizeX, cellSizeY, numOffsets) ->
  std::vector<double>` (unnormalized per-point weights for one cell size, summed over offset
  replicates — this is the piece unit-tested bit-for-bit below) and
  `vw::geometry::declusterCell(const Dataset&, int variableIndex, const CellDeclusterParams&) ->
  CellDeclusterResult` (the full search-over-cell-sizes driver, producing final weights
  rescaled to sum to N plus the cell-size-vs-declustered-mean curve).

This is a direct, deterministic port of GSLIB Reborn's `declus.f`
(`C:\Codename_EpicFury\gslib2_opt\declus\declus.f`) — confirmed by reading its offset and
weight-accumulation logic (lines ~264-360): origin offsets are **not random**, they're fixed
fractional shifts (`xo = xo1 - (kp-1)*xfac`), which makes the algorithm exactly reproducible
without needing to match GSLIB's RNG.

- [ ] **Step 1: Write the failing test, using a hand-traced example matching declus.f exactly**

```cpp
// VarioWinReborn/tests/test_cell_declustering.cpp
#include <QtTest>
#include "vw/geometry/cell_declustering.hpp"
#include "vw/types/dataset.hpp"

using vw::Dataset;
using vw::geometry::cellWeightsForSize;
using vw::geometry::declusterCell;
using vw::geometry::CellDeclusterParams;

class TestCellDeclustering : public QObject {
    Q_OBJECT
private slots:
    // Hand-traced against declus.f's exact deterministic algorithm:
    // points A(0,0), B(0,1) share one 3x3 cell (2 points); C(5,5), D(5,6) each
    // land in their own cell. With cellSize=3, numOffsets=1:
    //   sumw (offset) = 1/2 + 1/2 + 1/1 + 1/1 = 3 (= number of occupied cells)
    //   wt(A) = wt(B) = (1/2) * (1/3) = 1/6
    //   wt(C) = wt(D) = (1/1) * (1/3) = 1/3
    void cellWeightsForSizeMatchesHandTracedExample() {
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {0.0, 1.0, {1.0}, 1.0},
            {5.0, 5.0, {1.0}, 1.0},
            {5.0, 6.0, {1.0}, 1.0},
        });

        auto weights = cellWeightsForSize(ds.points(), 3.0, 3.0, 1);

        QCOMPARE(weights.size(), std::size_t(4));
        QVERIFY(qAbs(weights[0] - (1.0 / 6.0)) < 1e-9);
        QVERIFY(qAbs(weights[1] - (1.0 / 6.0)) < 1e-9);
        QVERIFY(qAbs(weights[2] - (1.0 / 3.0)) < 1e-9);
        QVERIFY(qAbs(weights[3] - (1.0 / 3.0)) < 1e-9);
    }

    void declusterCellNormalizesWeightsToSumN() {
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {0.0, 1.0, {1.0}, 1.0},
            {5.0, 5.0, {1.0}, 1.0},
            {5.0, 6.0, {1.0}, 1.0},
        });

        CellDeclusterParams params;
        params.numCellSizes = 1;
        params.minCellSize = 3.0;
        params.maxCellSize = 3.0;
        params.numOffsets = 1;
        params.anisotropyY = 1.0;
        params.minimize = true;

        auto result = declusterCell(ds, 0, params);

        QCOMPARE(result.weights.size(), std::size_t(4));
        double sum = 0.0;
        for (double w : result.weights) sum += w;
        QVERIFY(qAbs(sum - 4.0) < 1e-9);
        // Un-normalized 1/6,1/6,1/3,1/3 (sum=1) rescaled by facto=4/1=4:
        QVERIFY(qAbs(result.weights[0] - (2.0 / 3.0)) < 1e-9);
        QVERIFY(qAbs(result.weights[2] - (4.0 / 3.0)) < 1e-9);
    }

    void declusterCellPicksMinimizingCellSize() {
        // Two candidate cell sizes; construct values so the declustered mean is
        // lower at the second candidate, with minimize=true it must be chosen.
        Dataset ds({"v"}, {
            {0.0, 0.0, {10.0}, 1.0},
            {0.0, 1.0, {10.0}, 1.0},
            {5.0, 5.0, {0.0}, 1.0},
            {5.0, 6.0, {0.0}, 1.0},
        });

        CellDeclusterParams params;
        params.numCellSizes = 1;
        params.minCellSize = 3.0;
        params.maxCellSize = 30.0; // second candidate puts all 4 points in 1 cell
        params.numOffsets = 1;
        params.anisotropyY = 1.0;
        params.minimize = true;

        auto result = declusterCell(ds, 0, params);

        // At cellSize=3: A,B share a cell (weight 1/6 each), C,D share a cell
        // (weight 1/3 each) -> weighted mean = (1/6*10+1/6*10+1/3*0+1/3*0)/1 = 3.333
        // At cellSize=30: all 4 in one cell, equal weights -> mean = (10+10+0+0)/4 = 5.0
        // Minimizing picks cellSize=3, so declusteredMean should be ~3.333, not 5.0.
        QVERIFY(qAbs(result.declusteredMean - (10.0 / 3.0)) < 1e-6);
        QCOMPARE(result.curve.size(), std::size_t(2));
    }
};

QTEST_APPLESS_MAIN(TestCellDeclustering)
#include "test_cell_declustering.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_cell_declustering`
Expected: FAIL — target/library don't exist yet.

- [ ] **Step 3: Create `src/core/vw_geometry` and wire it into the parent CMakeLists**

Add `add_subdirectory(vw_geometry)` to `VarioWinReborn/src/core/CMakeLists.txt`.

```cmake
# VarioWinReborn/src/core/vw_geometry/CMakeLists.txt
add_library(vw_geometry STATIC
    src/cell_declustering.cpp
)
target_include_directories(vw_geometry PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(vw_geometry PUBLIC vw_types)
```

- [ ] **Step 4: Write the header**

```cpp
// VarioWinReborn/src/core/vw_geometry/include/vw/geometry/cell_declustering.hpp
#pragma once

#include <cstddef>
#include <utility>
#include <vector>

#include "vw/types/dataset.hpp"

namespace vw::geometry {

// Returns one unnormalized weight per point in `points`, summed over
// `numOffsets` deterministic origin-offset replicates, for a single cell size
// (cellSizeX by cellSizeY). Direct port of declus.f's per-cell-size inner loop.
std::vector<double> cellWeightsForSize(const std::vector<DataPoint>& points,
                                        double cellSizeX, double cellSizeY,
                                        int numOffsets);

struct CellDeclusterParams {
    int numCellSizes = 10;   // GSLIB's "ncell": grid has numCellSizes+1 candidate sizes
    double minCellSize = 1.0;
    double maxCellSize = 10.0;
    int numOffsets = 4;
    double anisotropyY = 1.0; // ycs = anisotropyY * cellSizeX
    bool minimize = true;     // true: pick cell size minimizing declustered mean
};

struct CellDeclusterResult {
    std::vector<double> weights;    // final weights, rescaled to sum to N
    double bestCellSize = 0.0;
    double declusteredMean = 0.0;
    std::vector<std::pair<double, double>> curve; // (cellSize, declusteredMean) per candidate
};

CellDeclusterResult declusterCell(const Dataset& dataset, int variableIndex,
                                   const CellDeclusterParams& params);

} // namespace vw::geometry
```

- [ ] **Step 5: Write the implementation**

```cpp
// VarioWinReborn/src/core/vw_geometry/src/cell_declustering.cpp
#include "vw/geometry/cell_declustering.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

namespace vw::geometry {

std::vector<double> cellWeightsForSize(const std::vector<DataPoint>& points,
                                        double cellSizeX, double cellSizeY,
                                        int numOffsets) {
    const std::size_t n = points.size();
    std::vector<double> weights(n, 0.0);
    if (n == 0 || cellSizeX <= 0.0 || cellSizeY <= 0.0 || numOffsets <= 0) {
        return weights;
    }

    double xmin = std::numeric_limits<double>::max();
    double ymin = std::numeric_limits<double>::max();
    double xmax = std::numeric_limits<double>::lowest();
    double ymax = std::numeric_limits<double>::lowest();
    for (const auto& p : points) {
        xmin = std::min(xmin, p.x);
        ymin = std::min(ymin, p.y);
        xmax = std::max(xmax, p.x);
        ymax = std::max(ymax, p.y);
    }

    const double xo1 = xmin - 0.01;
    const double yo1 = ymin - 0.01;
    const double xfac = std::min(cellSizeX / numOffsets,
                                  0.5 * std::max(xmax - xmin, 1e-9));
    const double yfac = std::min(cellSizeY / numOffsets,
                                  0.5 * std::max(ymax - ymin, 1e-9));

    for (int kp = 1; kp <= numOffsets; ++kp) {
        const double xo = xo1 - (kp - 1) * xfac;
        const double yo = yo1 - (kp - 1) * yfac;

        std::vector<long long> cellOf(n);
        std::map<long long, int> countInCell;
        for (std::size_t i = 0; i < n; ++i) {
            const long long icx = static_cast<long long>((points[i].x - xo) / cellSizeX);
            const long long icy = static_cast<long long>((points[i].y - yo) / cellSizeY);
            // Pack (icx, icy) into one key; offset by a large constant so
            // negative indices (shouldn't occur given xo1 < xmin) stay ordered.
            const long long key = (icx << 32) ^ (icy & 0xffffffffLL);
            cellOf[i] = key;
            countInCell[key] += 1;
        }

        double sumInvCount = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            sumInvCount += 1.0 / countInCell[cellOf[i]];
        }
        const double normalizer = 1.0 / sumInvCount;

        for (std::size_t i = 0; i < n; ++i) {
            weights[i] += (1.0 / countInCell[cellOf[i]]) * normalizer;
        }
    }

    return weights;
}

CellDeclusterResult declusterCell(const Dataset& dataset, int variableIndex,
                                   const CellDeclusterParams& params) {
    const auto& points = dataset.points();
    const std::size_t n = points.size();

    CellDeclusterResult result;
    result.weights.assign(n, 1.0);
    if (n == 0) {
        return result;
    }

    const double xinc = (params.numCellSizes > 0)
        ? (params.maxCellSize - params.minCellSize) / params.numCellSizes
        : 0.0;

    double bestMean = params.minimize ? std::numeric_limits<double>::max()
                                       : std::numeric_limits<double>::lowest();
    std::vector<double> bestWeights;
    double bestSize = params.minCellSize;

    double cellSizeX = params.minCellSize - xinc;
    for (int lp = 0; lp <= params.numCellSizes; ++lp) {
        cellSizeX += xinc;
        const double cellSizeY = params.anisotropyY * cellSizeX;
        if (cellSizeX <= 0.0) {
            continue;
        }

        auto weights = cellWeightsForSize(points, cellSizeX, cellSizeY, params.numOffsets);

        double sumW = 0.0, sumWV = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            sumW += weights[i];
            sumWV += weights[i] * points[i].values[static_cast<std::size_t>(variableIndex)];
        }
        const double mean = (sumW > 0.0) ? (sumWV / sumW) : 0.0;
        result.curve.emplace_back(cellSizeX, mean);

        const bool better = params.minimize ? (mean < bestMean) : (mean > bestMean);
        if (better || params.numCellSizes == 0) {
            bestMean = mean;
            bestWeights = weights;
            bestSize = cellSizeX;
        }
    }

    double sumBest = 0.0;
    for (double w : bestWeights) sumBest += w;
    const double facto = (sumBest > 0.0) ? (static_cast<double>(n) / sumBest) : 1.0;

    result.weights.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        result.weights[i] = bestWeights[i] * facto;
    }
    result.bestCellSize = bestSize;
    result.declusteredMean = bestMean;
    return result;
}

} // namespace vw::geometry
```

- [ ] **Step 6: Wire up the test target**

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_cell_declustering test_cell_declustering.cpp)
target_link_libraries(test_cell_declustering PRIVATE vw_geometry Qt6::Test)
add_test(NAME CellDeclusteringTest COMMAND test_cell_declustering)
```

- [ ] **Step 7: Build and run**

Run:
```bash
cmake --build VarioWinReborn/build
ctest --test-dir VarioWinReborn/build --output-on-failure -R CellDeclusteringTest
```
Expected: `100% tests passed, 0 tests failed out of 3`

If `cellWeightsForSizeMatchesHandTracedExample` fails, re-check the cell-index formula against
`declus.f` lines ~264-333 before touching the test — the test values were traced by hand from
that exact source, not guessed.

- [ ] **Step 8: Commit**

```bash
git add VarioWinReborn/src/core/vw_geometry VarioWinReborn/src/core/CMakeLists.txt VarioWinReborn/tests
git commit -m "feat(vw_geometry): add cell declustering ported from GSLIB Reborn declus.f"
```

---

## Task 8: Experimental Variogram Computation

**Files:**
- Create: `VarioWinReborn/src/core/vw_variogram/CMakeLists.txt`
- Modify: `VarioWinReborn/src/core/CMakeLists.txt`
- Create: `VarioWinReborn/src/core/vw_variogram/include/vw/variogram/experimental_variogram.hpp`
- Create: `VarioWinReborn/src/core/vw_variogram/src/experimental_variogram.cpp`
- Test: `VarioWinReborn/tests/test_variogram_computation.cpp`
- Test fixture: `VarioWinReborn/tests/fixtures/X1.VAR` (reference output, read by the test as
  plain text — not parsed by production code, just used to hardcode expected values)
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `vw::Dataset`/`vw::DataPoint` (Task 2), `vw::ExperimentalVariogram`/
  `vw::DirectionalVariogram`/`vw::VariogramLagBin` (Task 4), and the `vw_io_legacy` library +
  `fixtures/PCA.DAT` from Task 6 (the test loads real data through `readGeoEas`, not a fabricated
  fixture) — this task belongs in Wave 3, scheduled after Task 6 lands.
- Produces: `vw::variogram::DirectionalParams { directionDeg, angleToleranceDeg }`,
  `vw::variogram::ComputeParams { lagSpacing, lagTolerance, numLags, directions }`,
  `vw::variogram::computeExperimentalVariogram(const Dataset&, int variableIndex,
  const ComputeParams&) -> ExperimentalVariogram`.

**Ground truth and a documented gap:** `ZZ_Dos/ATI_OK/X1.VAR` is the original VARIOWIN's real
output for `PCA.dat`'s `X1` column (using `EOVX`/`EEOVY` as coordinates), computed at
`Direction: 0` / `Direction: 90`, `Angular tolerance: 22.5`. The binning convention below
matches GSLIB Reborn's `gamv.f` exactly (`C:\Codename_EpicFury\gslib2_opt\gamv\gamv.f`,
confirmed by reading its lag-assignment code): bin `k` covers `h` in
`[k*lagSpacing - lagTolerance, k*lagSpacing + lagTolerance]`, default `lagTolerance =
lagSpacing/2`. **What's not documented anywhere in the archive is VARIOWIN's exact
`lagSpacing` value.** It's estimated here at `8277.0` from a linear regression through
`X1.VAR`'s `Mean |h|` column for lags 1-10 (computed directly from the bundled file; see Step
1) — a real derived number, not a guess, but not a confirmed exact parameter either. Step 6
below assigns realistic tolerances given that uncertainty and Step 7 is an explicit
calibration step if the first attempt doesn't land closer.

- [ ] **Step 1: Copy the fixture and write the failing test**

```bash
cp "ZZ_Dos/ATI_OK/X1.VAR" VarioWinReborn/tests/fixtures/X1.VAR
```

```cpp
// VarioWinReborn/tests/test_variogram_computation.cpp
#include <QtTest>
#include <fstream>
#include <sstream>

#include "vw/io/legacy/geoeas_reader.hpp"
#include "vw/types/dataset.hpp"
#include "vw/variogram/experimental_variogram.hpp"

using vw::DataPoint;
using vw::Dataset;
using vw::io::readGeoEas;
using vw::variogram::ComputeParams;
using vw::variogram::computeExperimentalVariogram;
using vw::variogram::DirectionalParams;

namespace {

// Builds a Dataset from PCA.DAT using EOVX (col 1), EEOVY (col 2) as coordinates
// and X1 (col 3) as the single variable. This column-selection glue is test-only
// scaffolding; the real GUI-driven column picker belongs to the Tab 1 plan.
Dataset loadPcaAsX1Dataset() {
    auto table = readGeoEas("fixtures/PCA.DAT");
    std::vector<DataPoint> points;
    points.reserve(table.rows.size());
    for (const auto& row : table.rows) {
        points.push_back(DataPoint{row[1], row[2], {row[3]}, 1.0});
    }
    return Dataset({"X1"}, points);
}

}

class TestVariogramComputation : public QObject {
    Q_OBJECT
private slots:
    void matchesX1VarPairCountsAtDirectionZero() {
        auto ds = loadPcaAsX1Dataset();

        ComputeParams params;
        params.lagSpacing = 8277.0;
        params.numLags = 11;
        params.directions = {DirectionalParams{0.0, 22.5}};

        auto result = computeExperimentalVariogram(ds, 0, params);

        QCOMPARE(result.directions().size(), std::size_t(1));
        const auto& lags = result.directions()[0].lags;
        QCOMPARE(lags.size(), std::size_t(11));

        // From X1.VAR, Direction: 0 (NPairs column). Exact match is the strong
        // signal this binning is correct; a small consistent offset across all
        // bins points at lagSpacing needing recalibration (see Step 7), not a
        // logic bug.
        const std::vector<std::size_t> expectedPairCounts = {
            29, 256, 400, 530, 615, 574, 599, 475, 270, 162, 77};
        for (std::size_t k = 0; k < expectedPairCounts.size(); ++k) {
            QCOMPARE(lags[k].pairCount, expectedPairCounts[k]);
        }
    }

    void matchesX1VarVariogramValuesWithinTolerance() {
        auto ds = loadPcaAsX1Dataset();

        ComputeParams params;
        params.lagSpacing = 8277.0;
        params.numLags = 11;
        params.directions = {DirectionalParams{0.0, 22.5}};

        auto result = computeExperimentalVariogram(ds, 0, params);
        const auto& lags = result.directions()[0].lags;

        // From X1.VAR, Direction: 0 (Variogram column). 2% relative tolerance:
        // if pair counts match exactly (previous test), values should be exact;
        // this test tolerates the case where lagSpacing calibration (Step 7) is
        // still in progress and pair counts are close-but-not-exact.
        const std::vector<double> expectedVariogram = {
            8077.02, 11451.6, 9292.25, 9249.86, 13380.7,
            17577.3, 16259.6, 15989.8, 22922.9, 23253.9, 17502.6};
        for (std::size_t k = 0; k < expectedVariogram.size(); ++k) {
            const double tolerance = 0.02 * std::abs(expectedVariogram[k]);
            QVERIFY(qAbs(lags[k].variogramValue - expectedVariogram[k]) < tolerance);
        }
    }

    void perpendicularDirectionsGiveDifferentResults() {
        auto ds = loadPcaAsX1Dataset();

        ComputeParams params;
        params.lagSpacing = 8277.0;
        params.numLags = 3;
        params.directions = {
            DirectionalParams{0.0, 22.5},
            DirectionalParams{90.0, 22.5},
        };

        auto result = computeExperimentalVariogram(ds, 0, params);
        QCOMPARE(result.directions().size(), std::size_t(2));
        QVERIFY(result.directions()[0].lags[1].pairCount !=
                result.directions()[1].lags[1].pairCount);
    }

    void zeroDistancePointsFallInLagZero() {
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {0.0, 0.0, {3.0}, 1.0}, // coincident with the point above
            {100.0, 0.0, {5.0}, 1.0},
        });
        ComputeParams params;
        params.lagSpacing = 50.0;
        params.numLags = 3;
        params.directions = {DirectionalParams{0.0, 22.5}};

        auto result = computeExperimentalVariogram(ds, 0, params);
        QCOMPARE(result.directions()[0].lags[0].pairCount, std::size_t(1));
        QVERIFY(qAbs(result.directions()[0].lags[0].variogramValue - 2.0) < 1e-9); // (3-1)^2/2
    }
};

QTEST_APPLESS_MAIN(TestVariogramComputation)
#include "test_variogram_computation.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_variogram_computation`
Expected: FAIL — target/library don't exist yet.

- [ ] **Step 3: Create `src/core/vw_variogram` and wire it into the parent CMakeLists**

Add `add_subdirectory(vw_variogram)` to `VarioWinReborn/src/core/CMakeLists.txt`.

```cmake
# VarioWinReborn/src/core/vw_variogram/CMakeLists.txt
add_library(vw_variogram STATIC
    src/experimental_variogram.cpp
)
target_include_directories(vw_variogram PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(vw_variogram PUBLIC vw_types)
```

- [ ] **Step 4: Write the header**

```cpp
// VarioWinReborn/src/core/vw_variogram/include/vw/variogram/experimental_variogram.hpp
#pragma once

#include <vector>

#include "vw/types/dataset.hpp"
#include "vw/types/experimental_variogram.hpp"

namespace vw::variogram {

struct DirectionalParams {
    // Math convention: 0 = East (+X), increasing counterclockwise.
    double directionDeg = 0.0;
    double angleToleranceDeg = 22.5;
};

struct ComputeParams {
    double lagSpacing = 0.0;
    // <= 0 means "default to lagSpacing / 2", matching gamv.f's xltol default.
    double lagTolerance = -1.0;
    int numLags = 10;
    std::vector<DirectionalParams> directions;
};

// Pairs with h == 0 (coincident locations) are assigned to lag bin 0 for every
// requested direction, since direction is undefined at zero distance.
vw::ExperimentalVariogram computeExperimentalVariogram(const Dataset& dataset,
                                                         int variableIndex,
                                                         const ComputeParams& params);

} // namespace vw::variogram
```

- [ ] **Step 5: Write the implementation**

```cpp
// VarioWinReborn/src/core/vw_variogram/src/experimental_variogram.cpp
#include "vw/variogram/experimental_variogram.hpp"

#include <cmath>

namespace vw::variogram {

namespace {

constexpr double kPi = 3.14159265358979323846;

int findLagBin(double h, double lagSpacing, double lagTolerance, int numLags) {
    for (int k = 0; k < numLags; ++k) {
        const double nominal = k * lagSpacing;
        const double lo = (k == 0) ? 0.0 : (nominal - lagTolerance);
        const double hi = nominal + lagTolerance;
        if (h >= lo && h <= hi) {
            return k;
        }
    }
    return -1;
}

} // namespace

vw::ExperimentalVariogram computeExperimentalVariogram(const Dataset& dataset,
                                                         int variableIndex,
                                                         const ComputeParams& params) {
    const double lagTolerance =
        (params.lagTolerance > 0.0) ? params.lagTolerance : (0.5 * params.lagSpacing);
    const auto& points = dataset.points();
    const std::size_t n = points.size();
    const auto vi = static_cast<std::size_t>(variableIndex);

    vw::ExperimentalVariogram result;

    for (const auto& dir : params.directions) {
        const double dirRad = dir.directionDeg * kPi / 180.0;
        const double ux = std::cos(dirRad);
        const double uy = std::sin(dirRad);
        const double cosTolerance = std::cos(dir.angleToleranceDeg * kPi / 180.0);

        std::vector<double> sumH(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumWSq(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumW(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<std::size_t> count(static_cast<std::size_t>(params.numLags), 0);

        for (std::size_t i = 0; i < n; ++i) {
            for (std::size_t j = i + 1; j < n; ++j) {
                const double dx = points[j].x - points[i].x;
                const double dy = points[j].y - points[i].y;
                const double h = std::sqrt(dx * dx + dy * dy);

                if (h > 0.0) {
                    const double cosTheta = (dx * ux + dy * uy) / h;
                    if (std::abs(cosTheta) < cosTolerance) {
                        continue;
                    }
                }

                const int bin = findLagBin(h, params.lagSpacing, lagTolerance, params.numLags);
                if (bin < 0) {
                    continue;
                }

                const double wi = points[i].weight;
                const double wj = points[j].weight;
                const double diff = points[i].values[vi] - points[j].values[vi];
                const double pairWeight = wi * wj;

                sumH[static_cast<std::size_t>(bin)] += h;
                sumWSq[static_cast<std::size_t>(bin)] += pairWeight * diff * diff;
                sumW[static_cast<std::size_t>(bin)] += pairWeight;
                count[static_cast<std::size_t>(bin)] += 1;
            }
        }

        vw::DirectionalVariogram directional;
        directional.directionDeg = dir.directionDeg;
        for (int k = 0; k < params.numLags; ++k) {
            const auto uk = static_cast<std::size_t>(k);
            vw::VariogramLagBin lag;
            lag.pairCount = count[uk];
            lag.meanDistance = (count[uk] > 0) ? (sumH[uk] / count[uk]) : 0.0;
            lag.variogramValue = (sumW[uk] > 0.0) ? (sumWSq[uk] / (2.0 * sumW[uk])) : 0.0;
            directional.lags.push_back(lag);
        }
        result.addDirection(directional);
    }

    return result;
}

} // namespace vw::variogram
```

- [ ] **Step 6: Wire up the test target**

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_variogram_computation test_variogram_computation.cpp)
target_link_libraries(test_variogram_computation PRIVATE vw_variogram vw_io_legacy Qt6::Test)
add_test(NAME VariogramComputationTest COMMAND test_variogram_computation
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
```

- [ ] **Step 7: Build, run, and calibrate `lagSpacing` if pair counts don't match exactly**

Run:
```bash
cmake --build VarioWinReborn/build
ctest --test-dir VarioWinReborn/build --output-on-failure -R VariogramComputationTest
```

If `matchesX1VarPairCountsAtDirectionZero` fails: the algorithm logic is very likely correct
(it's a direct port of `gamv.f`'s binning rule) and the issue is the estimated `lagSpacing =
8277.0` not being VARIOWIN's exact original value. Compare the printed actual vs. expected
`pairCount` per bin — a **uniform drift** (all actual counts consistently lower/higher, shifted
by roughly one bin) means `lagSpacing` needs adjusting; try values in `[8100, 8450]` in steps of
~25 and re-run. A **non-uniform** mismatch (some bins match, others don't, no clean pattern)
means re-check the direction/angle-tolerance cone logic against `gamv.f` lines ~560-580 instead
— that would be an actual bug, not a calibration issue. Once pair counts match exactly, update
the `lagSpacing` constant in both test methods to the calibrated value and re-run to confirm the
variogram-value test also tightens up.

Expected once calibrated: `100% tests passed, 0 tests failed out of 4`

- [ ] **Step 8: Commit**

```bash
git add VarioWinReborn/src/core/vw_variogram VarioWinReborn/src/core/CMakeLists.txt VarioWinReborn/tests
git commit -m "feat(vw_variogram): add experimental variogram computation, calibrated against X1.VAR"
```

---

## Task 9: GSLIB Variogram Parameter Export

**Files:**
- Create: `VarioWinReborn/src/io/gslib/CMakeLists.txt`
- Modify: `VarioWinReborn/src/io/CMakeLists.txt`
- Create: `VarioWinReborn/src/io/gslib/include/vw/io/gslib/variogram_export.hpp`
- Create: `VarioWinReborn/src/io/gslib/src/variogram_export.cpp`
- Test: `VarioWinReborn/tests/test_gslib_export.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `vw::VariogramModel`/`vw::NestedStructure`/`vw::ModelType`/`vw::gslibModelCode`
  (Task 5), and edits `src/io/CMakeLists.txt`, which Task 6 creates — this task belongs in
  Wave 3, scheduled after Task 6 lands.
- Produces: `vw::io::gslib::formatVariogramModel(const VariogramModel&) -> std::string`,
  producing the block format confirmed against `kt3d.par`
  (`C:\Codename_EpicFury\gslib2_opt\benchmark\...\kt3d.par`, or any `kt3d.par` in that repo):
  `nst, nugget` then per structure `it, cc, ang1, ang2, ang3` then `a_hmax, a_hmin, a_vert`.

**Angle conversion — the part flagged in the spec as needing empirical verification, not yet
resolved:** internal `angleDeg` is math convention (0°=East, CCW+); GSLIB's `ang1` is compass
azimuth (0°=North, CW+, confirmed from `setrot.f`: `alpha = 90 - ang1`). This task implements
the conversion as `gslib_ang1 = fmod(90.0 - angleDeg + 360.0, 360.0)` per the spec, and the test
below locks in that formula's *current* behavior with concrete numbers so a future correction
(if empirical validation in the model-fitting plan finds VW is actually clockwise-from-East) is
a visible, single-place, single-commit change — not a silent drift.

- [ ] **Step 1: Write the failing test**

```cpp
// VarioWinReborn/tests/test_gslib_export.cpp
#include <QtTest>
#include "vw/io/gslib/variogram_export.hpp"
#include "vw/types/variogram_model.hpp"

using vw::ModelType;
using vw::NestedStructure;
using vw::VariogramModel;
using vw::io::gslib::formatVariogramModel;

class TestGslibExport : public QObject {
    Q_OBJECT
private slots:
    void formatsSingleSphericalStructure() {
        VariogramModel m;
        m.setNugget(0.2);
        m.addStructure(NestedStructure{ModelType::Spherical, 0.8, 10.0, 10.0, 0.0});

        auto text = QString::fromStdString(formatVariogramModel(m));

        QVERIFY(text.contains("1    0.2"));   // nst, nugget
        QVERIFY(text.contains("1    0.8"));   // it=1 (spherical), cc=0.8
        QVERIFY(text.contains("10.0  10.0")); // a_hmax, a_hmin (isotropic: equal)
    }

    void directionZeroEastConvertsToGslibAzimuth90() {
        // Math 0deg (East) -> GSLIB compass azimuth: 90 - 0 = 90.
        VariogramModel m;
        m.addStructure(NestedStructure{ModelType::Spherical, 1.0, 5.0, 5.0, 0.0});
        auto text = QString::fromStdString(formatVariogramModel(m));
        QVERIFY(text.contains(" 90.0")); // ang1 = 90.0
    }

    void directionThirtyConvertsToGslibAzimuthSixty() {
        // Math 30deg -> GSLIB compass azimuth: 90 - 30 = 60. ang2/ang3 are always
        // 0.0, so a distinctive non-zero ang1 is required to actually pin down
        // which value is ang1 rather than coincidentally matching ang2/ang3.
        VariogramModel m;
        m.addStructure(NestedStructure{ModelType::Spherical, 1.0, 5.0, 5.0, 30.0});
        auto text = QString::fromStdString(formatVariogramModel(m));
        QVERIFY(text.contains("60.0   0.0   0.0"));
    }

    void powerModelUsesCode4() {
        VariogramModel m;
        m.addStructure(NestedStructure{ModelType::Power, 1.5, 1.2, 1.2, 0.0});
        auto text = QString::fromStdString(formatVariogramModel(m));
        QVERIFY(text.contains("4    1.5"));
    }

    void multipleStructuresEachGetOwnLinePair() {
        VariogramModel m;
        m.setNugget(0.1);
        m.addStructure(NestedStructure{ModelType::Spherical, 0.5, 10.0, 10.0, 0.0});
        m.addStructure(NestedStructure{ModelType::Exponential, 0.4, 50.0, 50.0, 0.0});
        auto text = QString::fromStdString(formatVariogramModel(m));
        QCOMPARE(text.count("\n"), 5); // nst/nugget line + 2*(it/cc line + aa line) - 1 trailing
    }
};

QTEST_APPLESS_MAIN(TestGslibExport)
#include "test_gslib_export.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_gslib_export`
Expected: FAIL — target/library don't exist yet.

- [ ] **Step 3: Create `src/io/gslib` and wire it in**

Add `add_subdirectory(gslib)` to `VarioWinReborn/src/io/CMakeLists.txt`.

```cmake
# VarioWinReborn/src/io/gslib/CMakeLists.txt
add_library(vw_io_gslib STATIC
    src/variogram_export.cpp
)
target_include_directories(vw_io_gslib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(vw_io_gslib PUBLIC vw_types)
```

- [ ] **Step 4: Write the header**

```cpp
// VarioWinReborn/src/io/gslib/include/vw/io/gslib/variogram_export.hpp
#pragma once

#include <string>

#include "vw/types/variogram_model.hpp"

namespace vw::io::gslib {

// Formats a VariogramModel as GSLIB's variogram parameter block:
//   nst  nugget
//   it   cc   ang1  ang2  ang3
//        a_hmax  a_hmin  a_vert
// repeated per structure. ang1 is converted from this codebase's math
// convention (0=East, CCW+) to GSLIB's compass-azimuth convention (0=North,
// CW+) via gslib_ang1 = fmod(90 - angleDeg + 360, 360). ang2/ang3 (dip/plunge)
// and a_vert are always emitted as 0.0 / rangeMajor — this codebase is 2D-only
// in this plan.
std::string formatVariogramModel(const VariogramModel& model);

} // namespace vw::io::gslib
```

- [ ] **Step 5: Write the implementation**

```cpp
// VarioWinReborn/src/io/gslib/src/variogram_export.cpp
#include "vw/io/gslib/variogram_export.hpp"

#include <cmath>
#include <iomanip>
#include <sstream>

namespace vw::io::gslib {

namespace {

double toGslibAzimuth(double mathAngleDeg) {
    double az = std::fmod(90.0 - mathAngleDeg, 360.0);
    if (az < 0.0) {
        az += 360.0;
    }
    return az;
}

// std::ostringstream's default float formatting drops the trailing ".0" for
// whole numbers (10.0 -> "10"), which breaks the fixed-format GSLIB par-file
// convention every real .par file in this codebase's fixtures follows. Format
// with fixed precision, then trim excess trailing zeros while always keeping
// at least one digit after the decimal point.
std::string formatNumber(double value) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(6) << value;
    std::string s = ss.str();
    const std::size_t dot = s.find('.');
    if (dot != std::string::npos) {
        std::size_t lastNonZero = s.find_last_not_of('0');
        if (lastNonZero == dot) {
            lastNonZero = dot + 1;
        }
        s.erase(lastNonZero + 1);
    }
    return s;
}

} // namespace

std::string formatVariogramModel(const VariogramModel& model) {
    std::ostringstream out;
    out << model.structures().size() << "    " << formatNumber(model.nugget())
        << "                       \\nst, nugget effect\n";

    for (const auto& s : model.structures()) {
        const double ang1 = toGslibAzimuth(s.angleDeg);
        out << gslibModelCode(s.type) << "    " << formatNumber(s.sill) << "  "
            << formatNumber(ang1) << "   0.0   0.0             \\it,cc,ang1,ang2,ang3\n";
        out << "         " << formatNumber(s.rangeMajor) << "  "
            << formatNumber(s.rangeMinor) << "  " << formatNumber(s.rangeMajor)
            << "        \\a_hmax, a_hmin, a_vert\n";
    }

    // Deliberately not trimming the trailing newline: every structure
    // contributes exactly 2 newlines plus 1 for the nst/nugget line, and
    // multipleStructuresEachGetOwnLinePair asserts that count directly.
    return out.str();
}

} // namespace vw::io::gslib
```

- [ ] **Step 6: Wire up the test target**

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_gslib_export test_gslib_export.cpp)
target_link_libraries(test_gslib_export PRIVATE vw_io_gslib Qt6::Test)
add_test(NAME GslibExportTest COMMAND test_gslib_export)
```

- [ ] **Step 7: Build and run**

Run:
```bash
cmake --build VarioWinReborn/build
ctest --test-dir VarioWinReborn/build --output-on-failure -R GslibExportTest
```
Expected: `100% tests passed, 0 tests failed out of 5`

- [ ] **Step 8: Commit**

```bash
git add VarioWinReborn/src/io/gslib VarioWinReborn/src/io/CMakeLists.txt VarioWinReborn/tests
git commit -m "feat(io/gslib): add variogram parameter export with azimuth conversion"
```

---

## Task 10: Surfer `.GRD` Reader/Writer

**Files:**
- Modify: `VarioWinReborn/src/io/legacy/CMakeLists.txt`
- Create: `VarioWinReborn/src/io/legacy/include/vw/io/legacy/surfer_grd.hpp`
- Create: `VarioWinReborn/src/io/legacy/src/surfer_grd.cpp`
- Test: `VarioWinReborn/tests/test_surfer_grd.cpp`
- Test fixture: `VarioWinReborn/tests/fixtures/MODEL.GRD`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `vw::Grid2D` (Task 3), and adds a source file to the `vw_io_legacy` library plus
  edits `src/io/legacy/CMakeLists.txt`, both owned by Task 6 — this task belongs in Wave 3,
  scheduled after Task 6 lands.
- Produces: `vw::io::readSurferGrd(const std::string& path) -> Grid2D` and
  `vw::io::writeSurferGrd(const std::string& path, const Grid2D& grid)`, both throwing
  `std::runtime_error` on failure.

**Format** (confirmed directly from `ZZ_Dos/ATI_OK/MODEL.GRD`, a real 17x17 grid from the
original VARIOWIN): line 1 = literal `DSAA`; line 2 = `nx ny`; line 3 = `xlo xhi`; line 4 =
`ylo yhi`; line 5 = `zlo zhi`; then `ny` rows of `nx` whitespace-separated values, **row 1
corresponds to `y = ylo`** (confirmed: `MODEL.GRD`'s first data row has its minimum value at
column index 8 of 17, i.e. dead center — consistent with `iy=0` mapping to `ymin` in `Grid2D`'s
existing convention, so no row-flip is needed on read or write). `zlo`/`zhi` are Surfer's
informational data-range header fields; `Grid2D` doesn't store a separate z-range, so
`writeSurferGrd` recomputes them from actual non-blank grid values and `readSurferGrd` ignores
them after a basic sanity parse (documented in the header comment, not a silent gap).

- [ ] **Step 1: Copy the fixture and write the failing test**

```bash
cp "ZZ_Dos/ATI_OK/MODEL.GRD" VarioWinReborn/tests/fixtures/MODEL.GRD
```

```cpp
// VarioWinReborn/tests/test_surfer_grd.cpp
#include <QtTest>
#include <QTemporaryDir>

#include "vw/io/legacy/surfer_grd.hpp"

using vw::Grid2D;
using vw::io::readSurferGrd;
using vw::io::writeSurferGrd;

class TestSurferGrd : public QObject {
    Q_OBJECT
private slots:
    void readsModelGrdDimensionsAndExtent() {
        auto grid = readSurferGrd("fixtures/MODEL.GRD");
        QCOMPARE(grid.nx(), std::size_t(17));
        QCOMPARE(grid.ny(), std::size_t(17));
        QVERIFY(qAbs(grid.xmin() - (-80000.0)) < 1e-6);
        QVERIFY(qAbs(grid.ymin() - (-80000.0)) < 1e-6);
        QVERIFY(qAbs(grid.xsize() - 10000.0) < 1e-6);
        QVERIFY(qAbs(grid.ysize() - 10000.0) < 1e-6);
    }

    void readsModelGrdKnownValues() {
        auto grid = readSurferGrd("fixtures/MODEL.GRD");
        QVERIFY(qAbs(grid.at(0, 0) - 1.02) < 1e-5);
        QVERIFY(qAbs(grid.at(1, 0) - 1.01995) < 1e-5);
        QVERIFY(qAbs(grid.at(8, 0) - 0.943685) < 1e-5); // center of row 1, minimum
        QVERIFY(qAbs(grid.at(2, 1) - 0.989743) < 1e-5);
    }

    void throwsOnBadHeader() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("bad.grd");
        {
            std::ofstream out(path.toStdString());
            out << "NOTDSAA\n2 2\n0 1\n0 1\n0 1\n1 1\n1 1\n";
        }
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, readSurferGrd(path.toStdString()));
    }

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
        const QString path = dir.filePath("roundtrip.grd");

        writeSurferGrd(path.toStdString(), grid);
        auto readBack = readSurferGrd(path.toStdString());

        QCOMPARE(readBack.nx(), std::size_t(3));
        QCOMPARE(readBack.ny(), std::size_t(2));
        QVERIFY(qAbs(readBack.xmin() - 100.0) < 1e-6);
        QVERIFY(qAbs(readBack.ysize() - 10.0) < 1e-6);
        QVERIFY(qAbs(readBack.at(2, 0) - 3.5) < 1e-5);
        QVERIFY(qAbs(readBack.at(1, 1) - Grid2D::blankValue()) < 1e30);
    }
};

QTEST_APPLESS_MAIN(TestSurferGrd)
#include "test_surfer_grd.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_surfer_grd`
Expected: FAIL — target/header don't exist yet.

- [ ] **Step 3: Write the header**

```cpp
// VarioWinReborn/src/io/legacy/include/vw/io/legacy/surfer_grd.hpp
#pragma once

#include <string>

#include "vw/types/grid2d.hpp"

namespace vw::io {

// Reads a Surfer DSAA ASCII grid file. Throws std::runtime_error on a missing
// file, a header not starting with "DSAA", or a row with the wrong value
// count. The zlo/zhi header line is parsed for validity only; Grid2D doesn't
// store a separate z-range, so those two numbers aren't otherwise used.
vw::Grid2D readSurferGrd(const std::string& path);

// Writes a Surfer DSAA ASCII grid file. zlo/zhi are recomputed from the grid's
// actual non-blank values (Grid2D::blankValue() cells are excluded from that
// min/max, matching Surfer's own convention for blanked cells).
void writeSurferGrd(const std::string& path, const vw::Grid2D& grid);

} // namespace vw::io
```

- [ ] **Step 4: Write the implementation**

```cpp
// VarioWinReborn/src/io/legacy/src/surfer_grd.cpp
#include "vw/io/legacy/surfer_grd.hpp"

#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace vw::io {

vw::Grid2D readSurferGrd(const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        throw std::runtime_error("readSurferGrd: could not open file: " + path);
    }

    std::string tag;
    in >> tag;
    if (tag != "DSAA") {
        throw std::runtime_error("readSurferGrd: missing DSAA header: " + path);
    }

    std::size_t nx = 0, ny = 0;
    double xlo = 0, xhi = 0, ylo = 0, yhi = 0, zlo = 0, zhi = 0;
    if (!(in >> nx >> ny) || !(in >> xlo >> xhi) || !(in >> ylo >> yhi) ||
        !(in >> zlo >> zhi)) {
        throw std::runtime_error("readSurferGrd: malformed header: " + path);
    }
    if (nx < 2 || ny < 2) {
        throw std::runtime_error("readSurferGrd: nx/ny must be >= 2: " + path);
    }

    const double xsize = (xhi - xlo) / static_cast<double>(nx - 1);
    const double ysize = (yhi - ylo) / static_cast<double>(ny - 1);
    vw::Grid2D grid(nx, ny, xlo, ylo, xsize, ysize);

    for (std::size_t iy = 0; iy < ny; ++iy) {
        for (std::size_t ix = 0; ix < nx; ++ix) {
            double value = 0.0;
            if (!(in >> value)) {
                throw std::runtime_error(
                    "readSurferGrd: not enough data values (row " +
                    std::to_string(iy) + "): " + path);
            }
            grid.set(ix, iy, value);
        }
    }

    return grid;
}

void writeSurferGrd(const std::string& path, const vw::Grid2D& grid) {
    std::ofstream out(path);
    if (!out) {
        throw std::runtime_error("writeSurferGrd: could not open file for writing: " + path);
    }

    double zlo = std::numeric_limits<double>::max();
    double zhi = std::numeric_limits<double>::lowest();
    bool any = false;
    for (std::size_t iy = 0; iy < grid.ny(); ++iy) {
        for (std::size_t ix = 0; ix < grid.nx(); ++ix) {
            const double v = grid.at(ix, iy);
            if (v == vw::Grid2D::blankValue()) {
                continue;
            }
            any = true;
            zlo = std::min(zlo, v);
            zhi = std::max(zhi, v);
        }
    }
    if (!any) {
        zlo = 0.0;
        zhi = 0.0;
    }

    const double xhi = grid.xmin() + grid.xsize() * static_cast<double>(grid.nx() - 1);
    const double yhi = grid.ymin() + grid.ysize() * static_cast<double>(grid.ny() - 1);

    out << "DSAA\n";
    out << grid.nx() << " " << grid.ny() << "\n";
    out << grid.xmin() << " " << xhi << "\n";
    out << grid.ymin() << " " << yhi << "\n";
    out << zlo << " " << zhi << "\n";

    for (std::size_t iy = 0; iy < grid.ny(); ++iy) {
        for (std::size_t ix = 0; ix < grid.nx(); ++ix) {
            out << grid.at(ix, iy);
            out << (ix + 1 < grid.nx() ? ' ' : '\n');
        }
    }

    if (!out) {
        throw std::runtime_error("writeSurferGrd: write failed: " + path);
    }
}

} // namespace vw::io
```

- [ ] **Step 5: Wire up CMake**

Edit `VarioWinReborn/src/io/legacy/CMakeLists.txt`, add to the `add_library` sources:

```cmake
add_library(vw_io_legacy STATIC
    src/geoeas_reader.cpp
    src/surfer_grd.cpp
)
target_link_libraries(vw_io_legacy PUBLIC Qt6::Core vw_types)
```

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_surfer_grd test_surfer_grd.cpp)
target_link_libraries(test_surfer_grd PRIVATE vw_io_legacy Qt6::Test)
add_test(NAME SurferGrdTest COMMAND test_surfer_grd
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
```

- [ ] **Step 6: Build and run**

Run:
```bash
cmake --build VarioWinReborn/build
ctest --test-dir VarioWinReborn/build --output-on-failure -R SurferGrdTest
```
Expected: `100% tests passed, 0 tests failed out of 4`

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/io/legacy VarioWinReborn/tests
git commit -m "feat(io/legacy): add Surfer DSAA .GRD reader/writer"
```

- [ ] **Step 8: Run the full test suite**

Run: `ctest --test-dir VarioWinReborn/build --output-on-failure`
Expected: all tests across Tasks 1-10 pass.

---

## Self-Review Notes

**Spec coverage:** Tasks 2-5 cover the four shared types the spec names explicitly. Task 6
covers legacy `.DAT` reading (spec: "Read: legacy GeoEAS-style `.DAT`"). Task 7 covers cell
declustering (spec: Tab 1). Task 8 covers experimental variogram computation (spec: Tab 2).
Task 9 covers GSLIB export with angle conversion (spec: Tab 3 export). Task 10 covers Surfer
`.GRD` (spec: Tab 4 export / Tab 1 read). Explicitly **not** covered here, by design (see the
plan header): polygonal declustering, manual/auto-fit UI, cross-variogram/cokriging fit, JPG/PNG
export, GDAL/OGR modern I/O, and all GUI/Tab work — each is a follow-on plan once this one is
built and reviewed.

**Placeholder scan:** no TBD/TODO markers. The one genuinely open item (GSLIB `ang1` rotational
sense, Task 9) is not a placeholder — it's implemented with a concrete formula, tested with
concrete numbers, and explicitly flagged for empirical re-verification rather than left
unresolved.

**Type consistency:** `Dataset`/`DataPoint` (Task 2) used identically by Tasks 6, 7, 8.
`Grid2D` (Task 3) used identically by Task 10. `ExperimentalVariogram`/`DirectionalVariogram`/
`VariogramLagBin` (Task 4) used identically by Task 8. `VariogramModel`/`NestedStructure`/
`ModelType`/`gslibModelCode` (Task 5) used identically by Task 9. No signature drift found.

**External review (fable model, full pass before execution):** found two real blocking issues,
both fixed in this version — (1) the dependency map originally put Tasks 6-10 in one parallel
wave, but 8/9/10 all depend on artifacts Task 6 creates (the `vw_io_legacy` library, a fixture
copy, and CMake files Tasks 9/10 edit); corrected to a Wave 2 (2,3,4,5,6) / Wave 3 (7,8,9,10)
split. (2) Task 9's `formatVariogramModel` used default `ostringstream` float formatting, which
silently drops the trailing `.0` VarioWinReborn's own tests asserted on, and its trailing-newline
trim made `multipleStructuresEachGetOwnLinePair`'s newline count wrong by one — both fixed by
adding a `formatNumber()` helper with fixed-precision + trailing-zero trimming, and dropping the
`pop_back()`. All other ground-truth values (X1.VAR pair counts, MODEL.GRD cell values, the
hand-traced declustering example, GOSSAN.DAT/PCA.dat row counts) and both Fortran-source ports
(`declus.f`, `gamv.f`) were independently verified against the actual files and confirmed
correct.

---

**Plan complete and saved to `docs/superpowers/plans/2026-07-22-variowin-reborn-foundation.md`.**
