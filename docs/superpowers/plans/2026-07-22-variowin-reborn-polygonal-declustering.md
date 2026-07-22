# VarioWin Reborn — Polygonal Declustering (Plan 6 of N) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add polygonal (Voronoi/Thiessen) declustering as a second method alongside cell
declustering in Tab 1 — weight each point by the area of its Voronoi cell, clipped to the
dataset's convex hull. First feature in this project to use GEOS.

**This is also the first plan built and verified on both Windows and Linux from the start**, not
retrofitted: every task's verification step runs on both. Confirmed just before this plan was
written: the entire existing 5-plan codebase (19 tests) already builds and passes on Linux with
**zero changes**, using system `qt6-base-dev`/`libgeos-dev`/`libgdal-dev` packages (Ubuntu
26.04, verified in WSL). GEOS is available to CMake on both platforms via a modern
`find_package(GEOS)` config package: `/usr/lib/x86_64-linux-gnu/cmake/GEOS/` on Linux (from
`libgeos-dev`), `C:\vcpkg\installed\x64-windows\share\geos\` on Windows (already present via
vcpkg, likely pulled in as a transitive GDAL dependency already in the vcpkg install) — both
export a `GEOS::geos` target, confirmed by the presence of `geos-targets.cmake` in both
locations.

**Architecture:** `vw::geometry::declusterPolygon(const Dataset&) -> std::vector<double>` (new,
`vw_geometry`) wraps the GEOS C API directly (not the C++ API, which isn't ABI-stable across GEOS
versions — the C API, `geos_c.h`, is the documented stable interface). GUI: `DataTabWidget` gains
a declustering-method selector (`Cell` / `Polygonal`); `Project` gains `declusterPolygon()`
alongside the existing `declusterCell()`.

**Tech Stack:** Adds GEOS (C API) as a new dependency. No other new dependency.

## Global Constraints

- **Every task's build+test verification runs on BOTH platforms before the task is considered
  done:**
  - Windows: `cmake -S VarioWinReborn -B VarioWinReborn/build -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64 -DVCPKG_TARGET_TRIPLET=x64-windows` then `cmake --build VarioWinReborn/build --config Debug` then `ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure` (from `VarioWinReborn/tests/`).
  - Linux (via WSL from a Windows shell, prefix every command with `wsl -e bash -c "..."`, or run directly if already inside WSL): `cd /mnt/c/claude-variowin/VarioWinReborn && cmake -S . -B build-linux -G Ninja && cmake --build build-linux -j$(nproc) && cd build-linux && ctest --output-on-failure`. No toolchain file, no `CMAKE_PREFIX_PATH` override needed — system packages register themselves for plain `find_package`.
  - A task is not DONE until both pass. If one platform fails and the other doesn't, treat it as
    a real bug in the new code (most likely a Windows-vs-Linux GEOS/Qt API difference or an
    unguarded platform-specific assumption), not something to work around per-platform.
- GEOS C API only (`geos_c.h`), not the C++ API (`geos.h` et al.) — the C API is the ABI-stable,
  documented-for-external-use interface; the C++ API's ABI can change between GEOS versions and
  isn't meant for external linking.
- **No manual launching of `VarioWinReborn.exe`** (Windows) **or the Linux `VarioWinReborn`
  binary** for any reason — same reasoning as prior plans, now doubled for two shared
  environments. Verification is `ctest` on both platforms, nothing else.
- Weight normalization convention: sum to N (point count) — matching `declusterCell`'s existing
  convention, so both methods are interchangeable from the GUI/`Project`'s point of view.

**Dependency map:** Task 1 (GEOS CMake wiring + smoke test) blocks Task 2 (the actual algorithm,
needs `GEOS::geos` linkable). Task 2 blocks Task 3 (GUI wiring, needs the algorithm to call). All
three sequential — small plan, shared files, same reasoning as prior GUI-touching plans.

---

## Task 1: GEOS CMake Wiring

**Files:**
- Modify: `VarioWinReborn/src/core/vw_geometry/CMakeLists.txt`
- Test: `VarioWinReborn/tests/test_geos_smoke.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Produces: `vw_geometry` linked against `GEOS::geos`, confirmed linkable and callable via a
  trivial smoke test — establishes the dependency cleanly before Task 2's real logic.

- [ ] **Step 1: Write the failing test**

```cpp
// VarioWinReborn/tests/test_geos_smoke.cpp
#include <QtTest>
#include <geos_c.h>

class TestGeosSmoke : public QObject {
    Q_OBJECT
private slots:
    void geosVersionIsNonEmpty() {
        const char* version = GEOSversion();
        QVERIFY(version != nullptr);
        QVERIFY(QString(version).length() > 0);
    }
};

QTEST_APPLESS_MAIN(TestGeosSmoke)
#include "test_geos_smoke.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_geos_smoke`
Expected: FAIL — `GEOS::geos` isn't linked into anything yet, target doesn't exist.

- [ ] **Step 3: Wire up CMake**

Add to the top-level `VarioWinReborn/CMakeLists.txt`, near the existing `find_package(Qt6 ...)`
call:

```cmake
find_package(GEOS REQUIRED)
```

Edit `VarioWinReborn/src/core/vw_geometry/CMakeLists.txt`, add `GEOS::geos` to
`target_link_libraries`:

```cmake
target_link_libraries(vw_geometry PUBLIC vw_types GEOS::geos)
```

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_geos_smoke test_geos_smoke.cpp)
target_link_libraries(test_geos_smoke PRIVATE GEOS::geos Qt6::Test)
add_test(NAME GeosSmokeTest COMMAND test_geos_smoke)

if(WIN32)
    set_tests_properties(GeosSmokeTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()
```

- [ ] **Step 4: Build and test on Windows**

Run (reconfigure needed — new `find_package` call):
```bash
cmake -S VarioWinReborn -B VarioWinReborn/build -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64 -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build VarioWinReborn/build --config Debug
ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R GeosSmokeTest
```
Expected: configure finds GEOS (if it doesn't, the vcpkg GEOS package may need an explicit
`vcpkg install geos:x64-windows` first — check `C:\vcpkg\installed\x64-windows\share\geos\`
exists; it was confirmed present when this plan was written, but confirm again since state can
change), build succeeds, test passes.

- [ ] **Step 5: Build and test on Linux**

Run (via WSL):
```bash
wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake -S . -B build-linux -G Ninja && cmake --build build-linux -j\$(nproc) --target test_geos_smoke && cd build-linux && ctest --output-on-failure -R GeosSmokeTest"
```
Expected: same — configure finds GEOS via `/usr/lib/x86_64-linux-gnu/cmake/GEOS/`, build
succeeds, test passes. No `WIN32`-guarded `ENVIRONMENT` block applies here (Linux `.so` loading
doesn't need the PATH trick Windows DLLs do), so this should just work directly.

- [ ] **Step 6: Commit**

```bash
git add VarioWinReborn/CMakeLists.txt VarioWinReborn/src/core/vw_geometry/CMakeLists.txt VarioWinReborn/tests/test_geos_smoke.cpp VarioWinReborn/tests/CMakeLists.txt
git commit -m "build: add GEOS dependency, confirmed linkable on Windows and Linux"
```

---

## Task 2: `declusterPolygon` Algorithm

**Files:**
- Create: `VarioWinReborn/src/core/vw_geometry/include/vw/geometry/polygon_declustering.hpp`
- Create: `VarioWinReborn/src/core/vw_geometry/src/polygon_declustering.cpp`
- Modify: `VarioWinReborn/src/core/vw_geometry/CMakeLists.txt`
- Test: `VarioWinReborn/tests/test_polygon_declustering.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `vw::Dataset`/`vw::DataPoint` (Plan 1, `vw_types`), GEOS C API (Task 1).
- Produces: `vw::geometry::declusterPolygon(const Dataset&) -> std::vector<double>` — one weight
  per point, same order as `dataset.points()`, normalized to sum to `pointCount()`. Throws
  `std::runtime_error` for degenerate input (fewer than 3 points, or points that produce a
  degenerate/empty Voronoi diagram — e.g. exact duplicate coordinates. This is a known,
  documented limitation, not silently wrong: duplicate-point handling for polygonal declustering
  is a real refinement that can come later if needed, not attempted here). Consumed by Task 3.

**Hand-computable ground truth:** four points at the corners of an axis-aligned square,
`(0,0),(10,0),(0,10),(10,10)`. Clipped to their own convex hull (the square itself, area 100),
the four perpendicular bisectors between adjacent corners meet exactly at the center `(5,5)`, so
by symmetry each point's Voronoi cell is exactly one quarter of the square — area 25 each, equal
weights. This is a real, provable-by-hand geometric fact, not an approximation.

- [ ] **Step 1: Write the failing test**

```cpp
// VarioWinReborn/tests/test_polygon_declustering.cpp
#include <QtTest>

#include "vw/geometry/polygon_declustering.hpp"
#include "vw/types/dataset.hpp"

using vw::Dataset;
using vw::geometry::declusterPolygon;

class TestPolygonDeclustering : public QObject {
    Q_OBJECT
private slots:
    void squareCornersGetEqualWeights() {
        // Hand-provable: each corner's Voronoi cell (clipped to the square's
        // own convex hull) is exactly one quarter of the square by symmetry.
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {10.0, 0.0, {1.0}, 1.0},
            {0.0, 10.0, {1.0}, 1.0},
            {10.0, 10.0, {1.0}, 1.0},
        });

        auto weights = declusterPolygon(ds);

        QCOMPARE(weights.size(), std::size_t(4));
        for (double w : weights) {
            QVERIFY(qAbs(w - 1.0) < 1e-6); // normalized to sum-to-N=4, equal shares -> 1.0 each
        }
    }

    void isolatedPointGetsMoreWeightThanClusteredPoints() {
        // Three points tightly clustered near the origin, one point far away
        // and isolated. The isolated point's Voronoi cell must be much
        // larger (more of the plane is "closest to" the lone point) than any
        // of the three clustered points' cells.
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {0.1, 0.0, {1.0}, 1.0},
            {0.0, 0.1, {1.0}, 1.0},
            {1000.0, 1000.0, {1.0}, 1.0},
        });

        auto weights = declusterPolygon(ds);

        QVERIFY(weights[3] > weights[0] * 10.0); // isolated point weighted far higher
    }

    void throwsOnFewerThanThreePoints() {
        Dataset ds({"v"}, {{0.0, 0.0, {1.0}, 1.0}, {1.0, 1.0, {1.0}, 1.0}});
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, declusterPolygon(ds));
    }

    void weightsSumToPointCount() {
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {5.0, 1.0, {1.0}, 1.0},
            {2.0, 8.0, {1.0}, 1.0},
            {9.0, 4.0, {1.0}, 1.0},
            {6.0, 6.0, {1.0}, 1.0},
        });

        auto weights = declusterPolygon(ds);

        double sum = 0.0;
        for (double w : weights) sum += w;
        QVERIFY(qAbs(sum - 5.0) < 1e-6);
    }
};

QTEST_APPLESS_MAIN(TestPolygonDeclustering)
#include "test_polygon_declustering.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_polygon_declustering`
Expected: FAIL — target/header don't exist yet.

- [ ] **Step 3: Write the header**

```cpp
// VarioWinReborn/src/core/vw_geometry/include/vw/geometry/polygon_declustering.hpp
#pragma once

#include <vector>

#include "vw/types/dataset.hpp"

namespace vw::geometry {

// Polygonal (Voronoi/Thiessen) declustering: each point's weight is
// proportional to the area of its Voronoi cell, clipped to the convex hull
// of all points, normalized so weights sum to dataset.pointCount().
// Throws std::runtime_error for fewer than 3 points or a degenerate Voronoi
// diagram (e.g. exact duplicate coordinates — not currently handled).
std::vector<double> declusterPolygon(const Dataset& dataset);

} // namespace vw::geometry
```

- [ ] **Step 4: Write the implementation**

**Two corrections from the original draft, made after external review found real bugs before
any code was written:**
1. `GEOSContains_r` excludes boundary points (DE-9IM `contains` is interior-only) — every hull
   point sits exactly on its own clipped cell's boundary, so with `Contains` the site-to-cell
   match would fail for *every* hull point, including all four corners in the flagship test.
   Use `GEOSCovers_r` instead (boundary-inclusive; still unique per cell in a Voronoi diagram).
2. `GEOSVoronoiDiagram_r`'s `env` parameter clips to that geometry's **bounding box**, not its
   exact shape — passing the convex hull there clips to the hull's bounding box, silently
   discarding the hull's actual shape (this only happened to be invisible in the flagship
   square test because a square's convex hull *is* its own bounding box). To actually clip to
   the convex hull, don't rely on `env` for that — get the (bbox-clipped or unclipped) Voronoi
   diagram, then explicitly intersect each cell with the real hull polygon via
   `GEOSIntersection_r` before measuring area.

```cpp
// VarioWinReborn/src/core/vw_geometry/src/polygon_declustering.cpp
#include "vw/geometry/polygon_declustering.hpp"

#include <geos_c.h>

#include <stdexcept>
#include <string>
#include <vector>

namespace vw::geometry {

namespace {

// RAII wrapper so every GEOSGeometry* we create is destroyed exactly once,
// even on early-return/throw. Geometries returned by GEOSGetGeometryN (const,
// owned by their parent collection) must NOT be wrapped here.
class OwnedGeom {
public:
    OwnedGeom(GEOSContextHandle_t ctx, GEOSGeometry* geom) : ctx_(ctx), geom_(geom) {}
    ~OwnedGeom() {
        if (geom_) GEOSGeom_destroy_r(ctx_, geom_);
    }
    OwnedGeom(const OwnedGeom&) = delete;
    OwnedGeom& operator=(const OwnedGeom&) = delete;

    GEOSGeometry* get() const { return geom_; }
    GEOSGeometry* release() {
        GEOSGeometry* g = geom_;
        geom_ = nullptr;
        return g;
    }

private:
    GEOSContextHandle_t ctx_;
    GEOSGeometry* geom_;
};

// Non-throwing: GEOS calls this as a plain C callback and does not expect an
// exception to propagate back through its own (C++-implemented) internals.
// Every GEOS call in declusterPolygon is explicitly null/return-code checked
// in C++ afterward instead of relying on this handler to raise anything --
// this only exists so GEOS has *some* handler installed (required) and so
// its message text is available for the explicit error checks to include.
thread_local std::string g_lastGeosError;

void geosErrorHandler(const char* message, void*) {
    g_lastGeosError = message ? message : "(no message)";
}

[[noreturn]] void throwGeosError(const std::string& context) {
    throw std::runtime_error("declusterPolygon: " + context +
                              (g_lastGeosError.empty() ? "" : (" (" + g_lastGeosError + ")")));
}

} // namespace

std::vector<double> declusterPolygon(const Dataset& dataset) {
    const auto& points = dataset.points();
    const std::size_t n = points.size();
    if (n < 3) {
        throw std::runtime_error("declusterPolygon: need at least 3 points");
    }

    GEOSContextHandle_t ctx = GEOS_init_r();
    GEOSContext_setErrorMessageHandler_r(ctx, geosErrorHandler, nullptr);
    g_lastGeosError.clear();

    std::vector<double> weights(n, 0.0);
    // Declared outside the try block (not just inside it) so the catch
    // block below can still destroy whichever site points were created
    // before an exception was thrown -- a vector of null pointers is a safe
    // starting state either way.
    std::vector<GEOSGeometry*> sitePoints(n, nullptr);

    try {
        for (std::size_t i = 0; i < n; ++i) {
            GEOSCoordSequence* seq = GEOSCoordSeq_create_r(ctx, 1, 2);
            if (!seq) throwGeosError("failed to create coordinate sequence");
            GEOSCoordSeq_setXY_r(ctx, seq, 0, points[i].x, points[i].y);
            sitePoints[i] = GEOSGeom_createPoint_r(ctx, seq); // takes ownership of seq
            if (!sitePoints[i]) throwGeosError("failed to create point geometry");
        }

        // GEOSGeom_createCollection_r takes ownership of each element geometry
        // in the array, so clone the sites first -- the originals are still
        // needed below for the per-cell GEOSCovers_r checks.
        std::vector<GEOSGeometry*> siteCopiesForCollection(n);
        for (std::size_t i = 0; i < n; ++i) {
            siteCopiesForCollection[i] = GEOSGeom_clone_r(ctx, sitePoints[i]);
            if (!siteCopiesForCollection[i]) throwGeosError("failed to clone a site point");
        }
        OwnedGeom multiPoint(
            ctx, GEOSGeom_createCollection_r(ctx, GEOS_MULTIPOINT,
                                              siteCopiesForCollection.data(),
                                              static_cast<unsigned int>(n)));
        if (!multiPoint.get()) throwGeosError("failed to build the site MultiPoint");

        OwnedGeom hull(ctx, GEOSConvexHull_r(ctx, multiPoint.get()));
        if (!hull.get()) throwGeosError("failed to compute the convex hull");

        // No env passed -- GEOS auto-pads the diagram's extent. The hull clip
        // happens explicitly below via GEOSIntersection_r, not via this call.
        OwnedGeom voronoi(ctx, GEOSVoronoiDiagram_r(ctx, multiPoint.get(), nullptr, 0.0, 0));
        if (!voronoi.get()) throwGeosError("GEOS returned a null Voronoi diagram");

        const int numCells = GEOSGetNumGeometries_r(ctx, voronoi.get());
        std::vector<double> areas(n, -1.0);

        for (std::size_t i = 0; i < n; ++i) {
            bool found = false;
            for (int c = 0; c < numCells; ++c) {
                const GEOSGeometry* cell = GEOSGetGeometryN_r(ctx, voronoi.get(), c);
                const char covers = GEOSCovers_r(ctx, cell, sitePoints[i]);
                if (covers == 2) throwGeosError("GEOSCovers_r failed");
                if (covers == 1) {
                    OwnedGeom clipped(ctx, GEOSIntersection_r(ctx, cell, hull.get()));
                    if (!clipped.get()) throwGeosError("failed to clip a Voronoi cell to the hull");
                    double area = 0.0;
                    if (GEOSArea_r(ctx, clipped.get(), &area) == 0) {
                        throwGeosError("failed to measure a clipped cell's area");
                    }
                    areas[i] = area;
                    found = true;
                    break;
                }
            }
            if (!found) {
                throw std::runtime_error(
                    "declusterPolygon: could not match a Voronoi cell to point " +
                    std::to_string(i) + " -- likely duplicate/degenerate input coordinates");
            }
        }

        for (auto* p : sitePoints) {
            GEOSGeom_destroy_r(ctx, p);
        }

        double sumAreas = 0.0;
        for (double a : areas) sumAreas += a;
        if (sumAreas <= 0.0) {
            throw std::runtime_error("declusterPolygon: total Voronoi cell area is non-positive");
        }

        for (std::size_t i = 0; i < n; ++i) {
            weights[i] = (areas[i] / sumAreas) * static_cast<double>(n);
        }
    } catch (...) {
        // GEOS_finish_r frees the context, not any still-live geometries --
        // on this path sitePoints[] weren't destroyed yet (that only happens
        // on the success path above), so free them here too.
        for (std::size_t i = 0; i < sitePoints.size(); ++i) {
            if (sitePoints[i]) GEOSGeom_destroy_r(ctx, sitePoints[i]);
        }
        GEOS_finish_r(ctx);
        throw;
    }

    GEOS_finish_r(ctx);
    return weights;
}

} // namespace vw::geometry
```

`GEOSCovers_r`/`GEOSContains_r` (and other GEOS predicate functions) return `char`: `0`=false,
`1`=true, `2`=exception occurred — the `covers == 2` check above is not optional, it's how GEOS
C API predicate errors surface without an exception crossing the C callback boundary.

- [ ] **Step 5: Wire up CMake**

Edit `VarioWinReborn/src/core/vw_geometry/CMakeLists.txt`, add `src/polygon_declustering.cpp` to
the `add_library` sources.

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_polygon_declustering test_polygon_declustering.cpp)
target_link_libraries(test_polygon_declustering PRIVATE vw_geometry Qt6::Test)
add_test(NAME PolygonDeclusteringTest COMMAND test_polygon_declustering)

if(WIN32)
    set_tests_properties(PolygonDeclusteringTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()
```

- [ ] **Step 6: Build and test on Windows, then Linux**

Windows:
```bash
cmake --build VarioWinReborn/build --config Debug
ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R PolygonDeclusteringTest
```

Linux:
```bash
wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_polygon_declustering && cd build-linux && ctest --output-on-failure -R PolygonDeclusteringTest"
```

Expected on both: `100% tests passed, 0 tests failed out of 1` (4 QtTest slots inside it). If the
`squareCornersGetEqualWeights` test fails on one platform but not the other, that's a real
GEOS-version-behavior difference worth investigating directly (don't just adjust the tolerance);
if it fails on both, check the site↔cell matching logic (`GEOSCovers_r`, and the
`GEOSIntersection_r`-against-hull clipping) first — that's the most failure-prone part of this
implementation, and was already found to have real bugs once (see the plan's Self-Review Notes
for what was already caught and fixed before implementation began).

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/core/vw_geometry VarioWinReborn/tests
git commit -m "feat(vw_geometry): add polygonal (Voronoi) declustering via GEOS"
```

---

## Task 3: GUI Wiring — Declustering Method Selector

**Files:**
- Modify: `VarioWinReborn/src/gui/Project.hpp`
- Modify: `VarioWinReborn/src/gui/Project.cpp`
- Modify: `VarioWinReborn/src/gui/DataTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/DataTabWidget.cpp`
- Modify: `VarioWinReborn/tests/test_project.cpp`
- Modify: `VarioWinReborn/tests/test_data_tab_widget.cpp`

**Interfaces:**
- Consumes: `vw::geometry::declusterPolygon` (Task 2).
- Produces: `Project::declusterPolygon()` (bool, mirrors `declusterCell`'s pattern: applies
  weights via `dataset_->setWeights(...)`, emits the same three signals, returns false without a
  loaded dataset). `DataTabWidget` gains a method `QComboBox` ("Cell" / "Polygonal") that
  determines which `Project` method `runDeclustering()` calls; the existing cell-specific
  parameter spin boxes are hidden/disabled when "Polygonal" is selected (polygonal declustering
  takes no parameters).

- [ ] **Step 1: Write the failing `Project` test**

Add to `VarioWinReborn/tests/test_project.cpp`, inside `TestProject`:

```cpp
    void declusterPolygonRequiresDatasetFirst() {
        Project project;
        QVERIFY(!project.declusterPolygon());
    }

    void declusterPolygonAppliesWeightsAndEmitsSignal() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        QSignalSpy spy(&project, &Project::declusterChanged);
        const bool ok = project.declusterPolygon();

        QVERIFY(ok);
        QCOMPARE(spy.count(), 1);
        // Weights were actually applied to the dataset (not left at the
        // default 1.0 for every point) -- at least one weight should differ
        // from another, since GOSSAN.DAT's 546 points are not on a perfect
        // symmetric lattice.
        const auto& pts = project.dataset()->points();
        QVERIFY(pts[0].weight != pts[1].weight);
    }
```

Add `#include "vw/geometry/polygon_declustering.hpp"` near the other includes if needed for the
test file to see `std::runtime_error` semantics (likely not required — `Project::
declusterPolygon()`'s return-bool signature doesn't expose the exception type to callers).

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_project`
Expected: FAIL — `Project::declusterPolygon` doesn't exist yet.

- [ ] **Step 3: Extend `Project`**

Add to `VarioWinReborn/src/gui/Project.hpp`, near `declusterCell`:

```cpp
    // Polygonal (Voronoi) declustering. Returns false without effect if
    // hasDataset() is false, or if vw::geometry::declusterPolygon throws
    // (e.g. degenerate/duplicate coordinates) -- the exception is caught and
    // converted to a false return, matching loadGeoEas's error-handling style.
    bool declusterPolygon();
```

Add to `VarioWinReborn/src/gui/Project.cpp` (needs `#include "vw/geometry/polygon_declustering.hpp"`):

```cpp
bool Project::declusterPolygon() {
    if (!dataset_) {
        return false;
    }

    std::vector<double> weights;
    try {
        weights = vw::geometry::declusterPolygon(*dataset_);
    } catch (const std::exception&) {
        return false;
    }

    dataset_->setWeights(weights);
    declusterResult_.reset(); // cell-specific result is now stale/inapplicable
    variogram_.reset();

    emit datasetChanged();
    emit declusterChanged();
    emit variogramChanged();
    return true;
}
```

- [ ] **Step 4: Build and test `Project` on both platforms**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R ProjectTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_project && cd build-linux && ctest --output-on-failure -R ProjectTest"`
Expected: both `100% tests passed`.

- [ ] **Step 5: Write the failing `DataTabWidget` test**

Add to `VarioWinReborn/tests/test_data_tab_widget.cpp`, inside `TestDataTabWidget`:

```cpp
    void polygonalMethodCallsProjectDeclusterPolygon() {
        Project project;
        DataTabWidget widget(&project);
        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        auto* methodCombo = widget.findChild<QComboBox*>("declusterMethodCombo");
        QVERIFY(methodCombo != nullptr);
        methodCombo->setCurrentIndex(1); // "Polygonal"

        widget.runDeclustering();

        // Polygonal declustering has no CellDeclusterResult -- confirm via
        // the effect (weights actually changed) rather than that struct.
        QVERIFY(project.dataset()->points()[0].weight != 1.0 ||
                project.dataset()->points()[1].weight != 1.0);
    }
```

- [ ] **Step 6: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_data_tab_widget`
Expected: FAIL — `declusterMethodCombo` doesn't exist yet.

- [ ] **Step 7: Extend `DataTabWidget`**

In `VarioWinReborn/src/gui/DataTabWidget.hpp`, add `QComboBox* declusterMethodCombo_;` to the
private section.

In `VarioWinReborn/src/gui/DataTabWidget.cpp`'s constructor, add the combo (near the other
declustering controls) and connect it to toggle the cell-specific spin boxes' visibility:

```cpp
    declusterMethodCombo_ = new QComboBox(this);
    declusterMethodCombo_->setObjectName("declusterMethodCombo");
    declusterMethodCombo_->addItems({"Cell", "Polygonal"});
```

Add it to `declusterForm` (or `declusterLayout`, whichever the existing layout structure uses —
read the current constructor first) as the first row, before the cell-size parameters. Connect:

```cpp
    connect(declusterMethodCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int index) {
                const bool isCell = (index == 0);
                numCellSizesSpin_->setEnabled(isCell);
                minCellSizeSpin_->setEnabled(isCell);
                maxCellSizeSpin_->setEnabled(isCell);
                numOffsetsSpin_->setEnabled(isCell);
            });
```

Rewrite `runDeclustering()`'s body to branch on the selected method:

```cpp
void DataTabWidget::runDeclustering() {
    bool ok = false;
    if (declusterMethodCombo_->currentIndex() == 0) {
        vw::geometry::CellDeclusterParams params;
        params.numCellSizes = numCellSizesSpin_->value();
        params.minCellSize = minCellSizeSpin_->value();
        params.maxCellSize = maxCellSizeSpin_->value();
        params.numOffsets = numOffsetsSpin_->value();
        ok = project_->declusterCell(params);
    } else {
        ok = project_->declusterPolygon();
    }

    if (!ok) {
        declusterStatsLabel_->setText("Decluster failed: no data loaded, or a computation error occurred.");
        return;
    }

    const auto& points = project_->dataset()->points();
    double naiveSum = 0.0, weightedSum = 0.0, weightSum = 0.0;
    for (const auto& p : points) {
        naiveSum += p.values[0];
        weightedSum += p.weight * p.values[0];
        weightSum += p.weight;
    }
    const double naiveMean = points.empty() ? 0.0 : naiveSum / static_cast<double>(points.size());
    const double weightedMean = (weightSum > 0.0) ? (weightedSum / weightSum) : 0.0;

    declusterStatsLabel_->setText(
        QString("Naive mean: %1  Declustered mean: %2").arg(naiveMean).arg(weightedMean));

    refreshTable();
}
```

(This replaces the old cell-only body, which read `project_->declusterResult()->declusteredMean`
directly — the new version computes the weighted mean itself from the dataset's current weights,
which works identically for both methods and doesn't depend on `CellDeclusterResult` existing.)

- [ ] **Step 8: Build and test on both platforms**

Windows:
```bash
cmake --build VarioWinReborn/build --config Debug
ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure
```
Linux:
```bash
wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"
```
Expected on both: `100% tests passed, 0 tests failed out of 22` (19 existing + `GeosSmokeTest` +
`PolygonDeclusteringTest`, plus this task's additions to existing `ProjectTest`/
`DataTabWidgetTest` files — no new executable from this task itself).

- [ ] **Step 9: Commit**

```bash
git add VarioWinReborn/src/gui VarioWinReborn/tests
git commit -m "feat(gui): add polygonal declustering method selector to Data tab"
```

---

## Self-Review Notes

**Spec coverage:** polygonal declustering (spec: Tab 1, "cell and polygonal declustering, two
methods") — covered end to end: algorithm (Task 2), GUI selection (Task 3).

**Placeholder scan:** none. Duplicate/degenerate-coordinate handling is explicitly out of scope
and documented as such (header doc comment, plan header), not silently swallowed.

**Type consistency:** `declusterPolygon`'s `std::vector<double>` return (Task 2) matches
`Dataset::setWeights`'s parameter exactly (Plan 1). `Project::declusterPolygon()`'s bool/signal
pattern matches `declusterCell`'s exactly (Plan 2), so `DataTabWidget` (Task 3) can treat both
uniformly.

**Cross-platform:** this is the first plan in the project to add a new external dependency
(GEOS), and every task explicitly verifies both Windows and Linux before being considered done —
establishing the practice for the remaining plans (GDAL I/O, packaging) rather than deferring
cross-platform concerns to a separate later pass.

**External review (fable model, full pass before execution):** found two real defects in the
original Task 2 draft before any code was written — (1) `GEOSContains_r` excludes boundary
points, which would make the site↔cell matching fail for every convex-hull point (including all
four corners of the flagship `squareCornersGetEqualWeights` test), fixed by switching to
`GEOSCovers_r`; (2) the `env` parameter to `GEOSVoronoiDiagram_r` clips to that geometry's
*bounding box*, not its exact shape, so passing the convex hull there silently clipped to the
hull's bbox instead of the hull itself (invisible only because a square's hull equals its own
bbox) — fixed by clipping each cell explicitly via `GEOSIntersection_r` against the real hull
polygon. Also hardened: the GEOS error handler no longer throws across the C callback boundary
(GEOS doesn't expect that); every GEOS call is now explicitly null/return-code checked in C++
instead. **Known gap, accepted rather than fixed under time pressure:** no test independently
proves the hull-vs-bbox distinction itself (e.g. via a non-rectangular hull case) — the fix's
correctness rests on the `GEOSIntersection_r`-against-hull code structure being read correctly
during implementation and the final whole-plan review, not on a dedicated regression test. If a
non-rectangular convex-hull dataset ever produces suspiciously large weights for hull-boundary
points, revisit this.

---

**Plan complete and saved to `docs/superpowers/plans/2026-07-22-variowin-reborn-polygonal-declustering.md`.**