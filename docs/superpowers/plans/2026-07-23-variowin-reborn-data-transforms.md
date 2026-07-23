# VarioWin Reborn — Data Transforms (Plan 13 of N) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Let a user apply a **Log** or **Normal-Score** transform to the loaded dataset's value
column, from the Data tab, before computing an experimental variogram — standard geostatistical
practice for skewed data. Design doc:
`docs/superpowers/specs/2026-07-23-variowin-reborn-data-transforms-design.md` — read it first; this
plan implements it directly, no re-derivation of decisions here.

**Scope decisions, made explicitly (see design doc for full rationale):**
- **Log transform** is `ln(value + shift)`, `shift` a user-supplied constant (default `0.0`).
  Guards, doesn't silently clamp: fails cleanly (no mutation) if `value + shift <= 0` for any point.
- **Normal-score transform** is rank-based (weighted Hazen plotting position + average-rank tie
  breaking + Acklam's inverse-normal-CDF approximation), matching GSLIB's `nscore.f` convention. It
  reads each point's **current weight** (`1.0` if undeclustered, else the declustered weight) — this
  is *why* declustering, if used, must run before the transform. A stored, sorted forward mapping
  (`vw::transform::NormalScoreLookupEntry`) is kept for a possible future back-transform, but nothing
  today consumes it (this codebase has no kriging/estimation step; the transform only affects
  variogram computation and everything downstream of it — see design doc's "Forward-only" section,
  grounded in reading the actual GSLIB/GeoTIFF export code, not assumed).
- **Re-declustering after a transform resets the transform to `None`** (restoring untransformed
  values) — a deliberate invalidation, since the transform may have been built from now-stale
  weights. The user must explicitly re-click "Apply Transform".
- **The transform is part of `Project`'s save/load recipe** (kind + log shift only — the lookup
  table is recomputed on replay, matching Plan 12's "persist the recipe, not derived results"
  philosophy for decluster/variogram/model).
- A new small core library, **`vw_transform`**, houses the pure transform math
  (`vw::transform::applyLogTransform`/`applyNormalScoreTransform`/`inverseNormalCdf`), independent of
  `Project`/Qt — same pattern as `vw_geometry`/`vw_variogram`/`vw_model`.

**Architecture:** `Project` gains `originalValues_` (the raw, as-loaded value column, kept
separately so transforms always re-derive cleanly rather than compounding), `dataTransform_`/
`dataTransformLogShift_` (the recipe), and `normalScoreLookupTable_` (derived, not persisted).
`Project::applyTransform(kind, logShift)` mutates `dataset_`'s values in place and reuses the
**existing** `datasetChanged()`/`variogramChanged()` signals — no new signal, no new tab wiring
needed beyond the Data tab's own controls (every tab that already reacts to `datasetChanged`
reacts correctly, exactly as `declusterCell`'s existing in-place weight mutation already does).
`DataTabWidget` gains a "Transform" group box (combo + log-shift spin + button + status label)
placed after the existing "Cell Declustering" group, and `refreshFromProject()` is extended to
restore it. `Project::saveToFile`/`loadFromFile` gain a `"transform"` JSON section, replayed
between the decluster and variogram replay steps.

## Global Constraints

Same dual-platform practice as Plans 6-12:
- Windows (no new dependency, but Task 1 adds a new CMake subdirectory + test executable, so
  **reconfigure** before the first build of this plan):
  `cmake -S VarioWinReborn -B VarioWinReborn/build -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64 -DVCPKG_TARGET_TRIPLET=x64-windows`
  then `cmake --build VarioWinReborn/build --config Debug` then
  `ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`.
- Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake -S . -B build-linux -G Ninja && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
  (the `-S . -B build-linux -G Ninja` reconfigure is safe/idempotent to re-run every time; only
  strictly required the first time Task 1's new CMakeLists.txt entries need to be picked up).
- A task is not done until both pass. **No manual launching of `VarioWinReborn.exe`/the Linux
  binary** — `ctest` only.
- **Ctest count grows by exactly 1 over this plan**, from 26 to **27**: Task 1 adds one new test
  executable (`test_data_transform` / `DataTransformTest`). Tasks 2 and 3 add tests to *existing*
  executables (`test_project`, `test_data_tab_widget`) — no further growth in registered test count.

**Dependency map:** Task 1 (`vw_transform` core library) blocks Task 2 (`Project` integration needs
`vw::transform::TransformKind` etc. to exist). Task 2 blocks Task 3 (GUI wiring calls
`Project::applyTransform`/`dataTransform()`/`dataTransformLogShift()`). Strictly sequential — same
reasoning as Plan 12 (small, shared-file-heavy for Tasks 2-3, not worth worktree-isolation overhead).

---

## Task 1: `vw_transform` Core Library — Log + Normal-Score Math

**Files:**
- Create: `VarioWinReborn/src/core/vw_transform/CMakeLists.txt`
- Create: `VarioWinReborn/src/core/vw_transform/include/vw/transform/data_transform.hpp`
- Create: `VarioWinReborn/src/core/vw_transform/src/data_transform.cpp`
- Modify: `VarioWinReborn/src/core/CMakeLists.txt`
- Create: `VarioWinReborn/tests/test_data_transform.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Produces: `vw::transform::TransformKind` (`None`/`Log`/`NormalScore`),
  `vw::transform::NormalScoreLookupEntry` (`originalValue`/`transformedValue`),
  `vw::transform::applyLogTransform(values, shift)` (throws `std::invalid_argument` on a
  non-positive shifted value), `vw::transform::applyNormalScoreTransform(values, weights,
  lookupTableOut)`, `vw::transform::inverseNormalCdf(p)`. Consumed by Task 2's
  `Project::applyTransform`.

- [ ] **Step 1: Write the failing tests**

Create `VarioWinReborn/tests/test_data_transform.cpp`:

```cpp
// VarioWinReborn/tests/test_data_transform.cpp
#include <QtTest>

#include <cmath>

#include "vw/transform/data_transform.hpp"

class TestDataTransform : public QObject {
    Q_OBJECT
private slots:
    void logTransformIsExactForExpConstructedInputs() {
        // ln(e^k) = k exactly (up to floating precision) for any k -- a
        // self-consistent construction that needs no memorized constants.
        const std::vector<double> values = {1.0, std::exp(1.0), std::exp(2.0), std::exp(3.0)};
        const auto result = vw::transform::applyLogTransform(values, 0.0);
        QCOMPARE(result.size(), std::size_t(4));
        QVERIFY(std::abs(result[0] - 0.0) < 1e-9);
        QVERIFY(std::abs(result[1] - 1.0) < 1e-9);
        QVERIFY(std::abs(result[2] - 2.0) < 1e-9);
        QVERIFY(std::abs(result[3] - 3.0) < 1e-9);
    }

    void logTransformAppliesShiftBeforeTakingLog() {
        // (-4 + 5) = 1 -> ln(1) = 0. ((e^2 - 5) + 5) = e^2 -> ln(e^2) = 2.
        const std::vector<double> values = {-4.0, std::exp(2.0) - 5.0};
        const auto result = vw::transform::applyLogTransform(values, 5.0);
        QVERIFY(std::abs(result[0] - 0.0) < 1e-9);
        QVERIFY(std::abs(result[1] - 2.0) < 1e-9);
    }

    void logTransformThrowsOnNonPositiveShiftedValue() {
        const std::vector<double> values = {1.0, -5.0, 3.0};
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument,
                                  vw::transform::applyLogTransform(values, 0.0));
    }

    void logTransformThrowsOnExactZeroShiftedValue() {
        // value + shift == 0 is the boundary: ln(0) is undefined, must throw,
        // not silently produce -infinity.
        const std::vector<double> values = {0.0};
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument,
                                  vw::transform::applyLogTransform(values, 0.0));
    }

    void inverseNormalCdfIsZeroAtExactlyOneHalf() {
        // Exact mathematical identity, not an approximation artifact: the
        // standard normal's median is 0, and Acklam's formula's central
        // branch multiplies its whole numerator by (p - 0.5), which is
        // exactly 0 at p == 0.5.
        QVERIFY(std::abs(vw::transform::inverseNormalCdf(0.5) - 0.0) < 1e-12);
    }

    void inverseNormalCdfMatchesWellKnownQuantiles() {
        // Widely-tabulated standard normal quantiles (every intro stats
        // reference), checked with a deliberately generous tolerance so this
        // targets real implementation bugs (sign errors, wrong branch, wrong
        // formula) rather than approximation noise.
        QVERIFY(std::abs(vw::transform::inverseNormalCdf(0.9) - 1.2816) < 0.01);
        QVERIFY(std::abs(vw::transform::inverseNormalCdf(0.1) - (-1.2816)) < 0.01);
        QVERIFY(std::abs(vw::transform::inverseNormalCdf(0.75) - 0.6745) < 0.01);
        QVERIFY(std::abs(vw::transform::inverseNormalCdf(0.25) - (-0.6745)) < 0.01);
    }

    void normalScoreTransformOfSymmetricFiveInputsIsAntisymmetricAroundMedian() {
        // Unweighted n=5, distinct values -> plotting positions are exactly
        // (0.1, 0.3, 0.5, 0.7, 0.9), symmetric about p=0.5. The median must
        // transform to exactly 0, and the pairs must be exact negatives of
        // each other (up to the approximation's own symmetry) -- an
        // invariant of Phi^-1's symmetry, independent of memorized digits.
        const std::vector<double> values = {10.0, 20.0, 30.0, 40.0, 50.0};
        const std::vector<double> weights(5, 1.0);
        const auto result = vw::transform::applyNormalScoreTransform(values, weights);

        QCOMPARE(result.size(), std::size_t(5));
        QVERIFY(std::abs(result[2]) < 1e-9); // median (value 30) -> z == 0

        QVERIFY(std::abs(result[0] + result[4]) < 1e-6); // p=0.1 vs p=0.9
        QVERIFY(std::abs(result[1] + result[3]) < 1e-6); // p=0.3 vs p=0.7

        // Strictly increasing in input order.
        QVERIFY(result[0] < result[1]);
        QVERIFY(result[1] < result[2]);
        QVERIFY(result[2] < result[3]);
        QVERIFY(result[3] < result[4]);

        // Sanity magnitude check against the well-known z_0.90 quantile.
        QVERIFY(std::abs(result[4] - 1.2816) < 0.01);
    }

    void normalScoreTransformGivesTiedValuesIdenticalOutputAndAveragesTheirRank() {
        // Unweighted n=5, values = [10, 20, 20, 30, 40] (index 1 and 2 tied).
        // Hand-derived plotting positions:
        //   {10}: p=(0+0.5)/5=0.1        -> z ~ -1.2816
        //   {20,20}: p=(1+1.0)/5=0.4     -> z ~ -0.2533 (shared by both)
        //   {30}: p=(3+0.5)/5=0.7        -> z ~ 0.5244
        //   {40}: p=(4+0.5)/5=0.9        -> z ~ 1.2816
        const std::vector<double> values = {10.0, 20.0, 20.0, 30.0, 40.0};
        const std::vector<double> weights(5, 1.0);
        std::vector<vw::transform::NormalScoreLookupEntry> lookup;
        const auto result = vw::transform::applyNormalScoreTransform(values, weights, &lookup);

        QCOMPARE(result[1], result[2]); // exact equality: same computed z written to both
        QVERIFY(std::abs(result[0] - (-1.2816)) < 0.01);
        QVERIFY(std::abs(result[1] - (-0.2533)) < 0.01);
        QVERIFY(std::abs(result[3] - 0.5244) < 0.01);
        QVERIFY(std::abs(result[4] - 1.2816) < 0.01);

        QCOMPARE(lookup.size(), std::size_t(4)); // 4 unique values: 10, 20, 30, 40
        QCOMPARE(lookup[1].originalValue, 20.0);
        QCOMPARE(lookup[1].transformedValue, result[1]);
    }

    void normalScoreTransformIsInvariantToOverallWeightScale() {
        // Only the RATIO of weights should matter, not their absolute scale
        // -- {1,1,2} and {10,10,20} describe the same relative weighting.
        const std::vector<double> values = {1.0, 2.0, 3.0};
        const auto a = vw::transform::applyNormalScoreTransform(values, {1.0, 1.0, 2.0});
        const auto b = vw::transform::applyNormalScoreTransform(values, {10.0, 10.0, 20.0});
        for (std::size_t i = 0; i < 3; ++i) {
            QVERIFY(std::abs(a[i] - b[i]) < 1e-9);
        }
    }

    void normalScoreTransformGivingMoreWeightToLargerValuesLowersSmallerValuesRank() {
        // Giving the largest point double weight pulls the cumulative-
        // probability mass upward, which must LOWER the plotting position
        // (and therefore the transformed value) of every point below it --
        // this is precisely the declustering-bias-correction property the
        // design doc's "Declustering interaction" section describes, checked
        // here as a monotonic comparative property (needs no memorized
        // quantile digits, only that inverseNormalCdf is monotonic, which is
        // true of any correct CDF inverse).
        const std::vector<double> values = {1.0, 2.0, 3.0};
        const auto unweighted = vw::transform::applyNormalScoreTransform(values, {1.0, 1.0, 1.0});
        const auto weighted = vw::transform::applyNormalScoreTransform(values, {1.0, 1.0, 2.0});
        QVERIFY(weighted[0] < unweighted[0]);
        // The doubled-weight point itself lands on the well-known z_0.75
        // quantile: p = (2 + 1.0) / 4 = 0.75.
        QVERIFY(std::abs(weighted[2] - 0.6745) < 0.01);
    }

    void normalScoreTransformOfEmptyInputReturnsEmptyOutput() {
        std::vector<vw::transform::NormalScoreLookupEntry> lookup;
        const auto result = vw::transform::applyNormalScoreTransform({}, {}, &lookup);
        QVERIFY(result.empty());
        QVERIFY(lookup.empty());
    }
};

QTEST_MAIN(TestDataTransform)
#include "test_data_transform.moc"
```

- [ ] **Step 2: Run tests to verify they fail**

They can't even compile yet (`vw/transform/data_transform.hpp` doesn't exist, and no CMake target
exists to build `test_data_transform.cpp` at all). Confirm by attempting:
`cmake --build VarioWinReborn/build --target test_data_transform`
Expected: FAIL — no such target (until Step 5's CMake edits are in place, this file isn't even
wired into the build).

- [ ] **Step 3: Create `data_transform.hpp`**

Create `VarioWinReborn/src/core/vw_transform/include/vw/transform/data_transform.hpp`:

```cpp
// VarioWinReborn/src/core/vw_transform/include/vw/transform/data_transform.hpp
#pragma once

#include <cstddef>
#include <vector>

namespace vw::transform {

enum class TransformKind { None, Log, NormalScore };

// One (originalValue, transformedValue) sample of the forward normal-score
// mapping, sorted by originalValue ascending, with duplicate originalValues
// collapsed to a single entry (tied points all receive the same transformed
// value under the average-rank convention -- see applyNormalScoreTransform).
// Stored to enable a possible future back-transform (linear interpolation
// between entries); nothing in this codebase consumes it yet -- see the
// design doc's "Forward-only, no back-transform bookkeeping needed today".
struct NormalScoreLookupEntry {
    double originalValue = 0.0;
    double transformedValue = 0.0;
};

// Returns ln(value + shift) for every value, same order/size as `values`.
// Throws std::invalid_argument (naming the offending point's index/value) if
// value + shift <= 0 for ANY point -- never silently clamps or skips a
// point, and never mutates/returns a partial result on failure.
std::vector<double> applyLogTransform(const std::vector<double>& values, double shift);

// Rank-based transform to a standard normal distribution, honoring
// per-point weights (weights.size() must equal values.size(); pass all 1.0
// for an unweighted/undeclustered dataset -- the formula below then reduces
// exactly to the standard unweighted (rank - 0.5)/n Hazen plotting
// position).
//
// Algorithm (matches GSLIB's nscore.f convention):
//   1. Sort points by value ascending.
//   2. Each point's plotting position is
//        p_i = (cumWeightThroughPointI - 0.5 * w_i) / totalWeight
//      the weighted generalization of the classic Hazen (rank-0.5)/n
//      formula.
//   3. Points with EXACTLY equal values are tied: the whole tied group
//      shares one plotting position, at the midpoint of its combined weight
//      mass (equivalently, the average of each member's individual p_i) --
//      the standard "average rank" tie-breaking convention. Every member of
//      a tied group therefore receives an identical transformed value.
//   4. transformedValue_i = inverseNormalCdf(p_i).
//
// Returns the per-point transformed values (same order/size as `values`).
// If lookupTableOut is non-null, it is cleared and filled with the sorted,
// de-duplicated (originalValue, transformedValue) forward mapping (one
// entry per unique original value).
std::vector<double> applyNormalScoreTransform(
    const std::vector<double>& values, const std::vector<double>& weights,
    std::vector<NormalScoreLookupEntry>* lookupTableOut = nullptr);

// Standard normal inverse CDF (probit function), via Acklam's public-domain
// rational approximation (error well under 1e-7 across the full (0,1)
// domain -- more than sufficient for a geostatistical transform, and avoids
// pulling in a statistics library for one function). p must be strictly
// inside (0,1); every caller in this file constructs p to satisfy that by
// construction (a nonempty, positively-weighted applyNormalScoreTransform
// call always produces p in the open interval).
double inverseNormalCdf(double p);

} // namespace vw::transform
```

- [ ] **Step 4: Implement `data_transform.cpp`**

Create `VarioWinReborn/src/core/vw_transform/src/data_transform.cpp`:

```cpp
// VarioWinReborn/src/core/vw_transform/src/data_transform.cpp
#include "vw/transform/data_transform.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <sstream>
#include <stdexcept>

namespace vw::transform {

std::vector<double> applyLogTransform(const std::vector<double>& values, double shift) {
    std::vector<double> result(values.size());
    for (std::size_t i = 0; i < values.size(); ++i) {
        const double shifted = values[i] + shift;
        if (shifted <= 0.0) {
            std::ostringstream msg;
            msg << "Log transform requires value + shift > 0 for every point; point " << i
                << " has value " << values[i] << " and shift " << shift
                << " (value + shift = " << shifted
                << "). Increase the shift, or use the Normal Score transform instead.";
            throw std::invalid_argument(msg.str());
        }
        result[i] = std::log(shifted);
    }
    return result;
}

double inverseNormalCdf(double p) {
    // Acklam's rational approximation to the standard normal inverse CDF
    // (public domain; Peter J. Acklam's widely-reproduced algorithm/
    // coefficients). Central-region coefficients (a/b) and tail-region
    // coefficients (c/d):
    static const double a[6] = {-3.969683028665376e+01, 2.209460984245205e+02,
                                 -2.759285104469687e+02, 1.383577518672690e+02,
                                 -3.066479806614716e+01, 2.506628277459239e+00};
    static const double b[5] = {-5.447609879822406e+01, 1.615858368580409e+02,
                                 -1.556989798598866e+02, 6.680131188771972e+01,
                                 -1.328068155288572e+01};
    static const double c[6] = {-7.784894002430293e-03, -3.223964580411365e-01,
                                 -2.400758277161838e+00, -2.549732539343734e+00,
                                 4.374664141464968e+00,  2.938163982698783e+00};
    static const double d[4] = {7.784695709041462e-03, 3.224671290700398e-01,
                                 2.445134137142996e+00, 3.754408661907416e+00};

    constexpr double pLow = 0.02425;
    constexpr double pHigh = 1.0 - pLow;

    if (p < pLow) {
        const double q = std::sqrt(-2.0 * std::log(p));
        return (((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5]) /
               ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1.0);
    }
    if (p <= pHigh) {
        const double q = p - 0.5;
        const double r = q * q;
        return (((((a[0] * r + a[1]) * r + a[2]) * r + a[3]) * r + a[4]) * r + a[5]) * q /
               (((((b[0] * r + b[1]) * r + b[2]) * r + b[3]) * r + b[4]) * r + 1.0);
    }
    const double q = std::sqrt(-2.0 * std::log(1.0 - p));
    return -(((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5]) /
            ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1.0);
}

std::vector<double> applyNormalScoreTransform(
    const std::vector<double>& values, const std::vector<double>& weights,
    std::vector<NormalScoreLookupEntry>* lookupTableOut) {
    const std::size_t n = values.size();
    std::vector<double> transformed(n, 0.0);
    if (lookupTableOut) {
        lookupTableOut->clear();
    }
    if (n == 0) {
        return transformed;
    }

    std::vector<std::size_t> order(n);
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(),
              [&values](std::size_t lhs, std::size_t rhs) { return values[lhs] < values[rhs]; });

    double totalWeight = 0.0;
    for (double w : weights) {
        totalWeight += w;
    }

    std::size_t i = 0;
    double cumWeight = 0.0;
    while (i < n) {
        std::size_t j = i;
        double tieWeight = 0.0;
        // order is sorted by value, so all points tied with order[i] are
        // contiguous starting at i.
        while (j < n && values[order[j]] == values[order[i]]) {
            tieWeight += weights[order[j]];
            ++j;
        }

        const double p = (cumWeight + 0.5 * tieWeight) / totalWeight;
        const double z = inverseNormalCdf(p);
        for (std::size_t k = i; k < j; ++k) {
            transformed[order[k]] = z;
        }
        if (lookupTableOut) {
            lookupTableOut->push_back(NormalScoreLookupEntry{values[order[i]], z});
        }

        cumWeight += tieWeight;
        i = j;
    }

    return transformed;
}

} // namespace vw::transform
```

- [ ] **Step 5: Wire up CMake**

Create `VarioWinReborn/src/core/vw_transform/CMakeLists.txt`:

```cmake
# VarioWinReborn/src/core/vw_transform/CMakeLists.txt
add_library(vw_transform STATIC
    src/data_transform.cpp
)
target_include_directories(vw_transform PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
set_target_properties(vw_transform PROPERTIES LINKER_LANGUAGE CXX)
```

Append to `VarioWinReborn/src/core/CMakeLists.txt`:

```cmake
add_subdirectory(vw_transform)
```

(Full resulting file:)

```cmake
add_subdirectory(vw_types)
add_subdirectory(vw_geometry)
add_subdirectory(vw_variogram)
add_subdirectory(vw_model)
add_subdirectory(vw_transform)
```

Append to `VarioWinReborn/tests/CMakeLists.txt` (after the `test_gdal_raster_io`/`GdalRasterIOTest`
block at the end of the file):

```cmake
add_executable(test_data_transform test_data_transform.cpp)
target_link_libraries(test_data_transform PRIVATE vw_transform Qt6::Test)
add_test(NAME DataTransformTest COMMAND test_data_transform)

if(WIN32)
    set_tests_properties(DataTransformTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()
```

- [ ] **Step 6: Build and test on Windows, then Linux**

Windows (reconfigure first — new CMake subdirectory/target):
```bash
cmake -S VarioWinReborn -B VarioWinReborn/build -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64 -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build VarioWinReborn/build --config Debug
ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R DataTransformTest
```
Expected: `100% tests passed`.

Linux:
```bash
wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake -S . -B build-linux -G Ninja && cmake --build build-linux -j\$(nproc) --target test_data_transform && cd build-linux && ctest --output-on-failure -R DataTransformTest"
```
Expected: `100% tests passed`.

Then the full suite on both platforms:
Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 27`.

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/core/vw_transform VarioWinReborn/src/core/CMakeLists.txt VarioWinReborn/tests/test_data_transform.cpp VarioWinReborn/tests/CMakeLists.txt
git commit -m "feat(core): add vw_transform library (log + normal-score data transforms)"
```

---

## Task 2: `Project` Integration

**Files:**
- Modify: `VarioWinReborn/src/gui/Project.hpp`
- Modify: `VarioWinReborn/src/gui/Project.cpp`
- Modify: `VarioWinReborn/src/gui/CMakeLists.txt`
- Modify: `VarioWinReborn/tests/test_project.cpp`

**Interfaces:**
- Consumes: Task 1's `vw::transform::TransformKind`/`NormalScoreLookupEntry`/
  `applyLogTransform`/`applyNormalScoreTransform`.
- Produces: `bool Project::applyTransform(vw::transform::TransformKind kind, double logShift =
  0.0, QString* errorMessage = nullptr)`, `Project::dataTransform()`,
  `Project::dataTransformLogShift()`, `Project::normalScoreLookupTable()`. Extends
  `Project::saveToFile`/`loadFromFile` with a `"transform"` JSON section. Consumed by Task 3's
  `DataTabWidget`.

- [ ] **Step 1: Write the failing tests**

Add to `VarioWinReborn/tests/test_project.cpp`, inside `TestProject` (add `#include <cmath>` and
`#include "vw/transform/data_transform.hpp"` to the file's existing includes):

```cpp
    void appliesLogTransformInPlaceAndTracksRecipe() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        const double originalFirstValue = project.dataset()->points()[0].values[0];

        QSignalSpy datasetSpy(&project, &Project::datasetChanged);
        QVERIFY(project.applyTransform(vw::transform::TransformKind::Log, 0.0));
        QCOMPARE(datasetSpy.count(), 1);

        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::Log);
        QCOMPARE(project.dataTransformLogShift(), 0.0);
        QVERIFY(std::abs(project.dataset()->points()[0].values[0] - std::log(originalFirstValue)) <
                1e-9);
    }

    void logTransformGuardFailureLeavesDatasetUntouched() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        const double originalFirstValue = project.dataset()->points()[0].values[0];

        QString error;
        QVERIFY(!project.applyTransform(vw::transform::TransformKind::Log, -1000.0, &error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::None);
        QCOMPARE(project.dataset()->points()[0].values[0], originalFirstValue);
    }

    void switchingTransformsAlwaysRederivesFromOriginalValues() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        const double originalFirstValue = project.dataset()->points()[0].values[0];

        QVERIFY(project.applyTransform(vw::transform::TransformKind::Log, 0.0));
        QVERIFY(project.applyTransform(vw::transform::TransformKind::None));
        QCOMPARE(project.dataset()->points()[0].values[0], originalFirstValue);

        QVERIFY(project.applyTransform(vw::transform::TransformKind::NormalScore));
        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::NormalScore);
        QVERIFY(!project.normalScoreLookupTable().empty());

        // Re-deriving Log from originalValues_, NOT from the NormalScore-
        // transformed values sitting in the dataset a moment ago.
        QVERIFY(project.applyTransform(vw::transform::TransformKind::Log, 0.0));
        QVERIFY(std::abs(project.dataset()->points()[0].values[0] - std::log(originalFirstValue)) <
                1e-9);
    }

    void redeclusteringResetsDataTransform() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        QVERIFY(project.applyTransform(vw::transform::TransformKind::NormalScore));
        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::NormalScore);

        QVERIFY(project.declusterPolygon());

        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::None);
        QVERIFY(project.normalScoreLookupTable().empty());
    }

    void applyTransformFailsWithoutADataset() {
        Project project;
        QVERIFY(!project.applyTransform(vw::transform::TransformKind::Log, 0.0));
    }

    void saveAndLoadRoundTripsDataTransform() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        QVERIFY(project.applyTransform(vw::transform::TransformKind::Log, 2.5));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("transform_session.vwproj");
        QVERIFY(project.saveToFile(path));

        Project reloaded;
        QVERIFY(reloaded.loadFromFile(path));

        QCOMPARE(reloaded.dataTransform(), vw::transform::TransformKind::Log);
        QCOMPARE(reloaded.dataTransformLogShift(), 2.5);
        QCOMPARE(reloaded.dataset()->points()[0].values[0], project.dataset()->points()[0].values[0]);
    }

    void saveAndLoadOmitsTransformSectionWhenNoneApplied() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("no_transform_session.vwproj");
        QVERIFY(project.saveToFile(path));

        Project reloaded;
        QVERIFY(reloaded.loadFromFile(path));
        QCOMPARE(reloaded.dataTransform(), vw::transform::TransformKind::None);
    }
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_project`
Expected: FAIL — `Project::applyTransform`/`dataTransform`/`dataTransformLogShift`/
`normalScoreLookupTable` don't exist yet.

- [ ] **Step 3: Extend `Project.hpp`**

Add `#include "vw/transform/data_transform.hpp"` to `Project.hpp`'s existing include block
(alongside `vw/types/dataset.hpp` etc.).

Add to the public section, near `hasModel()`/`model()` and before `saveToFile`:

```cpp
    // Applies (or clears, via vw::transform::TransformKind::None) a value
    // transform to the dataset's active value column, in place. See
    // vw::transform::applyLogTransform/applyNormalScoreTransform for the
    // exact algorithms. Returns false without effect if hasDataset() is
    // false, or (Log only) if any value + logShift <= 0 for any point (fills
    // errorMessage with the offending point/value -- nothing is mutated on
    // failure, computed into a local buffer first). Normal-Score always
    // succeeds if a dataset is loaded -- it uses each point's CURRENT weight
    // (1.0 if no declustering has run yet, else the declustered weight),
    // per the design doc's declustering-interaction rationale. On success,
    // resets any computed variogram (the values it was computed from just
    // changed) and emits the EXISTING datasetChanged()/variogramChanged()
    // signals -- no new signal is introduced.
    bool applyTransform(vw::transform::TransformKind kind, double logShift = 0.0,
                         QString* errorMessage = nullptr);

    vw::transform::TransformKind dataTransform() const { return dataTransform_; }
    // Only meaningful when dataTransform() == Log.
    double dataTransformLogShift() const { return dataTransformLogShift_; }

    // Only meaningful when dataTransform() == NormalScore; empty otherwise.
    // Sorted, de-duplicated forward mapping, kept for a possible future
    // back-transform -- nothing in this codebase consumes it yet (see design
    // doc's "Forward-only, no back-transform bookkeeping needed today").
    const std::vector<vw::transform::NormalScoreLookupEntry>& normalScoreLookupTable() const {
        return normalScoreLookupTable_;
    }
```

Add to the private section, alongside `lastComputeParams_`:

```cpp
    std::vector<double> originalValues_; // raw, as-loaded value column, parallel to dataset_->points()
    vw::transform::TransformKind dataTransform_ = vw::transform::TransformKind::None;
    double dataTransformLogShift_ = 0.0;
    std::vector<vw::transform::NormalScoreLookupEntry> normalScoreLookupTable_;
```

- [ ] **Step 4: Populate/invalidate the new fields in `Project.cpp`**

In `Project::loadGeoEas`, right after the existing
`dataset_ = vw::Dataset({table.variableNames[static_cast<std::size_t>(valueColumn)]}, points);`
line and before the existing `datasetSourceKind_ = DatasetSourceKind::GeoEas;` line, add:

```cpp
    originalValues_.clear();
    originalValues_.reserve(points.size());
    for (const auto& p : points) {
        originalValues_.push_back(p.values[0]);
    }
    dataTransform_ = vw::transform::TransformKind::None;
    dataTransformLogShift_ = 0.0;
    normalScoreLookupTable_.clear();
```

In `Project::loadVectorFile`, right after the existing `dataset_ = vw::Dataset({valueFieldName},
points);` line and before the existing `datasetSourceKind_ = DatasetSourceKind::Vector;` line, add
the identical block (it reads from the same local `points` variable each function already builds):

```cpp
    originalValues_.clear();
    originalValues_.reserve(points.size());
    for (const auto& p : points) {
        originalValues_.push_back(p.values[0]);
    }
    dataTransform_ = vw::transform::TransformKind::None;
    dataTransformLogShift_ = 0.0;
    normalScoreLookupTable_.clear();
```

In `Project::declusterCell`, right after the existing `lastComputeParams_.reset();` line and before
`variogram_.reset();`, add:

```cpp
    if (dataTransform_ != vw::transform::TransformKind::None) {
        // Declustering just changed each point's weight -- any previously
        // applied transform (normal-score in particular, since it's a
        // function of weight) was derived from the old weights and is now
        // stale. Restore the untransformed values and require an explicit
        // re-apply, matching the design doc's declustering-interaction
        // rationale, rather than silently re-deriving a new result
        // underneath a variogram the user may already be looking at.
        auto& points = dataset_->points();
        for (std::size_t i = 0; i < points.size(); ++i) {
            points[i].values[0] = originalValues_[i];
        }
        dataTransform_ = vw::transform::TransformKind::None;
        dataTransformLogShift_ = 0.0;
        normalScoreLookupTable_.clear();
    }
```

In `Project::declusterPolygon`, right after the existing `lastComputeParams_.reset();` line and
before `variogram_.reset();`, add the identical block.

At the end of `Project.cpp` (or anywhere after `setModel`, before `saveToFile` — the existing
`saveToFile`/`loadFromFile` will need edits too, see Step 5 below), add:

```cpp
bool Project::applyTransform(vw::transform::TransformKind kind, double logShift,
                              QString* errorMessage) {
    if (!dataset_) {
        return false;
    }

    std::vector<double> transformedValues;
    std::vector<vw::transform::NormalScoreLookupEntry> lookupTable;

    switch (kind) {
        case vw::transform::TransformKind::None:
            transformedValues = originalValues_;
            break;
        case vw::transform::TransformKind::Log:
            try {
                transformedValues = vw::transform::applyLogTransform(originalValues_, logShift);
            } catch (const std::exception& e) {
                if (errorMessage) {
                    *errorMessage = QString::fromStdString(e.what());
                }
                return false;
            }
            break;
        case vw::transform::TransformKind::NormalScore: {
            std::vector<double> weights;
            weights.reserve(dataset_->pointCount());
            for (const auto& p : dataset_->points()) {
                weights.push_back(p.weight);
            }
            transformedValues =
                vw::transform::applyNormalScoreTransform(originalValues_, weights, &lookupTable);
            break;
        }
    }

    auto& points = dataset_->points();
    for (std::size_t i = 0; i < points.size(); ++i) {
        points[i].values[0] = transformedValues[i];
    }

    dataTransform_ = kind;
    dataTransformLogShift_ = (kind == vw::transform::TransformKind::Log) ? logShift : 0.0;
    normalScoreLookupTable_ = std::move(lookupTable);
    lastComputeParams_.reset();
    variogram_.reset();

    emit datasetChanged();
    emit variogramChanged();
    return true;
}
```

- [ ] **Step 5: Extend `saveToFile`/`loadFromFile`**

In `Project.cpp`'s anonymous namespace (alongside `modelTypeToString`/`modelTypeFromString`), add:

```cpp
QString transformKindToString(vw::transform::TransformKind kind) {
    switch (kind) {
        case vw::transform::TransformKind::None: return "none";
        case vw::transform::TransformKind::Log: return "log";
        case vw::transform::TransformKind::NormalScore: return "normalScore";
    }
    return "none";
}

bool transformKindFromString(const QString& text, vw::transform::TransformKind* out) {
    if (text == "none") { *out = vw::transform::TransformKind::None; return true; }
    if (text == "log") { *out = vw::transform::TransformKind::Log; return true; }
    if (text == "normalScore") { *out = vw::transform::TransformKind::NormalScore; return true; }
    return false;
}
```

In `Project::saveToFile`, add this block after the existing `root["decluster"] = declusterObj;`
line and before the `if (lastComputeParams_) { ... }` block:

```cpp
    if (dataTransform_ != vw::transform::TransformKind::None) {
        QJsonObject transformObj;
        transformObj["kind"] = transformKindToString(dataTransform_);
        if (dataTransform_ == vw::transform::TransformKind::Log) {
            transformObj["logShift"] = dataTransformLogShift_;
        }
        root["transform"] = transformObj;
    }
```

In `Project::loadFromFile`, add this block after the existing `if (root.contains("decluster")) {
... }` block and before the `if (root.contains("variogram")) { ... }` block:

```cpp
    if (root.contains("transform")) {
        const QJsonObject transformObj = root.value("transform").toObject();
        vw::transform::TransformKind kind;
        if (!transformKindFromString(transformObj.value("kind").toString(), &kind)) {
            if (errorMessage) {
                *errorMessage = "Unknown transform kind in project file: " + path;
            }
            return false;
        }
        const double logShift = transformObj.value("logShift").toDouble(0.0);
        QString transformError;
        if (!applyTransform(kind, logShift, &transformError)) {
            if (errorMessage) {
                *errorMessage = "Failed to replay data transform from project file (" + path +
                                 "): " + transformError;
            }
            return false;
        }
    }
```

(`applyTransform` never throws — the one throwing call inside it, `vw::transform::
applyLogTransform`, is already caught internally — so no surrounding `try`/`catch` is needed here,
unlike the decluster/variogram replay blocks above it which do call directly-throwing functions.)

- [ ] **Step 6: Link `vw_transform` into `vw_gui_widgets`**

Edit `VarioWinReborn/src/gui/CMakeLists.txt`'s `target_link_libraries(vw_gui_widgets PUBLIC ...)`
block, adding `vw_transform`:

```cmake
target_link_libraries(vw_gui_widgets PUBLIC
    Qt6::Widgets
    vw_types
    vw_io_legacy
    vw_geometry
    vw_variogram
    vw_io_gslib
    vw_model
    vw_io_gdal
    vw_transform
)
```

- [ ] **Step 7: Build and test on Windows, then Linux**

Windows (reconfigure — new `target_link_libraries` entry, though likely picked up without one;
reconfigure anyway to be safe, matching Task 1's established caution):
```bash
cmake -S VarioWinReborn -B VarioWinReborn/build -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64 -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build VarioWinReborn/build --config Debug
ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R ProjectTest
```
Expected: `100% tests passed`.

Linux:
```bash
wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake -S . -B build-linux -G Ninja && cmake --build build-linux -j\$(nproc) --target test_project && cd build-linux && ctest --output-on-failure -R ProjectTest"
```
Expected: `100% tests passed`.

Then the full suite on both platforms:
Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 27`.

- [ ] **Step 8: Commit**

```bash
git add VarioWinReborn/src/gui/Project.hpp VarioWinReborn/src/gui/Project.cpp VarioWinReborn/src/gui/CMakeLists.txt VarioWinReborn/tests/test_project.cpp
git commit -m "feat(gui): add Project::applyTransform (log/normal-score) with save/load support"
```

---

## Task 3: GUI Wiring — Data Tab "Transform" Group Box

**Files:**
- Modify: `VarioWinReborn/src/gui/DataTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/DataTabWidget.cpp`
- Modify: `VarioWinReborn/tests/test_data_tab_widget.cpp`

**Interfaces:**
- Consumes: Task 2's `Project::applyTransform`/`dataTransform()`/`dataTransformLogShift()`.
- Produces: `DataTabWidget::runTransform()` (public slot, testable without a dialog, same
  convention as `runDeclustering`); extends `DataTabWidget::refreshFromProject()`.

- [ ] **Step 1: Add the new controls and slot declaration to `DataTabWidget.hpp`**

Add `runTransform();` to the `public slots:` section, alongside `runDeclustering`:

```cpp
public slots:
    void openFile(const QString& path);
    void confirmLoad();
    void runDeclustering();
    void runTransform();

    void refreshFromProject();
```

Add these members to the `private:` section, alongside `declusterStatsLabel_`:

```cpp
    QComboBox* transformCombo_;
    QDoubleSpinBox* logShiftSpin_;
    QPushButton* applyTransformButton_;
    QLabel* transformStatusLabel_;
```

- [ ] **Step 2: Build the "Transform" group box in the constructor**

Add `#include "vw/transform/data_transform.hpp"` to `DataTabWidget.cpp`'s includes.

In `DataTabWidget.cpp`'s constructor, add this block right after the existing
`declusterStatsLabel_->setObjectName("declusterStatsLabel");` line and before the
`auto* columnForm = new QFormLayout;` line:

```cpp
    transformCombo_ = new QComboBox(this);
    transformCombo_->setObjectName("transformCombo");
    transformCombo_->addItems({"None", "Log", "Normal Score"});

    logShiftSpin_ = new QDoubleSpinBox(this);
    logShiftSpin_->setObjectName("logShiftSpin");
    logShiftSpin_->setRange(-1e9, 1e9);
    logShiftSpin_->setDecimals(6);
    logShiftSpin_->setValue(0.0);
    logShiftSpin_->setEnabled(false);
    logShiftSpin_->setToolTip(
        "Added to every value before taking the log (ln(value + shift)). Increase this if any "
        "value is zero or negative.");

    applyTransformButton_ = new QPushButton("Apply Transform", this);
    transformStatusLabel_ = new QLabel(this);
    transformStatusLabel_->setObjectName("transformStatusLabel");
```

Add this block right after the existing
`auto* declusterGroup = new QGroupBox("Cell Declustering", this);` ... `declusterLayout->addWidget(declusterStatsLabel_);`
block (i.e. immediately before the `auto* layout = new QVBoxLayout(this);` line):

```cpp
    auto* transformForm = new QFormLayout;
    transformForm->addRow("Transform:", transformCombo_);
    transformForm->addRow("Log shift:", logShiftSpin_);

    auto* transformGroup = new QGroupBox("Transform", this);
    auto* transformLayout = new QVBoxLayout(transformGroup);
    transformLayout->addLayout(transformForm);
    transformLayout->addWidget(applyTransformButton_);
    transformLayout->addWidget(transformStatusLabel_);
```

In the existing `auto* layout = new QVBoxLayout(this);` block, add
`layout->addWidget(transformGroup);` right after the existing `layout->addWidget(declusterGroup);`
line.

In the existing block of `connect(...)` calls (right after the existing
`declusterMethodCombo_` lambda-connect for cell-size-field enablement), add:

```cpp
    connect(applyTransformButton_, &QPushButton::clicked, this, &DataTabWidget::runTransform);
    connect(transformCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int index) { logShiftSpin_->setEnabled(index == 1); });
```

- [ ] **Step 3: Implement `runTransform()`**

Add this method to `DataTabWidget.cpp`, after `runDeclustering`:

```cpp
void DataTabWidget::runTransform() {
    vw::transform::TransformKind kind = vw::transform::TransformKind::None;
    switch (transformCombo_->currentIndex()) {
        case 0: kind = vw::transform::TransformKind::None; break;
        case 1: kind = vw::transform::TransformKind::Log; break;
        case 2: kind = vw::transform::TransformKind::NormalScore; break;
        default: break;
    }

    QString error;
    const bool ok = project_->applyTransform(kind, logShiftSpin_->value(), &error);
    if (!ok) {
        transformStatusLabel_->setText("Transform failed: " + error);
        return;
    }

    transformStatusLabel_->setText(kind == vw::transform::TransformKind::None
                                        ? "No transform applied (raw values)."
                                        : "Transform applied.");
    refreshTable();
}
```

- [ ] **Step 4: Extend `refreshFromProject()`**

In `DataTabWidget::refreshFromProject()`, add this block right before the final `refreshTable();`
call (i.e. after the existing decluster-controls-restoration `if`/`else if` block):

```cpp
    switch (project_->dataTransform()) {
        case vw::transform::TransformKind::None: transformCombo_->setCurrentIndex(0); break;
        case vw::transform::TransformKind::Log:
            transformCombo_->setCurrentIndex(1);
            logShiftSpin_->setValue(project_->dataTransformLogShift());
            break;
        case vw::transform::TransformKind::NormalScore: transformCombo_->setCurrentIndex(2); break;
    }
```

- [ ] **Step 5: Add the tests**

Add to `VarioWinReborn/tests/test_data_tab_widget.cpp`, inside `TestDataTabWidget` (add
`#include "vw/transform/data_transform.hpp"` to the file's existing includes):

```cpp
    void runTransformAppliesLogAndUpdatesStatusLabel() {
        Project project;
        DataTabWidget widget(&project);
        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        auto* transformCombo = widget.findChild<QComboBox*>("transformCombo");
        QVERIFY(transformCombo != nullptr);
        transformCombo->setCurrentIndex(1); // "Log"

        widget.runTransform();

        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::Log);
        auto* statusLabel = widget.findChild<QLabel*>("transformStatusLabel");
        QVERIFY(statusLabel != nullptr);
        QVERIFY(!statusLabel->text().isEmpty());
        QVERIFY(!statusLabel->text().contains("failed"));
    }

    void runTransformSurfacesGuardFailureInStatusLabel() {
        Project project;
        DataTabWidget widget(&project);
        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        auto* transformCombo = widget.findChild<QComboBox*>("transformCombo");
        transformCombo->setCurrentIndex(1); // "Log"
        // GOSSAN.DAT's gold column is always positive -- a large negative
        // shift makes every value + shift <= 0, guaranteed to trip the guard.
        widget.findChild<QDoubleSpinBox*>("logShiftSpin")->setValue(-1000.0);

        widget.runTransform();

        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::None);
        auto* statusLabel = widget.findChild<QLabel*>("transformStatusLabel");
        QVERIFY(statusLabel->text().contains("failed"));
    }

    void logShiftSpinIsOnlyEnabledForLogTransform() {
        Project project;
        DataTabWidget widget(&project);

        auto* transformCombo = widget.findChild<QComboBox*>("transformCombo");
        auto* logShiftSpin = widget.findChild<QDoubleSpinBox*>("logShiftSpin");
        QVERIFY(transformCombo != nullptr);
        QVERIFY(logShiftSpin != nullptr);
        QVERIFY(!logShiftSpin->isEnabled()); // "None" is the default selection

        transformCombo->setCurrentIndex(1); // "Log"
        QVERIFY(logShiftSpin->isEnabled());

        transformCombo->setCurrentIndex(2); // "Normal Score"
        QVERIFY(!logShiftSpin->isEnabled());
    }

    void refreshFromProjectRestoresTransformSelection() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        QVERIFY(project.applyTransform(vw::transform::TransformKind::Log, 3.5));

        DataTabWidget widget(&project);
        widget.refreshFromProject();

        auto* transformCombo = widget.findChild<QComboBox*>("transformCombo");
        QCOMPARE(transformCombo->currentIndex(), 1); // "Log"
        auto* logShiftSpin = widget.findChild<QDoubleSpinBox*>("logShiftSpin");
        QCOMPARE(logShiftSpin->value(), 3.5);
    }
```

- [ ] **Step 6: Build and test on Windows, then Linux (full suite)**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 27`.

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/gui/DataTabWidget.hpp VarioWinReborn/src/gui/DataTabWidget.cpp VarioWinReborn/tests/test_data_tab_widget.cpp
git commit -m "feat(gui): add Transform group box (Log/Normal Score) to Data tab"
```

---

## Self-Review Notes

**Spec coverage:** design doc's log-transform guard behavior, normal-score algorithm (weighted
Hazen plotting position, average-rank tie-breaking, Acklam's inverse-normal-CDF), the
declustering-before-transform ordering and its invalidation-on-redecluster consequence, the
forward-only/no-back-transform-bookkeeping decision, and the `.vwproj` recipe section are all
covered by name and implemented exactly as designed.

**Placeholder scan:** none — every step has complete, compilable code, including the full
`vw_transform` library, `Project::applyTransform`/save/load JSON (de)serialization, and
`DataTabWidget`'s complete constructor/slot/`refreshFromProject()` additions.

**Type consistency:** `vw::transform::TransformKind`/`NormalScoreLookupEntry` (Task 1) consumed
identically by `Project::applyTransform`/`dataTransform()` (Task 2) and
`DataTabWidget::runTransform()`/`refreshFromProject()` (Task 3). `vw::Dataset::points()`'s
non-const overload (already existing, used unchanged by `declusterCell`'s `setWeights` today) is
reused for the in-place value mutation — no new `Dataset` API needed.

**Cross-platform:** verified on both Windows and Linux per task, same practice as Plans 6-12.
`vw_transform` is pure STL (`<algorithm>`/`<cmath>`/`<numeric>`/`<sstream>`/`<stdexcept>`,
`<vector>`) — no platform-specific behavior expected, but still verified on both per this project's
standing practice, not assumed.

**New CMake target:** Task 1 adds exactly one (`test_data_transform`/`DataTransformTest`) — total
registered ctest count goes from 26 to 27 and stays there through Tasks 2-3, a useful sanity check
that nothing was missed in `tests/CMakeLists.txt`.

**Judgment calls flagged for the reviewer (fable-review / Opus final review) to independently
re-derive, not just trust:** (1) the weighted Hazen plotting-position formula and its reduction to
the unweighted case when all weights are 1.0; (2) the average-rank tie-breaking convention's
implementation (contiguous-run grouping after a value-ascending sort); (3) Acklam's rational
approximation coefficients, transcribed from the well-known public-domain algorithm — worth an
independent numerical spot-check against a trusted `Φ⁻¹` reference beyond this plan's own
generously-toleranced tests; (4) the decision that re-declustering resets the transform rather than
silently re-deriving it.

---

**Plan complete and saved to `docs/superpowers/plans/2026-07-23-variowin-reborn-data-transforms.md`.**
