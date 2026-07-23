# VarioWin Reborn — Leave-One-Out Cross-Validation (Plan 13 of N) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Let a user validate a fitted `vw::VariogramModel` against the loaded dataset via
leave-one-out cross-validation (LOOCV): for each data point, remove it, estimate its value with
ordinary kriging (OK) from the remaining points, and compare estimate to actual. Design doc:
`docs/superpowers/specs/2026-07-23-variowin-reborn-loocv-design.md` — read it first, especially the
"Kriging math" section (the exact matrix formulation and a fully hand-computed worked example used
verbatim as this plan's ground-truth test); this plan implements it directly, no re-derivation of
decisions here.

**Feasibility finding (see design doc for full investigation):** ordinary kriging does not exist
anywhere in this codebase today (`Grep` for `krig` across `VarioWinReborn/src/` returns zero
matches). The original 1996 DOS VarioWin package (`ZZ_Dos/VARIOWIN`) never had a cross-validation
or kriging tool either — confirmed by extracting strings directly from its four `.EXE`s and
`.HLP`, every "CROSS" string found is about bivariate cross-variography, not cross-validation. This
is a genuinely new capability, grounded in the standard geostatistical definition of LOOCV, not a
port of existing behavior. The prerequisite ordinary-kriging solver turned out small enough (a
single-point-at-a-time, brute-force, no-search-neighborhood OK solve, reusing the existing
anisotropy-aware `VariogramModel::evaluate(dx, dy)` from Plan 11) to fold into this plan as Task 1,
rather than needing a separate blocking plan.

**Scope decisions, made explicitly (see design doc for full rationale):**
- **Semivariance-direct matrix formulation**, not covariance-converted — required for correctness
  because `ModelType::Power` structures are unbounded (no finite total sill), so the
  covariance-form conversion (`C = sill_total - gamma(h)`) is not generally valid for every model
  this app can express. The semivariance-direct form has no such requirement.
- **Brute-force, use-every-remaining-point** — no search neighborhood, no k-nearest filtering, no
  octant search. This is the deliberately narrow scope for LOOCV's use case (validate against
  points already in hand, not paint a kriging grid). Accepted performance tradeoff: `O(n^4)` total
  cost, documented in the design doc, not optimized in this plan.
- **Declustering weights (`DataPoint::weight`) are not used** in the kriging system — OK solves its
  own weights from the variogram model and point geometry alone, per standard OK theory.
- **A fresh copy of the Gaussian-elimination solver**, not a shared export from `auto_fit.cpp` —
  that file's `solveLinearSystem` is anonymous-namespace-private, not declared in `auto_fit.hpp`.
  Exporting it would touch an already-shipped, tested module's boundary for no benefit; a ~35-line
  fresh copy inside the new kriging module is simpler and matches this project's existing pattern
  of file-local solver helpers.

**Architecture:** Two new files in the existing `vw_model` module (already depends on `vw_types` —
no new CMake target, no new dependency): `ordinary_kriging.hpp`/`.cpp` (single-point OK solve) and
`cross_validation.hpp`/`.cpp` (the LOOCV loop, built on top of the former). `ModelTabWidget` gains a
"Cross-Validate" button, a results table (one row per dataset point: location, actual, estimate,
error, kriging variance, standardized error), and a summary label — the natural home since it
already validates fitted models against experimental data (`runAutoFit`) in the same tab.

## Global Constraints

Same dual-platform practice as Plans 6-12:
- Windows: `cmake --build VarioWinReborn/build --config Debug` then `ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`.
- Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`.
- A task is not done until both pass. **No manual launching of `VarioWinReborn.exe`/the Linux
  binary** — `ctest` only.
- Starting ctest count is 26 (per the progress ledger, Plan 12 complete). Task 1 and Task 2 each
  add one new CMake test executable/target (`test_ordinary_kriging`/`OrdinaryKrigingTest` and
  `test_cross_validation`/`CrossValidationTest`), bringing the total to 28 after Task 2. Task 3 adds
  new test cases to the already-registered `test_model_tab_widget`/`ModelTabWidgetTest` executable
  — no new target, total stays at 28.
- **GUI test performance note:** Task 3's GUI test uses the small 4-point `fixtures/points.csv`
  fixture, deliberately NOT the 546-point `fixtures/GOSSAN.DAT` fixture used elsewhere in this test
  suite — LOOCV's documented `O(n^4)` brute-force cost (see design doc's Performance note) would
  make a 546-point cross-validation run inside a unit test far too slow for routine `ctest` runs.
  Task 1/2's unit tests use small in-memory datasets (built directly in C++, no file I/O) for the
  same reason.

**Dependency map:** Task 1 (ordinary kriging solver) blocks Task 2 (LOOCV loop calls
`ordinaryKrigingEstimate` once per point). Task 2 blocks Task 3 (GUI button calls
`leaveOneOutCrossValidate`). Strictly sequential — small, shared-module-boundary work, same
reasoning as every prior small/sequential plan (e.g. Plan 12).

---

## Task 1: Ordinary Kriging Point Solver

**Files:**
- Create: `VarioWinReborn/src/core/vw_model/include/vw/model/ordinary_kriging.hpp`
- Create: `VarioWinReborn/src/core/vw_model/src/ordinary_kriging.cpp`
- Modify: `VarioWinReborn/src/core/vw_model/CMakeLists.txt`
- Create: `VarioWinReborn/tests/test_ordinary_kriging.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Produces: `vw::model::KrigingResult { double estimate; double variance; }` and
  `vw::model::ordinaryKrigingEstimate(neighbors, variableIndex, targetX, targetY, model)`.
  Consumed by Task 2's `leaveOneOutCrossValidate`.

- [ ] **Step 1: Write the failing tests**

Create `VarioWinReborn/tests/test_ordinary_kriging.cpp`:

```cpp
// VarioWinReborn/tests/test_ordinary_kriging.cpp
#include <QtTest>

#include <cmath>
#include <stdexcept>
#include <vector>

#include "vw/model/ordinary_kriging.hpp"
#include "vw/types/dataset.hpp"
#include "vw/types/variogram_model.hpp"

using vw::DataPoint;
using vw::ModelType;
using vw::NestedStructure;
using vw::VariogramModel;
using vw::model::ordinaryKrigingEstimate;

class TestOrdinaryKriging : public QObject {
    Q_OBJECT
private slots:
    // Hand-computed 3-point example -- see design doc
    // docs/superpowers/specs/2026-07-23-variowin-reborn-loocv-design.md, "Kriging math" section,
    // for the full derivation. Spherical model, sill=1, range=10, nugget=0. Target at (0,0),
    // neighbors at (4,0) value=10 and (9,0) value=20. Distances: h(T,P1)=4, h(T,P2)=9, h(P1,P2)=5.
    // gamma(4)=0.568, gamma(9)=0.9855, gamma(5)=0.6875 (spherical formula, exact). Solving the
    // resulting 3x3 OK system exactly (via fractions) gives lambda1=221/275=0.8036363636...,
    // lambda2=54/275=0.1963636364..., mu=0.433 exactly, giving
    // estimate=lambda1*10+lambda2*20=11.9636363636... and kriging
    // variance=lambda1*0.568+lambda2*0.9855+mu=1.0829818182... .
    void matchesHandComputedThreePointExample() {
        VariogramModel model;
        model.addStructure(NestedStructure{ModelType::Spherical, 1.0, 10.0, 10.0, 0.0});

        std::vector<DataPoint> neighbors;
        neighbors.push_back(DataPoint{4.0, 0.0, {10.0}, 1.0});
        neighbors.push_back(DataPoint{9.0, 0.0, {20.0}, 1.0});

        const auto result = ordinaryKrigingEstimate(neighbors, 0, 0.0, 0.0, model);

        QVERIFY(qAbs(result.estimate - 11.9636363636) < 1e-8);
        QVERIFY(qAbs(result.variance - 1.0829818182) < 1e-8);
    }

    void exactlyInterpolatesACoincidentNeighbor() {
        // Kriging is an exact interpolator: if the sole neighbor sits exactly at
        // the target location, the estimate must equal that neighbor's value
        // exactly, with zero kriging variance.
        VariogramModel model;
        model.addStructure(NestedStructure{ModelType::Spherical, 2.0, 50.0, 50.0, 0.0});

        std::vector<DataPoint> neighbors;
        neighbors.push_back(DataPoint{5.0, 5.0, {42.0}, 1.0});

        const auto result = ordinaryKrigingEstimate(neighbors, 0, 5.0, 5.0, model);

        QVERIFY(qAbs(result.estimate - 42.0) < 1e-9);
        QVERIFY(qAbs(result.variance) < 1e-9);
    }

    void uniformFieldEstimatesTheConstantRegardlessOfModel() {
        // The unbiasedness constraint (weights sum to 1) guarantees this for ANY
        // model/geometry, independent of the specific weights solved -- a strong,
        // model-agnostic sanity check.
        VariogramModel model;
        model.addStructure(NestedStructure{ModelType::Exponential, 3.0, 20.0, 20.0, 0.0});
        model.setNugget(0.5);

        std::vector<DataPoint> neighbors;
        neighbors.push_back(DataPoint{0.0, 0.0, {7.0}, 1.0});
        neighbors.push_back(DataPoint{10.0, 3.0, {7.0}, 1.0});
        neighbors.push_back(DataPoint{-4.0, 8.0, {7.0}, 1.0});

        const auto result = ordinaryKrigingEstimate(neighbors, 0, 2.0, 2.0, model);

        QVERIFY(qAbs(result.estimate - 7.0) < 1e-8);
    }

    void throwsOnEmptyNeighborList() {
        VariogramModel model;
        model.addStructure(NestedStructure{ModelType::Spherical, 1.0, 10.0, 10.0, 0.0});
        std::vector<DataPoint> neighbors;

        bool threw = false;
        try {
            ordinaryKrigingEstimate(neighbors, 0, 0.0, 0.0, model);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        QVERIFY(threw);
    }

    void throwsOnSingularSystemFromDuplicateNeighborLocations() {
        // Two neighbors at the exact same location produce two identical rows in
        // the kriging matrix (same gamma-to-everything, same gamma-to-target) --
        // a rank-deficient, numerically singular system.
        VariogramModel model;
        model.addStructure(NestedStructure{ModelType::Spherical, 1.0, 10.0, 10.0, 0.0});

        std::vector<DataPoint> neighbors;
        neighbors.push_back(DataPoint{3.0, 3.0, {1.0}, 1.0});
        neighbors.push_back(DataPoint{3.0, 3.0, {2.0}, 1.0}); // exact duplicate location

        bool threw = false;
        try {
            ordinaryKrigingEstimate(neighbors, 0, 0.0, 0.0, model);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        QVERIFY(threw);
    }
};

QTEST_MAIN(TestOrdinaryKriging)
#include "test_ordinary_kriging.moc"
```

- [ ] **Step 2: Wire the new test into CMake so it fails to build (proving the interface doesn't exist yet)**

Add to `VarioWinReborn/tests/CMakeLists.txt`, right after the existing `test_auto_fit`/`AutoFitTest`
block (after its closing `endif()`):

```cmake
add_executable(test_ordinary_kriging test_ordinary_kriging.cpp)
target_link_libraries(test_ordinary_kriging PRIVATE vw_model Qt6::Test)
add_test(NAME OrdinaryKrigingTest COMMAND test_ordinary_kriging)

if(WIN32)
    set_tests_properties(OrdinaryKrigingTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()
```

Run: `cmake --build VarioWinReborn/build --target test_ordinary_kriging`
Expected: FAIL — `vw/model/ordinary_kriging.hpp` doesn't exist yet.

- [ ] **Step 3: Create `ordinary_kriging.hpp`**

Create `VarioWinReborn/src/core/vw_model/include/vw/model/ordinary_kriging.hpp`:

```cpp
// VarioWinReborn/src/core/vw_model/include/vw/model/ordinary_kriging.hpp
#pragma once

#include <vector>

#include "vw/types/dataset.hpp"
#include "vw/types/variogram_model.hpp"

namespace vw::model {

struct KrigingResult {
    double estimate = 0.0;
    double variance = 0.0;
};

// Ordinary kriging point estimate at (targetX, targetY), using every point in
// `neighbors` (brute-force -- no search-neighborhood filtering) and
// semivariances from `model` via VariogramModel::evaluate(dx, dy) (the
// anisotropy-aware overload from Plan 11, so an anisotropic fitted model is
// honored correctly, not silently downgraded to isotropic). variableIndex
// selects which value in each DataPoint::values is estimated.
// DataPoint::weight (declustering weight) is NOT used -- ordinary kriging
// solves its own weights from the variogram model and point geometry alone,
// per standard OK theory; declustering weights only affect experimental
// variogram estimation (vw::variogram::computeExperimentalVariogram), not
// kriging.
//
// Uses the semivariance-direct matrix formulation (not the covariance-form
// conversion), required for correctness because ModelType::Power structures
// are unbounded (no finite total sill) -- see the design doc's "Kriging
// math" section for the full derivation and formulation-choice rationale.
//
// Throws std::invalid_argument if neighbors.empty(). Throws
// std::runtime_error if the kriging system is numerically singular (e.g. two
// neighbors at the exact same location) -- same failure convention as
// vw::model::autoFitUnivariate's internal Gaussian-elimination solver.
KrigingResult ordinaryKrigingEstimate(const std::vector<vw::DataPoint>& neighbors,
                                       int variableIndex, double targetX, double targetY,
                                       const vw::VariogramModel& model);

} // namespace vw::model
```

- [ ] **Step 4: Implement `ordinary_kriging.cpp`**

Create `VarioWinReborn/src/core/vw_model/src/ordinary_kriging.cpp`:

```cpp
// VarioWinReborn/src/core/vw_model/src/ordinary_kriging.cpp
#include "vw/model/ordinary_kriging.hpp"

#include <cmath>
#include <stdexcept>
#include <utility>

namespace vw::model {

namespace {

// Gaussian elimination with partial pivoting for a small dense symmetric
// system A*x=b. A fresh copy of the same algorithm privately used in
// auto_fit.cpp (that copy is anonymous-namespace-local to that translation
// unit and not declared in auto_fit.hpp, so it cannot be reused directly
// here without changing auto_fit.cpp's module boundary -- see the design
// doc's "reusable solver?" investigation for why a fresh copy was chosen
// instead). A is passed by value (modified in place); throws on a
// near-singular pivot.
std::vector<double> solveLinearSystem(std::vector<std::vector<double>> A,
                                       std::vector<double> b) {
    const std::size_t n = b.size();
    for (std::size_t col = 0; col < n; ++col) {
        std::size_t pivotRow = col;
        double maxAbs = std::abs(A[col][col]);
        for (std::size_t row = col + 1; row < n; ++row) {
            if (std::abs(A[row][col]) > maxAbs) {
                maxAbs = std::abs(A[row][col]);
                pivotRow = row;
            }
        }
        if (maxAbs < 1e-12) {
            throw std::runtime_error(
                "ordinaryKrigingEstimate: singular kriging system (duplicate/coincident "
                "neighbor locations?)");
        }
        std::swap(A[col], A[pivotRow]);
        std::swap(b[col], b[pivotRow]);

        for (std::size_t row = col + 1; row < n; ++row) {
            const double factor = A[row][col] / A[col][col];
            for (std::size_t k = col; k < n; ++k) {
                A[row][k] -= factor * A[col][k];
            }
            b[row] -= factor * b[col];
        }
    }

    std::vector<double> x(n, 0.0);
    for (std::size_t i = n; i-- > 0;) {
        double sum = b[i];
        for (std::size_t k = i + 1; k < n; ++k) {
            sum -= A[i][k] * x[k];
        }
        x[i] = sum / A[i][i];
    }
    return x;
}

} // namespace

KrigingResult ordinaryKrigingEstimate(const std::vector<vw::DataPoint>& neighbors,
                                       int variableIndex, double targetX, double targetY,
                                       const vw::VariogramModel& model) {
    if (neighbors.empty()) {
        throw std::invalid_argument("ordinaryKrigingEstimate: neighbors must not be empty");
    }

    const std::size_t n = neighbors.size();
    const std::size_t systemSize = n + 1; // + 1 Lagrange multiplier row/column

    std::vector<std::vector<double>> gamma(systemSize, std::vector<double>(systemSize, 0.0));
    std::vector<double> rhs(systemSize, 0.0);

    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = 0; j < n; ++j) {
            gamma[i][j] = model.evaluate(neighbors[i].x - neighbors[j].x,
                                          neighbors[i].y - neighbors[j].y);
        }
        gamma[i][n] = 1.0;
        gamma[n][i] = 1.0;
        rhs[i] = model.evaluate(neighbors[i].x - targetX, neighbors[i].y - targetY);
    }
    gamma[n][n] = 0.0;
    rhs[n] = 1.0;

    const std::vector<double> solution = solveLinearSystem(gamma, rhs);

    KrigingResult result;
    for (std::size_t i = 0; i < n; ++i) {
        const double weight = solution[i];
        result.estimate +=
            weight * neighbors[i].values.at(static_cast<std::size_t>(variableIndex));
        result.variance += weight * rhs[i];
    }
    result.variance += solution[n]; // + Lagrange multiplier (mu)
    return result;
}

} // namespace vw::model
```

- [ ] **Step 5: Add the new source file to `vw_model`'s CMake target**

Modify `VarioWinReborn/src/core/vw_model/CMakeLists.txt` — change:

```cmake
add_library(vw_model STATIC
    src/auto_fit.cpp
)
```

to:

```cmake
add_library(vw_model STATIC
    src/auto_fit.cpp
    src/ordinary_kriging.cpp
)
```

- [ ] **Step 6: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R OrdinaryKrigingTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_ordinary_kriging && cd build-linux && ctest --output-on-failure -R OrdinaryKrigingTest"`
Expected on both: `100% tests passed`.

Then the full suite on both platforms:
Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 27`.

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/core/vw_model VarioWinReborn/tests/test_ordinary_kriging.cpp VarioWinReborn/tests/CMakeLists.txt
git commit -m "feat(model): add ordinaryKrigingEstimate (single-point OK solver)"
```

---

## Task 2: Leave-One-Out Cross-Validation

**Files:**
- Create: `VarioWinReborn/src/core/vw_model/include/vw/model/cross_validation.hpp`
- Create: `VarioWinReborn/src/core/vw_model/src/cross_validation.cpp`
- Modify: `VarioWinReborn/src/core/vw_model/CMakeLists.txt`
- Create: `VarioWinReborn/tests/test_cross_validation.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: Task 1's `vw::model::ordinaryKrigingEstimate`/`KrigingResult`.
- Produces: `vw::model::CrossValidationPointResult`, `vw::model::CrossValidationSummary`,
  `vw::model::CrossValidationResult`, and
  `vw::model::leaveOneOutCrossValidate(dataset, variableIndex, model)`. Consumed by Task 3's
  `ModelTabWidget::runCrossValidation()`.

- [ ] **Step 1: Write the failing tests**

Create `VarioWinReborn/tests/test_cross_validation.cpp`:

```cpp
// VarioWinReborn/tests/test_cross_validation.cpp
#include <QtTest>

#include <cmath>
#include <stdexcept>
#include <vector>

#include "vw/model/cross_validation.hpp"
#include "vw/model/ordinary_kriging.hpp"
#include "vw/types/dataset.hpp"
#include "vw/types/variogram_model.hpp"

using vw::DataPoint;
using vw::Dataset;
using vw::ModelType;
using vw::NestedStructure;
using vw::VariogramModel;
using vw::model::leaveOneOutCrossValidate;
using vw::model::ordinaryKrigingEstimate;

class TestCrossValidation : public QObject {
    Q_OBJECT
private slots:
    void uniformFieldProducesNearZeroErrorsEverywhere() {
        VariogramModel model;
        model.addStructure(NestedStructure{ModelType::Spherical, 2.0, 20.0, 20.0, 0.0});

        std::vector<DataPoint> points;
        points.push_back(DataPoint{0.0, 0.0, {5.0}, 1.0});
        points.push_back(DataPoint{10.0, 0.0, {5.0}, 1.0});
        points.push_back(DataPoint{0.0, 10.0, {5.0}, 1.0});
        points.push_back(DataPoint{10.0, 10.0, {5.0}, 1.0});
        Dataset dataset({"value"}, points);

        const auto result = leaveOneOutCrossValidate(dataset, 0, model);

        QCOMPARE(result.summary.pointCount, 4);
        QCOMPARE(result.summary.successCount, 4);
        QVERIFY(qAbs(result.summary.meanError) < 1e-8);
        QVERIFY(qAbs(result.summary.meanSquaredError) < 1e-8);
        for (const auto& p : result.points) {
            QVERIFY(p.ok);
            QVERIFY(qAbs(p.error) < 1e-8);
        }
    }

    void wrapperMatchesADirectOrdinaryKrigingCallForOnePoint() {
        // Proves leaveOneOutCrossValidate is exactly repeated application of
        // ordinaryKrigingEstimate against "every other point" -- not a separate,
        // undocumented algorithm.
        VariogramModel model;
        model.addStructure(NestedStructure{ModelType::Exponential, 3.0, 15.0, 15.0, 0.0});

        std::vector<DataPoint> points;
        points.push_back(DataPoint{0.0, 0.0, {8.0}, 1.0});   // target under test: index 0
        points.push_back(DataPoint{4.0, 0.0, {10.0}, 1.0});
        points.push_back(DataPoint{0.0, 9.0, {14.0}, 1.0});
        points.push_back(DataPoint{-6.0, -2.0, {6.0}, 1.0});
        Dataset dataset({"value"}, points);

        std::vector<DataPoint> neighborsOfFirst = {points[1], points[2], points[3]};
        const auto direct = ordinaryKrigingEstimate(neighborsOfFirst, 0, 0.0, 0.0, model);

        const auto result = leaveOneOutCrossValidate(dataset, 0, model);

        QVERIFY(result.points[0].ok);
        QVERIFY(qAbs(result.points[0].estimate - direct.estimate) < 1e-9);
        QVERIFY(qAbs(result.points[0].krigingVariance - direct.variance) < 1e-9);
        QVERIFY(qAbs(result.points[0].error - (direct.estimate - 8.0)) < 1e-9);
    }

    void duplicateLocationCausesSingularSystemsForOtherPointsButNotItself() {
        VariogramModel model;
        model.addStructure(NestedStructure{ModelType::Spherical, 2.0, 20.0, 20.0, 0.0});

        std::vector<DataPoint> points;
        points.push_back(DataPoint{0.0, 0.0, {5.0}, 1.0});  // P0
        points.push_back(DataPoint{0.0, 0.0, {9.0}, 1.0});  // P1, exact duplicate of P0's location
        points.push_back(DataPoint{10.0, 0.0, {7.0}, 1.0}); // P2
        points.push_back(DataPoint{0.0, 10.0, {3.0}, 1.0}); // P3
        Dataset dataset({"value"}, points);

        const auto result = leaveOneOutCrossValidate(dataset, 0, model);

        QCOMPARE(result.summary.pointCount, 4);
        // Removing P0 (or P1) leaves the OTHER duplicate as a single, ordinary
        // neighbor among P2/P3 -- no duplicate PAIR remains among the neighbors,
        // so those two solves succeed. Removing P2 (or P3) leaves BOTH P0 and P1
        // in the neighbor set simultaneously -- an exact-duplicate-location pair,
        // which is singular (same failure mode as
        // test_ordinary_kriging.cpp's throwsOnSingularSystemFromDuplicateNeighborLocations,
        // exercised here through the LOOCV wrapper's per-point catch-and-skip).
        QVERIFY(result.points[0].ok);
        QVERIFY(result.points[1].ok);
        QVERIFY(!result.points[2].ok);
        QVERIFY(!result.points[3].ok);
        QCOMPARE(result.summary.successCount, 2);
    }

    void throwsWhenDatasetHasFewerThanTwoPoints() {
        VariogramModel model;
        model.addStructure(NestedStructure{ModelType::Spherical, 1.0, 10.0, 10.0, 0.0});

        std::vector<DataPoint> points;
        points.push_back(DataPoint{0.0, 0.0, {1.0}, 1.0});
        Dataset dataset({"value"}, points);

        bool threw = false;
        try {
            leaveOneOutCrossValidate(dataset, 0, model);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        QVERIFY(threw);
    }
};

QTEST_MAIN(TestCrossValidation)
#include "test_cross_validation.moc"
```

- [ ] **Step 2: Wire the new test into CMake so it fails to build**

Add to `VarioWinReborn/tests/CMakeLists.txt`, right after the `OrdinaryKrigingTest` block added in
Task 1:

```cmake
add_executable(test_cross_validation test_cross_validation.cpp)
target_link_libraries(test_cross_validation PRIVATE vw_model Qt6::Test)
add_test(NAME CrossValidationTest COMMAND test_cross_validation)

if(WIN32)
    set_tests_properties(CrossValidationTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()
```

Run: `cmake --build VarioWinReborn/build --target test_cross_validation`
Expected: FAIL — `vw/model/cross_validation.hpp` doesn't exist yet.

- [ ] **Step 3: Create `cross_validation.hpp`**

Create `VarioWinReborn/src/core/vw_model/include/vw/model/cross_validation.hpp`:

```cpp
// VarioWinReborn/src/core/vw_model/include/vw/model/cross_validation.hpp
#pragma once

#include <vector>

#include "vw/types/dataset.hpp"
#include "vw/types/variogram_model.hpp"

namespace vw::model {

struct CrossValidationPointResult {
    double x = 0.0;
    double y = 0.0;
    double actual = 0.0;
    double estimate = 0.0;
    double error = 0.0;             // estimate - actual
    double krigingVariance = 0.0;
    double standardizedError = 0.0; // error / sqrt(krigingVariance); 0.0 if !ok
    bool ok = false;                // false if this point's OK system was singular (e.g. a
                                     // duplicate/coincident neighbor location) -- excluded from
                                     // summary statistics below, but still listed here
};

struct CrossValidationSummary {
    int pointCount = 0;    // total points in the dataset
    int successCount = 0;  // points where ok == true (used for every statistic below)
    double meanError = 0.0;
    double meanSquaredError = 0.0;
    double meanStandardizedError = 0.0;
    double stdDevStandardizedError = 0.0; // sample stddev (successCount-1 denominator); 0.0 if
                                           // successCount < 2. Ideally near 1.0 for a
                                           // well-calibrated model (meanStandardizedError near 0.0).
};

struct CrossValidationResult {
    std::vector<CrossValidationPointResult> points; // same order as dataset.points()
    CrossValidationSummary summary;
};

// Leave-one-out cross-validation: for each point in `dataset`, removes it,
// estimates its value via ordinaryKrigingEstimate from every other point
// using `model` (brute-force, no search-neighborhood filtering), and records
// per-point error statistics. variableIndex selects which value in each
// DataPoint::values is validated (Project always uses 0 today). A single
// point whose kriging system is singular (e.g. a duplicate/coincident
// location among its remaining neighbors) is marked ok=false and excluded
// from summary statistics, not allowed to abort the whole run. Throws
// std::invalid_argument if dataset.pointCount() < 2 (need at least one
// neighbor remaining after removing the target point).
CrossValidationResult leaveOneOutCrossValidate(const vw::Dataset& dataset, int variableIndex,
                                                const vw::VariogramModel& model);

} // namespace vw::model
```

- [ ] **Step 4: Implement `cross_validation.cpp`**

Create `VarioWinReborn/src/core/vw_model/src/cross_validation.cpp`:

```cpp
// VarioWinReborn/src/core/vw_model/src/cross_validation.cpp
#include "vw/model/cross_validation.hpp"

#include <cmath>
#include <stdexcept>

#include "vw/model/ordinary_kriging.hpp"

namespace vw::model {

CrossValidationResult leaveOneOutCrossValidate(const vw::Dataset& dataset, int variableIndex,
                                                const vw::VariogramModel& model) {
    const auto& points = dataset.points();
    if (points.size() < 2) {
        throw std::invalid_argument(
            "leaveOneOutCrossValidate: dataset must have at least 2 points (need >= 1 "
            "neighbor remaining after removing the target point)");
    }

    CrossValidationResult result;
    result.points.reserve(points.size());

    for (std::size_t target = 0; target < points.size(); ++target) {
        std::vector<vw::DataPoint> neighbors;
        neighbors.reserve(points.size() - 1);
        for (std::size_t j = 0; j < points.size(); ++j) {
            if (j != target) {
                neighbors.push_back(points[j]);
            }
        }

        CrossValidationPointResult pointResult;
        pointResult.x = points[target].x;
        pointResult.y = points[target].y;
        pointResult.actual = points[target].values.at(static_cast<std::size_t>(variableIndex));

        try {
            const KrigingResult kriging = ordinaryKrigingEstimate(
                neighbors, variableIndex, points[target].x, points[target].y, model);
            pointResult.estimate = kriging.estimate;
            pointResult.krigingVariance = kriging.variance;
            pointResult.error = kriging.estimate - pointResult.actual;
            pointResult.standardizedError =
                (kriging.variance > 0.0) ? (pointResult.error / std::sqrt(kriging.variance)) : 0.0;
            pointResult.ok = true;
        } catch (const std::runtime_error&) {
            pointResult.ok = false;
        }

        result.points.push_back(pointResult);
    }

    result.summary.pointCount = static_cast<int>(points.size());
    int successCount = 0;
    double sumError = 0.0;
    double sumSquaredError = 0.0;
    double sumStandardizedError = 0.0;
    for (const auto& p : result.points) {
        if (!p.ok) continue;
        ++successCount;
        sumError += p.error;
        sumSquaredError += p.error * p.error;
        sumStandardizedError += p.standardizedError;
    }
    result.summary.successCount = successCount;
    if (successCount > 0) {
        result.summary.meanError = sumError / successCount;
        result.summary.meanSquaredError = sumSquaredError / successCount;
        result.summary.meanStandardizedError = sumStandardizedError / successCount;
    }
    if (successCount > 1) {
        double sumSqDevFromMean = 0.0;
        for (const auto& p : result.points) {
            if (!p.ok) continue;
            const double dev = p.standardizedError - result.summary.meanStandardizedError;
            sumSqDevFromMean += dev * dev;
        }
        result.summary.stdDevStandardizedError = std::sqrt(sumSqDevFromMean / (successCount - 1));
    }

    return result;
}

} // namespace vw::model
```

- [ ] **Step 5: Add the new source file to `vw_model`'s CMake target**

Modify `VarioWinReborn/src/core/vw_model/CMakeLists.txt` — change:

```cmake
add_library(vw_model STATIC
    src/auto_fit.cpp
    src/ordinary_kriging.cpp
)
```

to:

```cmake
add_library(vw_model STATIC
    src/auto_fit.cpp
    src/ordinary_kriging.cpp
    src/cross_validation.cpp
)
```

- [ ] **Step 6: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R CrossValidationTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_cross_validation && cd build-linux && ctest --output-on-failure -R CrossValidationTest"`
Expected on both: `100% tests passed`.

Then the full suite on both platforms:
Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 28`.

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/core/vw_model VarioWinReborn/tests/test_cross_validation.cpp VarioWinReborn/tests/CMakeLists.txt
git commit -m "feat(model): add leaveOneOutCrossValidate (LOOCV via ordinary kriging)"
```

---

## Task 3: Model Tab GUI — "Cross-Validate" Button

**Files:**
- Modify: `VarioWinReborn/src/gui/ModelTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/ModelTabWidget.cpp`
- Modify: `VarioWinReborn/tests/test_model_tab_widget.cpp`

**Interfaces:**
- Consumes: Task 2's `vw::model::leaveOneOutCrossValidate`/`CrossValidationResult`.
- Produces: `bool ModelTabWidget::runCrossValidation()` (public slot, testable without a dialog,
  same convention as `runAutoFit()`), a `cvResultsTable` `QTableWidget`, and a `cvSummaryLabel`
  `QLabel`.

- [ ] **Step 1: Write the failing tests**

Add to `VarioWinReborn/tests/test_model_tab_widget.cpp`, inside `TestModelTabWidget` (add these two
tests right after `refreshFromProjectPopulatesStructureTableFromExternallySetModel`, before the
closing `};`):

```cpp
    void crossValidateRequiresDatasetAndModel() {
        Project project;
        ModelTabWidget widget(&project);
        QVERIFY(!widget.runCrossValidation()); // no dataset, no model yet
    }

    void crossValidatePopulatesResultsTableAndSummary() {
        // Uses the small 4-point fixtures/points.csv, NOT fixtures/GOSSAN.DAT --
        // LOOCV's documented O(n^4) brute-force cost (design doc's Performance
        // note) would make a 546-point run far too slow for a routine unit test.
        Project project;
        QVERIFY(project.loadVectorFile("fixtures/points.csv"));

        ModelTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("nuggetSpin")->setValue(0.5);
        widget.addStructure();
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 1))->setValue(2.0);    // sill
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 2))->setValue(1000.0); // range

        QVERIFY(widget.runCrossValidation());

        auto* cvTable = widget.findChild<QTableWidget*>("cvResultsTable");
        QVERIFY(cvTable != nullptr);
        QCOMPARE(cvTable->rowCount(), static_cast<int>(project.dataset()->pointCount()));
        QCOMPARE(cvTable->columnCount(), 7); // X, Y, Actual, Estimate, Error, Kriging Variance, Standardized Error

        auto* summaryLabel = widget.findChild<QLabel*>("cvSummaryLabel");
        QVERIFY(summaryLabel != nullptr);
        QVERIFY(!summaryLabel->text().isEmpty());
    }
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_model_tab_widget`
Expected: FAIL — `ModelTabWidget::runCrossValidation()` doesn't exist yet.

- [ ] **Step 3: Extend `ModelTabWidget.hpp`**

Add to the `public slots:` section, right after `runAutoFit`:

```cpp
    // Runs leave-one-out cross-validation (via ordinary kriging) against the
    // project's dataset and current model, populating cvResultsTable_/
    // cvSummaryLabel_. Returns false (nothing changed) if there's no dataset,
    // fewer than 2 points, or no model with at least one structure yet.
    bool runCrossValidation();
```

Add to the `private:` section, alongside the existing member variables:

```cpp
    QPushButton* crossValidateButton_;
    QTableWidget* cvResultsTable_;
    QLabel* cvSummaryLabel_;
```

- [ ] **Step 4: Extend `ModelTabWidget.cpp`**

Add `#include "vw/model/cross_validation.hpp"` to the includes at the top, alongside the existing
`#include "vw/model/auto_fit.hpp"`.

In the constructor, right after the existing `autoFitButton_ = new QPushButton("Auto-fit", this);`
line, add:

```cpp
    crossValidateButton_ = new QPushButton("Cross-Validate", this);
```

Right after the existing `fitScoreTable_->horizontalHeader()->setStretchLastSection(true);` line,
add:

```cpp
    cvResultsTable_ = new QTableWidget(0, 7, this);
    cvResultsTable_->setObjectName("cvResultsTable");
    cvResultsTable_->setHorizontalHeaderLabels(
        {"X", "Y", "Actual", "Estimate", "Error", "Kriging Variance", "Standardized Error"});
    cvResultsTable_->horizontalHeader()->setStretchLastSection(true);

    cvSummaryLabel_ = new QLabel(this);
    cvSummaryLabel_->setObjectName("cvSummaryLabel");
    cvSummaryLabel_->setWordWrap(true);
```

Right after the existing `buttonRow->addWidget(autoFitButton_);` line, add:

```cpp
    buttonRow->addWidget(crossValidateButton_);
```

Right after the existing `layout->addWidget(fitScoreTable_);` line, add:

```cpp
    layout->addWidget(cvResultsTable_);
    layout->addWidget(cvSummaryLabel_);
```

Right after the existing
`connect(autoFitButton_, &QPushButton::clicked, this, &ModelTabWidget::runAutoFit);` line, add:

```cpp
    connect(crossValidateButton_, &QPushButton::clicked, this,
            &ModelTabWidget::runCrossValidation);
```

Add this method to `ModelTabWidget.cpp`, after `runAutoFit`:

```cpp
bool ModelTabWidget::runCrossValidation() {
    if (!project_->hasDataset() || project_->dataset()->pointCount() < 2) {
        statusLabel_->setText("Cross-validation failed: load at least 2 data points first.");
        return false;
    }
    if (!project_->hasModel() || project_->model()->structures().empty()) {
        statusLabel_->setText("Cross-validation failed: add at least one structure first.");
        return false;
    }

    vw::model::CrossValidationResult result;
    try {
        result = vw::model::leaveOneOutCrossValidate(*project_->dataset(), 0, *project_->model());
    } catch (const std::exception& e) {
        statusLabel_->setText("Cross-validation failed: " + QString::fromStdString(e.what()));
        return false;
    }

    cvResultsTable_->setRowCount(static_cast<int>(result.points.size()));
    for (std::size_t i = 0; i < result.points.size(); ++i) {
        const auto& p = result.points[i];
        const int row = static_cast<int>(i);
        cvResultsTable_->setItem(row, 0, new QTableWidgetItem(QString::number(p.x)));
        cvResultsTable_->setItem(row, 1, new QTableWidgetItem(QString::number(p.y)));
        cvResultsTable_->setItem(row, 2, new QTableWidgetItem(QString::number(p.actual)));
        if (p.ok) {
            cvResultsTable_->setItem(row, 3, new QTableWidgetItem(QString::number(p.estimate)));
            cvResultsTable_->setItem(row, 4, new QTableWidgetItem(QString::number(p.error)));
            cvResultsTable_->setItem(
                row, 5, new QTableWidgetItem(QString::number(p.krigingVariance)));
            cvResultsTable_->setItem(
                row, 6, new QTableWidgetItem(QString::number(p.standardizedError)));
        } else {
            for (int col = 3; col <= 6; ++col) {
                cvResultsTable_->setItem(row, col, new QTableWidgetItem("skipped (singular)"));
            }
        }
    }

    cvSummaryLabel_->setText(
        QString("Cross-validated %1/%2 points. Mean error: %3, MSE: %4, mean standardized "
                "error: %5, stddev standardized error: %6 (ideally near 0 and near 1 "
                "respectively for a well-fitted model).")
            .arg(result.summary.successCount)
            .arg(result.summary.pointCount)
            .arg(result.summary.meanError)
            .arg(result.summary.meanSquaredError)
            .arg(result.summary.meanStandardizedError)
            .arg(result.summary.stdDevStandardizedError));

    statusLabel_->setText(QString("Cross-validation complete (%1/%2 points succeeded).")
                               .arg(result.summary.successCount)
                               .arg(result.summary.pointCount));
    return true;
}
```

- [ ] **Step 5: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R ModelTabWidgetTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_model_tab_widget && cd build-linux && ctest --output-on-failure -R ModelTabWidgetTest"`
Expected on both: `100% tests passed`.

Then the full suite on both platforms:
Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 28`.

- [ ] **Step 6: Commit**

```bash
git add VarioWinReborn/src/gui/ModelTabWidget.hpp VarioWinReborn/src/gui/ModelTabWidget.cpp VarioWinReborn/tests/test_model_tab_widget.cpp
git commit -m "feat(gui): add Cross-Validate button to Model tab (LOOCV results table + summary)"
```

---

## Self-Review Notes

**Spec coverage:** design doc's semivariance-direct matrix formulation, the hand-computed 3-point
ground-truth example, the "no reusable solveLinearSystem" investigation and fresh-copy decision,
declustering-weight exclusion, singular-point skip-not-abort handling, and the Model-tab GUI
placement are all covered by name.

**Placeholder scan:** none — every step has complete, compilable code, including the full
`ordinaryKrigingEstimate`/`leaveOneOutCrossValidate` implementations and
`ModelTabWidget::runCrossValidation`'s full body.

**Type consistency:** `vw::model::KrigingResult` (Task 1) consumed identically by
`vw::model::CrossValidationPointResult`'s construction (Task 2); `vw::DataPoint`/`vw::Dataset`/
`vw::VariogramModel` field/method names match their existing header declarations exactly (re-read
from `dataset.hpp`/`variogram_model.hpp` before writing this plan, not assumed).

**Ground-truth test, not just internal consistency:** `matchesHandComputedThreePointExample`
(Task 1) is derived independently by hand (exact fractions, not just re-running the same code) in
the design doc and reproduced verbatim as the test's expected values — this is the specific,
non-negotiable requirement from the task that spawned this plan, not an afterthought.

**Cross-platform:** verified on both Windows and Linux per task, same practice as Plans 6-12. No
platform-specific code is introduced (pure C++/Qt6 Core, same as `auto_fit.cpp`).

**Performance is a documented, accepted tradeoff, not an oversight:** the design doc's Performance
note and this plan's Global Constraints both call out LOOCV's `O(n^4)` brute-force cost explicitly,
and the GUI test deliberately uses a 4-point fixture instead of the 546-point one used elsewhere in
this suite, specifically because of that documented cost — not a silent scope-narrowing.

---

**Plan complete and saved to `docs/superpowers/plans/2026-07-23-variowin-reborn-loocv.md`.**
