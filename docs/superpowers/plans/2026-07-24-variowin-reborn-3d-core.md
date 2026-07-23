# VarioWinReborn 3D Support — Phase 1: Core Data Model & Math (Plan 19 of N) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development
> (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use
> checkbox (`- [ ]`) syntax for tracking.

**Goal:** Extend VarioWinReborn's data model, experimental variogram computation, model fitting
(manual and fixed-angle auto-fit), cell declustering, and GSLIB export to support 3D (x,y,z)
datasets, while leaving every existing 2D code path, test, and file format untouched. Design doc:
`docs/superpowers/specs/2026-07-24-variowin-reborn-3d-core-design.md` — read it first; it is the
authoritative requirements source (already user-approved) and this plan implements exactly what it
specifies, no more, no less. This plan directly builds on and extends two prior plans: Plan 11
(Anisotropic Model Fitting — the hand-verified 2D single-angle `setrot.f` rotation this plan
generalizes to 3D) and Plan 15 (Multi-Direction Anisotropic Auto-Fit — the multi-direction LM
auto-fit pattern this plan's Task 5 mirrors for 3D range magnitudes).

**Why 3D, and why this scope:** VarioWinReborn is currently 2D-only end to end (`DataPoint` has no
Z, `NestedStructure`'s anisotropy is a single rotation angle plus two ranges, GSLIB export already
emits `ang2`/`ang3`/`a_vert` fields but hardcodes them to 2D-equivalent values). This plan adds a
genuine third spatial dimension to the data model, the experimental variogram, the model/rotation
math, fixed-angle auto-fit, and cell declustering — the minimum coherent "Phase 1" slice the design
doc scopes out. 3D grid/voxel visualization, free-rotation 3D auto-fit, 3D polygonal declustering,
and Surfer `.GRD` 3D export are all explicitly deferred (see the design doc's "Explicitly Out of
Scope" section) — this plan does not touch any of them.

**Real-code grounding (read, not assumed):** every signature, field name, and code path this plan
modifies was read directly from the current source before writing this plan: `vw/types/dataset.hpp`
(`DataPoint`/`Dataset`), `geoeas_reader.cpp` (confirmed: already reads an arbitrary column count per
row, no fixed spatial-column assumption — 3D support there is purely a GUI-level column-picker
change), `vw/variogram/experimental_variogram.hpp`/`.cpp` (`ComputeParams`, `DirectionalParams`,
`computeExperimentalVariogram`'s exact tolerance-cone/binning loop), `vw/types/variogram_model.hpp`/
`variogram_model.cpp` (`NestedStructure`, the anonymous-namespace `evaluateStructure`/
`evaluateStructureAnisotropic` helpers, the existing 2D `evaluate(dx,dy)` overload — confirmed
`evaluateStructure(s,h)` is dimension-agnostic, taking only a scalar `h`, so the 3D path reuses it
for free), `vw/model/auto_fit.hpp`/`.cpp` (`autoFitUnivariate`, Plan 15's `autoFitAnisotropic`
`(cos2θ,sin2θ)` angle trick, the square-reparameterization pattern, and Plan 18's gradient-norm
`converged`/`stalled` criteria — already merged and must be mirrored by any new optimizer function
this plan adds), `vw/geometry/cell_declustering.hpp`/`.cpp` (the exact 2D bounds/cell-key/offset
logic), `Project.hpp`/`.cpp` and `DataTabWidget.hpp`/`.cpp` (the GeoEAS column-picker GUI pattern
and the `.vwproj` JSON recipe-persistence pattern), and `variogram_export.cpp` (confirmed: the
`ang1 ang2 ang3` / `a_hmax a_hmin a_vert` line format already exists, currently hardcoding
`ang2=0.0, ang3=0.0, a_vert=a_hmax`).

**Two real deviations from a literal reading of the design doc, resolved here via judgment (both
called out again in Self-Review Notes):**
1. **Field placement.** The design doc says `DataPoint` "gains `std::optional<double> z` alongside
   the existing `x`, `y`, `values`, `weight`" without specifying position. `DataPoint` is
   aggregate-initialized positionally in dozens of places across the existing test suite
   (`{x, y, values, weight}`). Inserting `z` anywhere before `weight` would silently corrupt every
   one of those call sites (either a compile error, or worse, a silent wrong-field assignment).
   `z` is placed **last** (`x, y, values, weight, z`) specifically to preserve every existing
   4-argument positional construction byte-for-byte. The same reasoning applies to
   `DirectionalParams::dipDeg` (placed after `angleToleranceDeg`) and `NestedStructure::rangeVert/
   ang2/ang3` (placed after `angleDeg`) — see each task's Interfaces note.
2. **GUI scope boundary.** The design doc's title is "Phase 1: Core Data Model & Math" and its
   only explicitly-called-out GUI work is the GeoEAS Z-column picker (Task 2 here). Nothing in the
   design doc asks for 3D-direction configuration UI in the Variogram tab or a 3D auto-fit button
   in the Model tab — `autoFit3D` (Task 5) is delivered as a pure core-library function only, with
   GUI wiring left for a future phase, mirroring how Plan 8's `autoFitUnivariate` shipped as a
   core-only Task 1 before its own GUI wiring became a separate Task 2. This is the same "Phase 1"
   scope discipline the design doc itself applies to grid/voxel visualization.

## Global Constraints

Carried forward verbatim from the design doc's own Global Constraints and Testing Strategy
sections, plus this codebase's established dual-platform/ctest-only practice (Plans 6-18):

- **Dual-platform**: every task verified on both Windows (vcpkg) and Linux (WSL/apt) via a clean
  rebuild + full `ctest` run.
  - Windows: `cmake --build VarioWinReborn/build --config Debug` then
    `ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`.
  - Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`.
  - A task is not done until both pass. **No manual launching of `VarioWinReborn.exe`/the Linux
    binary under any circumstances** — `ctest` only.
- **Every existing 2D test must continue to pass with its ORIGINAL expected values unchanged** —
  this is a correctness claim each task must re-verify by actually running the full suite, not
  assume from reading the diff. This plan adds 3D capability; it does not modify or reinterpret any
  2D behavior. Every task's final build+test step runs the FULL suite (not just the touched test
  executable) for exactly this reason.
- **GSLIB azimuth convention throughout**: `ang1` = compass azimuth, clockwise from north (existing
  convention already used by `NestedStructure::angleDeg` and `toGslibAzimuth()`: `alpha = 90 -
  ang1`, i.e. `angleDeg` stores `alpha`, the math-convention angle, directly — GSLIB's own `ang1` is
  only ever materialized at GSLIB-export time). `ang2` = dip angle, positive tilts the axis upward
  from horizontal (GSLIB convention). `ang3` = rotation about the (tilted) major axis. Unlike
  `angleDeg`, the new `ang2`/`ang3` fields store GSLIB's own literal values directly (no alpha-style
  conversion), since the GSLIB export line already expects exactly those values with no conversion
  (see Task 7) — this asymmetry (`angleDeg` = converted `alpha`, `ang2`/`ang3` = raw GSLIB values)
  is intentional and matches how each field is actually consumed downstream, not an inconsistency.
- **Starting ctest count is 29** (per `.superpowers/sdd/progress.md`'s Plan 18 entry, confirmed
  directly via `grep -c add_test VarioWinReborn/tests/CMakeLists.txt` before writing this plan).
  **This plan adds zero new CMake test executables/targets** — all 7 tasks extend already-registered
  test executables (`test_dataset`/`DatasetTest`, `test_project`/`ProjectTest`,
  `test_data_tab_widget`/`DataTabWidgetTest`, `test_experimental_variogram`/
  `ExperimentalVariogramTest`, `test_variogram_computation`/`VariogramComputationTest`,
  `test_variogram_model`/`VariogramModelTest`, `test_auto_fit`/`AutoFitTest`,
  `test_cell_declustering`/`CellDeclusteringTest`, `test_gslib_export`/`GslibExportTest`). The total
  stays **29** throughout this plan.
- **The 3D rotation matrix construction must be hand-verified against GSLIB's own `setrot.f`** for
  at least one non-trivial `(ang1,ang2,ang3)` combination before trusting any code built on top of
  it (Task 4) — matching how the 2D single-angle case was hand-verified during Plan 11.
  **Honesty requirement, per this plan's own instructions**: Task 4's math-derivation section below
  is reconstructed from memory of GSLIB's `setrot.f`, not copied from a live primary source (none
  was available while writing this plan). It is presented with an explicit confidence level and an
  explicit instruction for the implementer to independently verify it against a primary source (a
  GSLIB source distribution's `setrot.f`, or the Deutsch & Journel 1998 GSLIB book) before treating
  it as ground truth — see Task 4's preamble for the full disclosure.
- **No new third-party dependency** — this plan is pure C++20/Qt6 Core, identical tech stack to the
  rest of the codebase (per the design doc's Tech Stack section).

**Dependency map:** Task 1 (3D data model) blocks Tasks 2, 3, and 6 — all three read
`Dataset::is3D()`/`DataPoint::z`. Task 4 (`NestedStructure` 3D fields + rotation math) is **fully
independent of Tasks 1-3 and 6** — `NestedStructure`/`VariogramModel` have no `Dataset` dependency
at all — and could be implemented in its own worktree in parallel with Task 1's line, mirroring this
codebase's established concurrent-worktree pattern (Plans 14/15, 16/17/18), if parallel execution is
wanted. Task 5 (3D auto-fit) depends on **both** Task 3 (`DirectionalVariogram::dipDeg`, needed to
reconstruct each lag's `(dx,dy,dz)`) and Task 4 (`VariogramModel::evaluate(dx,dy,dz)`). Task 7
(GSLIB export) depends only on Task 4. This plan presents all 7 tasks in strictly sequential
numbered order (matching this codebase's default execution convention and the anisotropic-autofit
plan template) since the per-task work is small enough that sequential execution carries little
schedule cost; a team wanting to parallelize should branch Task 4 into its own worktree immediately
after reading this plan rather than waiting for Tasks 1-3 to land first.

---

## Task 1: 3D Data Model

**Files:**
- Modify: `VarioWinReborn/src/core/vw_types/include/vw/types/dataset.hpp`
- Modify: `VarioWinReborn/src/core/vw_types/src/dataset.cpp`
- Modify: `VarioWinReborn/tests/test_dataset.cpp`

**Interfaces:**
- Produces: `vw::DataPoint::z` (`std::optional<double>`, placed as the **last** field — see the
  plan header's Field placement note), `vw::Dataset::is3D() const`. `Dataset`'s constructor now
  throws `std::invalid_argument` on mixed-dimensionality input (some points with `z` set, some
  without).
- Consumed by: Task 2 (`Project::loadGeoEas`'s new `zColumn` parameter populates `DataPoint::z`),
  Task 3 (`computeExperimentalVariogram` branches on `dataset.is3D()`), Task 6 (`declusterCell`
  branches on `dataset.is3D()` and reads `DataPoint::z` in the new 3D cell-weighting path).

- [ ] **Step 1: Write the failing tests**

Add these test methods to `VarioWinReborn/tests/test_dataset.cpp`, inside `TestDataset`, right
after the existing `setWeightsThrowsOnSizeMismatch` test, before the closing `};`:

```cpp
    void is3DFalseByDefault() {
        Dataset ds({"v"}, {{0.0, 0.0, {1.0}, 1.0}});
        QVERIFY(!ds.is3D());
    }

    void is3DFalseForEmptyDataset() {
        Dataset ds;
        QVERIFY(!ds.is3D());
    }

    void is3DTrueWhenEveryPointHasZ() {
        std::vector<DataPoint> pts{
            {0.0, 0.0, {1.0}, 1.0, 5.0},
            {10.0, 5.0, {2.0}, 1.0, -3.0},
        };
        Dataset ds({"v"}, pts);
        QVERIFY(ds.is3D());
        QCOMPARE(ds.points()[0].z.value(), 5.0);
        QCOMPARE(ds.points()[1].z.value(), -3.0);
    }

    void constructorThrowsOnMixedDimensionality() {
        std::vector<DataPoint> pts{
            {0.0, 0.0, {1.0}, 1.0, 5.0}, // has z
            {10.0, 5.0, {2.0}, 1.0},     // no z
        };
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, Dataset({"v"}, pts));
    }

    void constructorThrowsOnMixedDimensionalityRegardlessOfOrder() {
        // Same as above but with the 2D point FIRST -- proves the check
        // isn't accidentally only comparing against the first point in a way
        // that only catches one ordering.
        std::vector<DataPoint> pts{
            {0.0, 0.0, {1.0}, 1.0},     // no z
            {10.0, 5.0, {2.0}, 1.0, 5.0}, // has z
        };
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, Dataset({"v"}, pts));
    }
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_dataset`
Expected: FAIL to compile — `DataPoint`'s 5th positional field (`z`) and `Dataset::is3D()` don't
exist yet.

- [ ] **Step 3: Extend `dataset.hpp`**

Replace the full contents of `VarioWinReborn/src/core/vw_types/include/vw/types/dataset.hpp` with:

```cpp
// VarioWinReborn/src/core/vw_types/include/vw/types/dataset.hpp
#pragma once

#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace vw {

struct DataPoint {
    double x = 0.0;
    double y = 0.0;
    std::vector<double> values;
    double weight = 1.0;
    // Unset (default) means this point is 2D (existing behavior). Placed
    // LAST (not alongside x/y) so every pre-3D 4-argument positional
    // aggregate construction ({x, y, values, weight}) across the existing
    // codebase and test suite keeps compiling and behaving identically --
    // inserting it earlier would silently misassign existing callers'
    // values to the wrong field. A Dataset's points must be homogeneous:
    // either every point has z set, or none of them do (see Dataset's
    // constructor and is3D() below).
    std::optional<double> z = std::nullopt;
};

class Dataset {
public:
    Dataset() = default;
    // Throws std::invalid_argument if `points` mixes points with and
    // without z set -- a Dataset is either entirely 2D or entirely 3D,
    // never a mix (per the design spec: "not silently truncated to 2D or
    // silently promoted to 3D with a fabricated Z").
    Dataset(std::vector<std::string> variableNames, std::vector<DataPoint> points);

    const std::vector<std::string>& variableNames() const { return variableNames_; }
    const std::vector<DataPoint>& points() const { return points_; }
    std::vector<DataPoint>& points() { return points_; }

    std::size_t variableCount() const { return variableNames_.size(); }
    std::size_t pointCount() const { return points_.size(); }

    // True only when this dataset is non-empty and every point has z set.
    // The constructor above guarantees homogeneity, so checking just the
    // first point is sufficient and correct. False for an empty dataset
    // (there is no point to be 3D).
    bool is3D() const;

    // Throws std::invalid_argument if weights.size() != pointCount().
    void setWeights(const std::vector<double>& weights);

private:
    std::vector<std::string> variableNames_;
    std::vector<DataPoint> points_;
};

} // namespace vw
```

- [ ] **Step 4: Extend `dataset.cpp`**

Replace the full contents of `VarioWinReborn/src/core/vw_types/src/dataset.cpp` with:

```cpp
// VarioWinReborn/src/core/vw_types/src/dataset.cpp
#include "vw/types/dataset.hpp"

namespace vw {

namespace {

bool pointsAreHomogeneousDimensionality(const std::vector<DataPoint>& points) {
    if (points.empty()) {
        return true;
    }
    const bool firstHasZ = points.front().z.has_value();
    for (const auto& p : points) {
        if (p.z.has_value() != firstHasZ) {
            return false;
        }
    }
    return true;
}

} // namespace

Dataset::Dataset(std::vector<std::string> variableNames, std::vector<DataPoint> points)
    : variableNames_(std::move(variableNames)), points_(std::move(points)) {
    if (!pointsAreHomogeneousDimensionality(points_)) {
        throw std::invalid_argument(
            "Dataset: mixed 2D/3D points not allowed -- every point must have z set, or none "
            "of them (found a mix)");
    }
}

bool Dataset::is3D() const {
    return !points_.empty() && points_.front().z.has_value();
}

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

- [ ] **Step 5: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R DatasetTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_dataset && cd build-linux && ctest --output-on-failure -R DatasetTest"`
Expected on both: `100% tests passed`.

Then the full suite on both platforms, confirming every pre-existing test still passes with its
ORIGINAL expected values (this touches a very widely-used core type, so this check matters more
than usual here):
Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 29`.

- [ ] **Step 6: Commit**

```bash
git add VarioWinReborn/src/core/vw_types/include/vw/types/dataset.hpp VarioWinReborn/src/core/vw_types/src/dataset.cpp VarioWinReborn/tests/test_dataset.cpp
git commit -m "feat(types): add DataPoint::z and Dataset::is3D() for 3D data model"
```

---

## Task 2: GeoEAS Reader Z-Column GUI Wiring

**Files:**
- Modify: `VarioWinReborn/src/gui/Project.hpp`
- Modify: `VarioWinReborn/src/gui/Project.cpp`
- Modify: `VarioWinReborn/src/gui/DataTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/DataTabWidget.cpp`
- Modify: `VarioWinReborn/tests/test_project.cpp`
- Modify: `VarioWinReborn/tests/test_data_tab_widget.cpp`

**Interfaces:**
- Modifies: `Project::loadGeoEas` gains a new `int zColumn = -1` parameter, inserted **before** the
  existing `QString* errorMessage = nullptr` parameter (`-1` means "no Z column" — today's 2D
  behavior, unchanged default). Every call site that supplies only `(path, x, y, value)` keeps
  compiling unchanged (confirmed via an exhaustive grep of every `loadGeoEas(` call site in the
  codebase before writing this plan: ~40 call sites pass only 4 positional args and are
  unaffected; exactly 3 call sites pass a 5th positional `errorMessage` argument and MUST be
  updated to insert `zColumn` before it — `Project.cpp`'s `loadFromFile` replay,
  `DataTabWidget.cpp`'s `confirmLoad()`, and `test_project.cpp`'s
  `loadGeoEasFailsGracefullyOnBadPath` test — all three are fixed in this task).
- Produces: `Project::geoEasZColumn() const` (returns `-1` when no Z column was selected),
  `.vwproj` JSON persistence of the Z column selection (new `"z"` key in the `geoEasColumns`
  object, read back via `.toInt(-1)` so OLDER `.vwproj` files saved before this plan — which have
  no `"z"` key at all — still load correctly as 2D), `DataTabWidget`'s new `zColumnCombo_`
  (objectName `"zColumnCombo"`, matching this file's existing `xColumnCombo`/`yColumnCombo`/
  `valueColumnCombo` objectName convention), whose first item is always `"(none)"` (index 0 means
  `zColumn = -1`; index `i > 0` means `zColumn = i - 1` into the file's variable list).
- Consumed by: Task 3 (a dataset loaded with a real Z column has `is3D() == true`, which
  `computeExperimentalVariogram` branches on).

- [ ] **Step 1: Write the failing tests**

Add these test methods to `VarioWinReborn/tests/test_project.cpp`, inside `TestProject`, right
after the existing `loadGeoEasFailsGracefullyOnBadPath` test:

```cpp
    void loadGeoEasWithZColumnMarksDatasetAs3D() {
        Project project;
        // GOSSAN.DAT columns: sample(0), easting(1), northing(2),
        // elevation(3), length(4), gold(5), silver(6) -- elevation is a
        // real column already present in this fixture, giving a genuine
        // ground-truth Z source rather than a synthetic one.
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));
        QVERIFY(project.dataset()->is3D());
        QCOMPARE(project.geoEasZColumn(), 3);
        QVERIFY(qAbs(project.dataset()->points()[0].z.value() - 458.7) < 1e-9);
    }

    void loadGeoEasWithoutZColumnStaysDefaultUnchanged2D() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        QVERIFY(!project.dataset()->is3D());
        QCOMPARE(project.geoEasZColumn(), -1);
    }

    void saveAndReloadPreservesZColumnSelection() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("session_3d.vwproj");
        QVERIFY(project.saveToFile(path));

        Project reloaded;
        QVERIFY(reloaded.loadFromFile(path));
        QVERIFY(reloaded.dataset()->is3D());
        QCOMPARE(reloaded.geoEasZColumn(), 3);
    }
```

Then fix the ONE existing test call site that breaks under the new signature (5th positional
argument was `&error`, now needs `-1` inserted before it): find the existing
`loadGeoEasFailsGracefullyOnBadPath` test and change its call from:

```cpp
        const bool ok = project.loadGeoEas("fixtures/DOES_NOT_EXIST.DAT", 0, 1, 2, &error);
```

to:

```cpp
        const bool ok = project.loadGeoEas("fixtures/DOES_NOT_EXIST.DAT", 0, 1, 2, -1, &error);
```

Add these test methods to `VarioWinReborn/tests/test_data_tab_widget.cpp`, inside
`TestDataTabWidget`, right after the existing `confirmLoadPopulatesTableAndProject` test (add
`#include <QDir>` alongside the existing includes if a temp-path helper is needed — not needed
here since these tests use fixture files directly, not temp files):

```cpp
    void openFilePopulatesZColumnComboWithNoneFirst() {
        Project project;
        DataTabWidget widget(&project);

        widget.openFile("fixtures/GOSSAN.DAT");

        auto* zCombo = widget.findChild<QComboBox*>("zColumnCombo");
        QVERIFY(zCombo != nullptr);
        QCOMPARE(zCombo->count(), 8); // "(none)" + 7 variable names
        QCOMPARE(zCombo->itemText(0), QString("(none)"));
        QCOMPARE(zCombo->itemText(4), QString("elevation metres")); // index 4 = "(none)" + column 3
    }

    void confirmLoadWithNoneZSelectionStaysDefaultUnchanged2D() {
        Project project;
        DataTabWidget widget(&project);

        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        // zColumnCombo left at its default index 0 ("(none)") deliberately.
        widget.confirmLoad();

        QVERIFY(project.hasDataset());
        QVERIFY(!project.dataset()->is3D());
        QCOMPARE(project.geoEasZColumn(), -1);
    }

    void confirmLoadWithZSelectionLoads3DDataset() {
        Project project;
        DataTabWidget widget(&project);

        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.findChild<QComboBox*>("zColumnCombo")->setCurrentIndex(4); // elevation
        widget.confirmLoad();

        QVERIFY(project.hasDataset());
        QVERIFY(project.dataset()->is3D());
        QCOMPARE(project.geoEasZColumn(), 3);
    }
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_project test_data_tab_widget`
Expected: FAIL to compile — `Project::loadGeoEas` doesn't accept a 5th `zColumn` argument yet,
`Project::geoEasZColumn()` doesn't exist, `zColumnCombo` doesn't exist.

- [ ] **Step 3: Extend `Project.hpp`**

In `VarioWinReborn/src/gui/Project.hpp`, replace the existing `loadGeoEas` declaration and its doc
comment:

```cpp
    // xColumn/yColumn/valueColumn are 0-based indices into the loaded file's
    // variable list. Returns false (and fills errorMessage if non-null) on
    // failure; on success, replaces any existing dataset and clears any
    // decluster/variogram results computed from the previous one.
    bool loadGeoEas(const QString& path, int xColumn, int yColumn, int valueColumn,
                     QString* errorMessage = nullptr);
```

with:

```cpp
    // xColumn/yColumn/valueColumn/zColumn are 0-based indices into the
    // loaded file's variable list. zColumn defaults to -1, meaning "no Z
    // column selected" -- the dataset loads as 2D exactly as it did before
    // this parameter existed (default-unchanged behavior). Passing a
    // zColumn >= 0 loads a 3D dataset (Dataset::is3D() becomes true).
    // Returns false (and fills errorMessage if non-null) on failure; on
    // success, replaces any existing dataset and clears any
    // decluster/variogram results computed from the previous one.
    bool loadGeoEas(const QString& path, int xColumn, int yColumn, int valueColumn,
                     int zColumn = -1, QString* errorMessage = nullptr);
```

Add a `geoEasZColumn()` accessor right after the existing `geoEasValueColumn()`:

```cpp
    int geoEasXColumn() const { return geoEasXColumn_; }
    int geoEasYColumn() const { return geoEasYColumn_; }
    int geoEasValueColumn() const { return geoEasValueColumn_; }
    // -1 means no Z column was selected (2D load); only meaningful when
    // datasetSourceKind() == GeoEas.
    int geoEasZColumn() const { return geoEasZColumn_; }
```

Add the backing member right after `geoEasValueColumn_` in the private section:

```cpp
    int geoEasXColumn_ = 0;
    int geoEasYColumn_ = 0;
    int geoEasValueColumn_ = 0;
    int geoEasZColumn_ = -1;
```

- [ ] **Step 4: Extend `Project.cpp`**

Replace the existing `Project::loadGeoEas` function body with:

```cpp
bool Project::loadGeoEas(const QString& path, int xColumn, int yColumn, int valueColumn,
                          int zColumn, QString* errorMessage) {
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
        vw::DataPoint point;
        point.x = row[static_cast<std::size_t>(xColumn)];
        point.y = row[static_cast<std::size_t>(yColumn)];
        point.values = {row[static_cast<std::size_t>(valueColumn)]};
        point.weight = 1.0;
        if (zColumn >= 0) {
            point.z = row[static_cast<std::size_t>(zColumn)];
        }
        points.push_back(std::move(point));
    }

    dataset_ = vw::Dataset({table.variableNames[static_cast<std::size_t>(valueColumn)]}, points);
    originalValues_.clear();
    originalValues_.reserve(points.size());
    for (const auto& p : points) {
        originalValues_.push_back(p.values[0]);
    }
    dataTransform_ = vw::transform::TransformKind::None;
    dataTransformLogShift_ = 0.0;
    normalScoreLookupTable_.clear();
    datasetSourceKind_ = DatasetSourceKind::GeoEas;
    datasetSourcePath_ = path;
    geoEasXColumn_ = xColumn;
    geoEasYColumn_ = yColumn;
    geoEasValueColumn_ = valueColumn;
    geoEasZColumn_ = zColumn;
    declusterMethod_ = DeclusterMethod::None;
    lastCellDeclusterParams_.reset();
    lastComputeParams_.reset();
    declusterResult_.reset();
    variogram_.reset();

    emit datasetChanged();
    emit declusterChanged();
    emit variogramChanged();
    return true;
}
```

In `Project::saveToFile`, inside the `if (datasetSourceKind_ == DatasetSourceKind::GeoEas)` branch,
add the `"z"` key right after `"value"`:

```cpp
        if (datasetSourceKind_ == DatasetSourceKind::GeoEas) {
            datasetObj["loader"] = "geoeas";
            QJsonObject cols;
            cols["x"] = geoEasXColumn_;
            cols["y"] = geoEasYColumn_;
            cols["value"] = geoEasValueColumn_;
            cols["z"] = geoEasZColumn_;
            datasetObj["geoEasColumns"] = cols;
        } else {
```

In `Project::loadFromFile`, replace the `loadGeoEas` replay call:

```cpp
        if (loader == "geoeas") {
            const QJsonObject cols = datasetObj.value("geoEasColumns").toObject();
            ok = loadGeoEas(sourcePath, cols.value("x").toInt(), cols.value("y").toInt(),
                             cols.value("value").toInt(), &loadError);
```

with:

```cpp
        if (loader == "geoeas") {
            const QJsonObject cols = datasetObj.value("geoEasColumns").toObject();
            // .toInt(-1): older .vwproj files saved before this plan have no
            // "z" key at all -- default to -1 ("no Z column"), preserving
            // their 2D load exactly.
            ok = loadGeoEas(sourcePath, cols.value("x").toInt(), cols.value("y").toInt(),
                             cols.value("value").toInt(), cols.value("z").toInt(-1), &loadError);
```

- [ ] **Step 5: Extend `DataTabWidget.hpp`**

Add `QComboBox* zColumnCombo_;` to the private section, right after `valueColumnCombo_`:

```cpp
    QComboBox* xColumnCombo_;
    QComboBox* yColumnCombo_;
    QComboBox* valueColumnCombo_;
    QComboBox* zColumnCombo_;
```

- [ ] **Step 6: Extend `DataTabWidget.cpp`**

In the constructor, right after `valueColumnCombo_`'s construction, add:

```cpp
    valueColumnCombo_ = new QComboBox(this);
    valueColumnCombo_->setObjectName("valueColumnCombo");

    zColumnCombo_ = new QComboBox(this);
    zColumnCombo_->setObjectName("zColumnCombo");
```

In the `columnForm` layout construction, add a Z row right after the Value column row:

```cpp
    auto* columnForm = new QFormLayout;
    columnForm->addRow("X column:", xColumnCombo_);
    columnForm->addRow("Y column:", yColumnCombo_);
    columnForm->addRow("Value column:", valueColumnCombo_);
    columnForm->addRow("Z column (optional):", zColumnCombo_);
```

In `openFile()`, populate `zColumnCombo_` alongside the other three, with `"(none)"` as its first
entry:

```cpp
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
    zColumnCombo_->clear();
    xColumnCombo_->addItems(names);
    yColumnCombo_->addItems(names);
    valueColumnCombo_->addItems(names);
    zColumnCombo_->addItem("(none)");
    zColumnCombo_->addItems(names);

    statusLabel_->setText("Ready to load: " + path);
    confirmButton_->setEnabled(true);
}
```

In `confirmLoad()`, compute `zColumn` from the combo's index (`0` = "(none)" = `-1`; `i > 0` maps to
`names[i - 1]`, i.e. column index `i - 1`) and pass it through:

```cpp
void DataTabWidget::confirmLoad() {
    const int zIndex = zColumnCombo_->currentIndex();
    const int zColumn = (zIndex <= 0) ? -1 : (zIndex - 1);

    QString error;
    const bool ok = project_->loadGeoEas(pendingFilePath_, xColumnCombo_->currentIndex(),
                                          yColumnCombo_->currentIndex(),
                                          valueColumnCombo_->currentIndex(), zColumn, &error);
    if (!ok) {
        statusLabel_->setText("Load failed: " + error);
        return;
    }

    statusLabel_->setText("Loaded " + QString::number(project_->dataset()->pointCount()) +
                           " points from " + pendingFilePath_);

    vectorValueFieldCombo_->clear();
    pendingVectorFilePath_.clear();
    vectorLoadButton_->setEnabled(false);

    refreshTable();
    syncTransformControlsFromProject();
    updateTransformStatusLabel();
}
```

In `loadVectorFieldAndRefresh()`, clear `zColumnCombo_` alongside the other GeoEAS picker state
(parallel fix to the existing x/y/value clearing, so a stray click on "Load" after a vector load
can't reload a stale GeoEAS Z selection either):

```cpp
    xColumnCombo_->clear();
    yColumnCombo_->clear();
    valueColumnCombo_->clear();
    zColumnCombo_->clear();
    pendingFilePath_.clear();
    confirmButton_->setEnabled(false);
```

In `refreshFromProject()`, extend the GeoEAS branch to populate and restore `zColumnCombo_`'s
selection, and clear it in the other two branches (Vector, no-dataset):

```cpp
    if (project_->datasetSourceKind() == Project::DatasetSourceKind::GeoEas) {
        QString error;
        const QStringList names =
            peekGeoEasVariableNames(project_->datasetSourcePath(), &error);
        if (!names.isEmpty()) {
            xColumnCombo_->clear();
            yColumnCombo_->clear();
            valueColumnCombo_->clear();
            zColumnCombo_->clear();
            xColumnCombo_->addItems(names);
            yColumnCombo_->addItems(names);
            valueColumnCombo_->addItems(names);
            zColumnCombo_->addItem("(none)");
            zColumnCombo_->addItems(names);
            xColumnCombo_->setCurrentIndex(project_->geoEasXColumn());
            yColumnCombo_->setCurrentIndex(project_->geoEasYColumn());
            valueColumnCombo_->setCurrentIndex(project_->geoEasValueColumn());
            zColumnCombo_->setCurrentIndex(
                project_->geoEasZColumn() < 0 ? 0 : project_->geoEasZColumn() + 1);
        }
        pendingFilePath_ = project_->datasetSourcePath();
        confirmButton_->setEnabled(true);

        vectorValueFieldCombo_->clear();
        pendingVectorFilePath_.clear();
        vectorLoadButton_->setEnabled(false);
    } else if (project_->datasetSourceKind() == Project::DatasetSourceKind::Vector) {
        QString error;
        const QStringList fields =
            peekVectorFieldNames(project_->datasetSourcePath(), &error);
        vectorValueFieldCombo_->clear();
        if (!fields.isEmpty()) {
            vectorValueFieldCombo_->addItems(fields);
            const int idx = vectorValueFieldCombo_->findText(project_->vectorValueField());
            vectorValueFieldCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
        }
        pendingVectorFilePath_ = project_->datasetSourcePath();
        vectorLoadButton_->setEnabled(fields.size() > 1);

        xColumnCombo_->clear();
        yColumnCombo_->clear();
        valueColumnCombo_->clear();
        zColumnCombo_->clear();
        pendingFilePath_.clear();
        confirmButton_->setEnabled(false);
    } else {
        xColumnCombo_->clear();
        yColumnCombo_->clear();
        valueColumnCombo_->clear();
        zColumnCombo_->clear();
        pendingFilePath_.clear();
        confirmButton_->setEnabled(false);

        vectorValueFieldCombo_->clear();
        pendingVectorFilePath_.clear();
        vectorLoadButton_->setEnabled(false);
    }
```

(The rest of `refreshFromProject()` — decluster/transform resync, `refreshTable()` — is unchanged;
only the three branches shown above are touched.)

- [ ] **Step 7: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R "ProjectTest|DataTabWidgetTest"`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_project test_data_tab_widget && cd build-linux && ctest --output-on-failure -R 'ProjectTest|DataTabWidgetTest'"`
Expected on both: `100% tests passed`.

Then the full suite on both platforms:
Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 29`.

- [ ] **Step 8: Commit**

```bash
git add VarioWinReborn/src/gui/Project.hpp VarioWinReborn/src/gui/Project.cpp VarioWinReborn/src/gui/DataTabWidget.hpp VarioWinReborn/src/gui/DataTabWidget.cpp VarioWinReborn/tests/test_project.cpp VarioWinReborn/tests/test_data_tab_widget.cpp
git commit -m "feat(gui): GeoEAS Z-column picker for 3D dataset loading"
```

---

## Task 3: 3D Direction Representation + Experimental Variogram Computation

**Files:**
- Modify: `VarioWinReborn/src/core/vw_types/include/vw/types/experimental_variogram.hpp`
- Modify: `VarioWinReborn/src/core/vw_variogram/include/vw/variogram/experimental_variogram.hpp`
- Modify: `VarioWinReborn/src/core/vw_variogram/src/experimental_variogram.cpp`
- Modify: `VarioWinReborn/src/gui/Project.cpp`
- Modify: `VarioWinReborn/tests/test_experimental_variogram.cpp`
- Modify: `VarioWinReborn/tests/test_variogram_computation.cpp`
- Modify: `VarioWinReborn/tests/test_project.cpp`

**Interfaces:**
- Produces: `vw::variogram::DirectionalParams::dipDeg` (`std::optional<double>`, placed **after**
  the existing `angleToleranceDeg` — ~40 two-argument positional `DirectionalParams{dir, tol}`
  call sites exist across the codebase (`test_variogram_computation.cpp`, `test_model_tab_widget.cpp`,
  `test_project.cpp`, `VariogramTabWidget.cpp`, `Project.cpp`, and others), so `dipDeg` is placed
  last so every one of them keeps compiling unchanged with `dipDeg` defaulting to `std::nullopt` —
  the same reasoning already used for `DataPoint::z` in Task 1), `vw::DirectionalVariogram::dipDeg` (same type, placed after
  `lags` — this is the OUTPUT-side twin of the INPUT-side `DirectionalParams::dipDeg`, needed so a
  consumer of a computed `ExperimentalVariogram` — Task 5's `autoFit3D` in particular — can recover
  which `(azimuth,dip)` pair produced each direction without needing the original `ComputeParams`).
  `computeExperimentalVariogram` gains a new internal 3D code path (selected by
  `dataset.is3D()`), left as a **separate function** from the existing 2D loop so the 2D loop stays
  byte-for-byte unchanged (design doc: "This is a new code path alongside the existing 2D one...
  not a modification of it"). Throws `std::invalid_argument` if any direction's `dipDeg.has_value()`
  disagrees with `dataset.is3D()` (a 3D dataset requires every direction to have `dipDeg` set, and a
  2D dataset requires none of them to).
- Consumed by: Task 5 (`autoFit3D` reads `DirectionalVariogram::dipDeg` to reconstruct each lag's
  3D unit vector).

- [ ] **Step 1: Write the failing tests**

Add this test method to `VarioWinReborn/tests/test_experimental_variogram.cpp`, inside
`TestExperimentalVariogram`, right after the existing `lagBinHasAllFiveMeasureFields` test:

```cpp
    void directionCanCarryOptionalDipDeg() {
        DirectionalVariogram dv;
        QVERIFY(!dv.dipDeg.has_value()); // unset by default -- 2D direction, existing behavior
        dv.dipDeg = 30.0;
        QVERIFY(dv.dipDeg.has_value());
        QCOMPARE(dv.dipDeg.value(), 30.0);
    }
```

Add `#include <stdexcept>` to `VarioWinReborn/tests/test_variogram_computation.cpp`'s existing
include block (needed for `QVERIFY_THROWS_EXCEPTION(std::invalid_argument, ...)` below). Add these
test methods inside `TestVariogramComputation`, right after the existing
`covarianceIsZeroWhenNoPairsInBin` test, before the closing `};`:

```cpp
    void verticalDirectionMatchesHandTracedExample() {
        // A vertical (dip=90) search direction collapses the unit vector to
        // exactly (0,0,1) regardless of azimuth (cos(90)=0 kills the
        // horizontal component) -- isolates the z axis with zero trig
        // rounding, the simplest possible genuine 3D case.
        Dataset ds({"v"}, {
            {0.0, 0.0, {10.0}, 1.0, 0.0},      // A
            {0.0, 0.0, {13.0}, 1.0, 10.0},     // B, directly above A
            {0.0, 0.0, {15.0}, 1.0, 20.0},     // C, directly above A (and B)
            {100.0, 0.0, {1000.0}, 1.0, 0.0},  // D, far off-axis -- must be excluded
        });
        QVERIFY(ds.is3D());

        ComputeParams params;
        params.lagSpacing = 10.0;
        params.numLags = 3;
        DirectionalParams dir;
        dir.directionDeg = 0.0; // irrelevant when dip=90 -- cos(90)=0 kills it
        dir.dipDeg = 90.0;
        dir.angleToleranceDeg = 22.5;
        params.directions = {dir};

        auto result = computeExperimentalVariogram(ds, 0, params);
        QCOMPARE(result.directions()[0].dipDeg.value(), 90.0);

        const auto& lags = result.directions()[0].lags;
        QCOMPARE(lags[0].pairCount, std::size_t(0));
        QCOMPARE(lags[1].pairCount, std::size_t(2)); // A-B, B-C, both h=10
        QCOMPARE(lags[2].pairCount, std::size_t(1)); // A-C, h=20
        QVERIFY(qAbs(lags[1].meanDistance - 10.0) < 1e-9);
        QVERIFY(qAbs(lags[2].meanDistance - 20.0) < 1e-9);
        // A-B: diff=-3 -> 9; B-C: diff=-2 -> 4; gamma=(9+4)/(2*2)=3.25
        QVERIFY(qAbs(lags[1].variogramValue - 3.25) < 1e-9);
        // A-C: diff=-5 -> 25; gamma=25/(2*1)=12.5
        QVERIFY(qAbs(lags[2].variogramValue - 12.5) < 1e-9);
    }

    void nonTrivialDipAndAzimuthMatchesHandTracedExample() {
        // A genuine (azimuth=0, dip=30) direction: ux=cos(30)=sqrt(3)/2,
        // uy=0, uz=sin(30)=0.5. B and C are placed EXACTLY on this ray from
        // A (at t=10 and t=20) using the exact surd values, so h works out
        // to clean integers (10 and 20) despite the irrational unit-vector
        // components. D sits 10 units along pure +Y, which this search
        // direction's cosine tolerance (22.5deg, cos~=0.9239) must reject,
        // since cosTheta(A,D)=0 exactly (uy=0 for this direction).
        Dataset ds({"v"}, {
            {0.0, 0.0, {100.0}, 1.0, 0.0},              // A
            {8.6602540378, 0.0, {110.0}, 1.0, 5.0},     // B = A + 10*(ux,uy,uz)
            {17.3205080757, 0.0, {118.0}, 1.0, 10.0},   // C = A + 20*(ux,uy,uz)
            {0.0, 10.0, {999.0}, 1.0, 0.0},             // D, off-axis
        });
        QVERIFY(ds.is3D());

        ComputeParams params;
        params.lagSpacing = 10.0;
        params.numLags = 3;
        DirectionalParams dir;
        dir.directionDeg = 0.0;
        dir.dipDeg = 30.0;
        dir.angleToleranceDeg = 22.5;
        params.directions = {dir};

        auto result = computeExperimentalVariogram(ds, 0, params);
        const auto& lags = result.directions()[0].lags;

        QCOMPARE(lags[0].pairCount, std::size_t(0));
        QCOMPARE(lags[1].pairCount, std::size_t(2)); // A-B, B-C
        QCOMPARE(lags[2].pairCount, std::size_t(1)); // A-C
        QVERIFY(qAbs(lags[1].meanDistance - 10.0) < 1e-6);
        QVERIFY(qAbs(lags[2].meanDistance - 20.0) < 1e-6);
        // A-B: diff=-10 -> 100; B-C: diff=-8 -> 64; gamma=(100+64)/(2*2)=41.0
        QVERIFY(qAbs(lags[1].variogramValue - 41.0) < 1e-6);
        // A-C: diff=-18 -> 324; gamma=324/(2*1)=162.0
        QVERIFY(qAbs(lags[2].variogramValue - 162.0) < 1e-6);
    }

    void throwsWhenDirectionHasDipButDatasetIs2D() {
        Dataset ds({"v"}, {{0.0, 0.0, {1.0}, 1.0}, {10.0, 0.0, {2.0}, 1.0}}); // no z
        ComputeParams params;
        params.lagSpacing = 5.0;
        params.numLags = 2;
        DirectionalParams dir;
        dir.directionDeg = 0.0;
        dir.dipDeg = 10.0; // set, but dataset is 2D
        params.directions = {dir};
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, computeExperimentalVariogram(ds, 0, params));
    }

    void throwsWhenDatasetIs3DButDirectionHasNoDip() {
        Dataset ds({"v"}, {{0.0, 0.0, {1.0}, 1.0, 0.0}, {10.0, 0.0, {2.0}, 1.0, 5.0}}); // z set
        ComputeParams params;
        params.lagSpacing = 5.0;
        params.numLags = 2;
        params.directions = {DirectionalParams{0.0, 22.5}}; // dipDeg unset
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, computeExperimentalVariogram(ds, 0, params));
    }
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_experimental_variogram test_variogram_computation`
Expected: FAIL to compile — `DirectionalVariogram::dipDeg`/`DirectionalParams::dipDeg` don't exist
yet, and `DataPoint`'s 5th positional `z` argument used in the new tests doesn't exist until Task 1
is merged (Task 1 must land before this task, per the dependency map).

- [ ] **Step 3: Extend `vw/types/experimental_variogram.hpp`**

In `VarioWinReborn/src/core/vw_types/include/vw/types/experimental_variogram.hpp`, add
`#include <optional>` to the includes, and update `DirectionalVariogram`:

```cpp
// VarioWinReborn/src/core/vw_types/include/vw/types/experimental_variogram.hpp
#pragma once

#include <cstddef>
#include <optional>
#include <vector>

namespace vw {

struct VariogramLagBin {
    std::size_t pairCount = 0;
    double meanDistance = 0.0;
    double variogramValue = 0.0;

    // Tail ("-h") / head ("+h") statistics, canonicalized by direction: head
    // is the point reached by moving along +direction from tail. Pair-weighted
    // by w_i*w_j, same convention as variogramValue.
    double meanTail = 0.0;
    double meanHead = 0.0;
    double varTail = 0.0;
    double varHead = 0.0;

    // Derived from the fields above (see Task 2 for the confirmed formulas):
    double stdVariogramValue = 0.0;
    double covarianceValue = 0.0;
    double correlogramValue = 0.0;
    // Mean absolute difference, same 1/2N convention as variogramValue:
    double madogramValue = 0.0;
};

struct DirectionalVariogram {
    // Math convention: 0 = East (+X), increasing counterclockwise.
    double directionDeg = 0.0;
    std::vector<VariogramLagBin> lags;
    // Unset (default) means this direction was computed against a 2D
    // dataset (existing behavior). Set exactly when the
    // vw::variogram::DirectionalParams that produced this had dipDeg set
    // (see computeExperimentalVariogram's 3D path) -- the output-side twin
    // of DirectionalParams::dipDeg, letting a consumer of an already-
    // computed ExperimentalVariogram (e.g. Task 5's autoFit3D) recover
    // which (azimuth,dip) pair produced each direction.
    std::optional<double> dipDeg = std::nullopt;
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

- [ ] **Step 4: Extend `vw/variogram/experimental_variogram.hpp`**

In `VarioWinReborn/src/core/vw_variogram/include/vw/variogram/experimental_variogram.hpp`, add
`#include <optional>` and update `DirectionalParams`:

```cpp
// VarioWinReborn/src/core/vw_variogram/include/vw/variogram/experimental_variogram.hpp
#pragma once

#include <optional>
#include <vector>

#include "vw/types/dataset.hpp"
#include "vw/types/experimental_variogram.hpp"

namespace vw::variogram {

struct DirectionalParams {
    // Math convention: 0 = East (+X), increasing counterclockwise.
    double directionDeg = 0.0;
    double angleToleranceDeg = 22.5;
    // Unset (default) means this is a 2D direction (existing behavior,
    // existing math, byte-identical). When set, the dataset queried with
    // this direction must be 3D (Dataset::is3D()); a 3D dataset queried
    // with a direction that leaves this unset is also rejected (see
    // computeExperimentalVariogram's doc comment below) -- "which vertical
    // slice" would otherwise be ambiguous rather than defaulting to
    // something implicit.
    std::optional<double> dipDeg = std::nullopt;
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
//
// Dimensionality: dataset.is3D() selects between two completely separate
// code paths -- 2D (existing, unchanged) or 3D (new). Throws
// std::invalid_argument if any direction's dipDeg presence disagrees with
// dataset.is3D(): a 3D dataset requires EVERY direction to have dipDeg set,
// and a 2D dataset requires NONE of them to. Mixing is not allowed --
// "which vertical slice" would be ambiguous for a 2D-only direction against
// 3D data, and a dip angle is meaningless against 2D data.
vw::ExperimentalVariogram computeExperimentalVariogram(const Dataset& dataset,
                                                         int variableIndex,
                                                         const ComputeParams& params);

} // namespace vw::variogram
```

- [ ] **Step 5: Extend `experimental_variogram.cpp`**

Replace the full contents of `VarioWinReborn/src/core/vw_variogram/src/experimental_variogram.cpp`
with:

```cpp
// VarioWinReborn/src/core/vw_variogram/src/experimental_variogram.cpp
#include "vw/variogram/experimental_variogram.hpp"

#include <cmath>
#include <stdexcept>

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

// 3D counterpart of computeExperimentalVariogram's 2D loop below -- same
// tolerance-cone/binning/tail-head/madogram logic, extended with a z
// coordinate: the unit search vector is built from (directionDeg, dipDeg)
// instead of directionDeg alone, and lag distance is
// sqrt(dx^2+dy^2+dz^2) instead of sqrt(dx^2+dy^2). Deliberately a SEPARATE
// function rather than a modification of the existing 2D loop, so the 2D
// path stays byte-for-byte unchanged (this plan's Global Constraints).
// Every point in dataset.points() MUST have z set -- only called when
// dataset.is3D() is true (checked by the dispatcher below), and every
// direction MUST have dipDeg set (checked by the same dispatcher).
vw::ExperimentalVariogram computeExperimentalVariogram3D(const Dataset& dataset,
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
        const double dipRad = dir.dipDeg.value() * kPi / 180.0;
        // Unit search vector: dip=0 reduces exactly to the 2D (ux,uy)
        // vector below (uz=0, cos(dip)=1), the required 2D-reduction
        // property. dip=90 (straight up/down) collapses ux=uy=0
        // regardless of azimuth, since cos(90)=0.
        const double ux = std::cos(dipRad) * std::cos(dirRad);
        const double uy = std::cos(dipRad) * std::sin(dirRad);
        const double uz = std::sin(dipRad);
        const double cosTolerance = std::cos(dir.angleToleranceDeg * kPi / 180.0);

        std::vector<double> sumH(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumWSq(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumW(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<std::size_t> count(static_cast<std::size_t>(params.numLags), 0);

        std::vector<double> sumTail(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumTailSq(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumHead(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumHeadSq(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumAbsDiff(static_cast<std::size_t>(params.numLags), 0.0);

        for (std::size_t i = 0; i < n; ++i) {
            for (std::size_t j = i + 1; j < n; ++j) {
                const double dx = points[j].x - points[i].x;
                const double dy = points[j].y - points[i].y;
                const double dz = points[j].z.value() - points[i].z.value();
                const double h = std::sqrt(dx * dx + dy * dy + dz * dz);

                if (h > 0.0) {
                    const double cosTheta = (dx * ux + dy * uy + dz * uz) / h;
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
                const double pairWeight = wi * wj;

                double zTail = points[i].values[vi];
                double zHead = points[j].values[vi];
                if (h > 0.0) {
                    const double alongDirection = dx * ux + dy * uy + dz * uz;
                    if (alongDirection < 0.0) {
                        std::swap(zTail, zHead);
                    }
                }

                const double diff = points[i].values[vi] - points[j].values[vi];
                const std::size_t ubin = static_cast<std::size_t>(bin);

                sumH[ubin] += h;
                sumWSq[ubin] += pairWeight * diff * diff;
                sumW[ubin] += pairWeight;
                count[ubin] += 1;

                sumTail[ubin] += pairWeight * zTail;
                sumTailSq[ubin] += pairWeight * zTail * zTail;
                sumHead[ubin] += pairWeight * zHead;
                sumHeadSq[ubin] += pairWeight * zHead * zHead;
                sumAbsDiff[ubin] += pairWeight * std::abs(zHead - zTail);
            }
        }

        vw::DirectionalVariogram directional;
        directional.directionDeg = dir.directionDeg;
        directional.dipDeg = dir.dipDeg;
        for (int k = 0; k < params.numLags; ++k) {
            const auto uk = static_cast<std::size_t>(k);
            vw::VariogramLagBin lag;
            lag.pairCount = count[uk];
            lag.meanDistance = (count[uk] > 0) ? (sumH[uk] / count[uk]) : 0.0;
            lag.variogramValue = (sumW[uk] > 0.0) ? (sumWSq[uk] / (2.0 * sumW[uk])) : 0.0;

            if (sumW[uk] > 0.0) {
                lag.meanTail = sumTail[uk] / sumW[uk];
                lag.meanHead = sumHead[uk] / sumW[uk];
                lag.varTail = (sumTailSq[uk] / sumW[uk]) - (lag.meanTail * lag.meanTail);
                lag.varHead = (sumHeadSq[uk] / sumW[uk]) - (lag.meanHead * lag.meanHead);
                lag.madogramValue = sumAbsDiff[uk] / (2.0 * sumW[uk]);

                const double avgVar = (lag.varTail + lag.varHead) / 2.0;
                const double meanDiff = lag.meanTail - lag.meanHead;
                lag.covarianceValue = avgVar + (meanDiff * meanDiff) / 2.0 - lag.variogramValue;

                const double denom = std::sqrt(lag.varTail * lag.varHead);
                if (denom > 0.0) {
                    lag.correlogramValue = lag.covarianceValue / denom;
                    lag.stdVariogramValue = lag.variogramValue / denom;
                }
            }

            directional.lags.push_back(lag);
        }
        result.addDirection(directional);
    }

    return result;
}

} // namespace

vw::ExperimentalVariogram computeExperimentalVariogram(const Dataset& dataset,
                                                         int variableIndex,
                                                         const ComputeParams& params) {
    for (const auto& dir : params.directions) {
        if (dataset.is3D() != dir.dipDeg.has_value()) {
            throw std::invalid_argument(
                "computeExperimentalVariogram: a 3D dataset requires every direction to have "
                "dipDeg set, and a 2D dataset requires none of them to -- mixing 2D and 3D "
                "directions against one dataset is ambiguous (which vertical slice?) and not "
                "allowed");
        }
    }

    if (dataset.is3D()) {
        return computeExperimentalVariogram3D(dataset, variableIndex, params);
    }

    // --- Everything below this point is the pre-existing 2D path, BYTE-FOR-
    // BYTE UNCHANGED from before this plan. ---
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

        std::vector<double> sumTail(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumTailSq(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumHead(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumHeadSq(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumAbsDiff(static_cast<std::size_t>(params.numLags), 0.0);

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
                const double pairWeight = wi * wj;

                double zTail = points[i].values[vi];
                double zHead = points[j].values[vi];
                if (h > 0.0) {
                    const double alongDirection = dx * ux + dy * uy;
                    if (alongDirection < 0.0) {
                        std::swap(zTail, zHead);
                    }
                }

                const double diff = points[i].values[vi] - points[j].values[vi];
                const std::size_t ubin = static_cast<std::size_t>(bin);

                sumH[ubin] += h;
                sumWSq[ubin] += pairWeight * diff * diff;
                sumW[ubin] += pairWeight;
                count[ubin] += 1;

                sumTail[ubin] += pairWeight * zTail;
                sumTailSq[ubin] += pairWeight * zTail * zTail;
                sumHead[ubin] += pairWeight * zHead;
                sumHeadSq[ubin] += pairWeight * zHead * zHead;
                sumAbsDiff[ubin] += pairWeight * std::abs(zHead - zTail);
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

            if (sumW[uk] > 0.0) {
                lag.meanTail = sumTail[uk] / sumW[uk];
                lag.meanHead = sumHead[uk] / sumW[uk];
                lag.varTail = (sumTailSq[uk] / sumW[uk]) - (lag.meanTail * lag.meanTail);
                lag.varHead = (sumHeadSq[uk] / sumW[uk]) - (lag.meanHead * lag.meanHead);
                lag.madogramValue = sumAbsDiff[uk] / (2.0 * sumW[uk]);

                const double avgVar = (lag.varTail + lag.varHead) / 2.0;
                const double meanDiff = lag.meanTail - lag.meanHead;
                lag.covarianceValue = avgVar + (meanDiff * meanDiff) / 2.0 - lag.variogramValue;

                const double denom = std::sqrt(lag.varTail * lag.varHead);
                if (denom > 0.0) {
                    lag.correlogramValue = lag.covarianceValue / denom;
                    lag.stdVariogramValue = lag.variogramValue / denom;
                }
            }

            directional.lags.push_back(lag);
        }
        result.addDirection(directional);
    }

    return result;
}

} // namespace vw::variogram
```

- [ ] **Step 6: Guard `Project::computeVariogram` against the new uncaught-exception path**

Loading a 3D dataset through the GUI is already possible after Task 2, but no GUI wiring for
3D-aware directions exists yet (that's explicitly deferred, per the design spec's out-of-scope
list). Without this guard, a user could load a 3D dataset, then click "Compute" on the existing
Variogram tab (which only ever builds 2D-only `DirectionalParams`, no `dipDeg`) — triggering the
`std::invalid_argument` this task just added, uncaught, out of `Project::computeVariogram`,
crashing the app. This is a real, user-reachable gap this task introduces by making 3D data
loadable one task before any 3D-aware variogram UI exists — close it here rather than leaving it
open across the rest of this plan's tasks.

In `VarioWinReborn/src/gui/Project.cpp`, change `computeVariogram` from:

```cpp
bool Project::computeVariogram(const vw::variogram::ComputeParams& params) {
    if (!dataset_) {
        return false;
    }

    variogram_ = vw::variogram::computeExperimentalVariogram(*dataset_, 0, params);
    lastComputeParams_ = params;
    emit variogramChanged();
    return true;
}
```

to:

```cpp
bool Project::computeVariogram(const vw::variogram::ComputeParams& params) {
    if (!dataset_) {
        return false;
    }

    // 3D datasets are loadable (Task 2) before any 3D-aware direction-picker UI exists.
    // computeExperimentalVariogram throws std::invalid_argument if a 3D dataset is queried
    // with 2D-only (no dipDeg) directions -- which is exactly what today's Variogram tab
    // always builds. Catch it here so this stays a clean "compute failed" return instead of
    // an uncaught exception crashing the app; a real 3D-aware direction UI is future work.
    try {
        variogram_ = vw::variogram::computeExperimentalVariogram(*dataset_, 0, params);
    } catch (const std::invalid_argument&) {
        return false;
    }
    lastComputeParams_ = params;
    emit variogramChanged();
    return true;
}
```

Add `#include <stdexcept>` to `Project.cpp` if it is not already included (check first — Task 2
or an earlier plan may have already added it for an unrelated reason).

Add a regression test to `VarioWinReborn/tests/test_project.cpp` proving this: build a 3D
dataset (reuse Task 1's/Task 2's 3D `Dataset` construction helper or fixture), call
`project.computeVariogram(params)` with a `ComputeParams` whose `directions` have no `dipDeg` set
(i.e. exactly what `VariogramTabWidget` builds today), and assert it returns `false` WITHOUT
throwing (wrap the call in a way that would fail the test if an exception propagated — e.g. call
it directly inside the test body with no surrounding try/catch of your own, so an uncaught throw
fails the test via QtTest's own uncaught-exception handling) and that `project.hasVariogram()`
is still `false` afterward.

- [ ] **Step 7: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R "ExperimentalVariogramTest|VariogramComputationTest|ProjectTest"`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_experimental_variogram test_variogram_computation test_project && cd build-linux && ctest --output-on-failure -R 'ExperimentalVariogramTest|VariogramComputationTest|ProjectTest'"`
Expected on both: `100% tests passed`. In particular, confirm every pre-existing
`VariogramComputationTest` case (the `X1.VAR`-calibrated pair-count/variogram-value ground-truth
tests) still passes with its ORIGINAL expected values — those exercise ONLY the 2D path (2D
fixture, no `dipDeg` set), which was not touched, only wrapped in an early-exit branch above it.

Then the full suite on both platforms:
Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 29`.

- [ ] **Step 8: Commit**

```bash
git add VarioWinReborn/src/core/vw_types/include/vw/types/experimental_variogram.hpp VarioWinReborn/src/core/vw_variogram/include/vw/variogram/experimental_variogram.hpp VarioWinReborn/src/core/vw_variogram/src/experimental_variogram.cpp VarioWinReborn/src/gui/Project.cpp VarioWinReborn/tests/test_experimental_variogram.cpp VarioWinReborn/tests/test_variogram_computation.cpp VarioWinReborn/tests/test_project.cpp
git commit -m "feat(variogram): 3D direction (azimuth,dip) support in computeExperimentalVariogram

Also guards Project::computeVariogram against the uncaught-exception path
this creates: a 3D dataset is loadable (Task 2) one task before any
3D-aware direction-picker UI exists, and today's Variogram tab always
builds 2D-only directions -- catches the resulting std::invalid_argument
and fails cleanly instead of crashing."
```

---

## Task 4: `NestedStructure` 3D Fields + GSLIB 3D Rotation Math

This is the math-heavy task the design doc singles out for extra rigor. **Read this whole preamble
before writing any code.**

**Files:**
- Modify: `VarioWinReborn/src/core/vw_types/include/vw/types/variogram_model.hpp`
- Modify: `VarioWinReborn/src/core/vw_types/src/variogram_model.cpp`
- Modify: `VarioWinReborn/tests/test_variogram_model.cpp`

**Interfaces:**
- Produces: `NestedStructure::rangeVert`, `NestedStructure::ang2`, `NestedStructure::ang3` (all
  `double`, placed **after** the existing `angleDeg` — see the plan header's Field placement note;
  defaults reduce exactly to today's 2D behavior: `rangeVert` defaults to `rangeMajor`'s own value
  via a self-referencing default member initializer, `ang2`/`ang3` default to `0.0`),
  `VariogramModel::evaluate(double dx, double dy, double dz) const` (new overload, alongside the
  existing isotropic `evaluate(lag)` and 2D anisotropic `evaluate(dx,dy)` — neither existing
  overload is modified).
- Consumed by: Task 5 (`autoFit3D` calls `evaluate(dx,dy,dz)` and reads/writes
  `rangeVert`/`ang2`/`ang3`), Task 7 (GSLIB export reads `ang2`/`ang3`/`rangeVert` directly).

### Math derivation (read before touching code)

**Honesty disclosure, per this plan's own requirement**: the Fortran source and rotation-matrix
construction below are reconstructed from memory of GSLIB's `setrot.f` (Deutsch & Journel, *GSLIB:
Geostatistical Software Library*, 2nd ed., 1998) — this plan was written without a live copy of
`setrot.f` to check against. **The implementer MUST independently verify this against a primary
source** (a GSLIB source distribution's actual `setrot.f`, or the book itself) **before treating it
as ground truth** — do not silently trust this reconstruction. What follows IS independently
self-consistency-checked below (the resulting matrix is proven orthonormal by direct algebraic
expansion, a necessary condition for any correct rotation matrix), which gives moderate-to-good
confidence in the algebra as a *self-consistent candidate* construction, but self-consistency alone
cannot prove it matches GSLIB's own sign/row conventions exactly (a well-formed but wrongly-signed
rotation matrix would pass the same orthonormality check).

**Recalled `setrot.f` structure** (parameter names as in the book/source): given `ang1` (azimuth,
compass degrees clockwise from north), `ang2` (dip, degrees), `ang3` (rotation about the tilted
major axis, degrees), define three intermediate math-convention angles:

```
alpha = (90 - ang1) degrees   [existing convention, already used by this codebase for the 2D
                                case: NestedStructure::angleDeg stores alpha directly, not ang1 --
                                see the setrot.f wraparound branch note below]
beta  = -ang2 degrees          [negated -- this is the part most needing independent verification]
theta =  ang3 degrees          [not negated]
```

(`setrot.f` reportedly branches `alpha = 90-ang1` for `ang1 in [0,270)` vs. `alpha = 450-ang1` for
`ang1 in [270,360)`, purely to keep `alpha` in a friendly numeric range — since `sin`/`cos` are
360-degree periodic, the two branches produce identical `sin(alpha)`/`cos(alpha)`, so this detail is
irrelevant to the actual rotation matrix and is not implemented here; also irrelevant to this
codebase specifically because `angleDeg` already stores `alpha` directly, never `ang1` — the branch
would only matter if converting a raw `ang1` INTO `alpha`, which this codebase never does at the
model layer, only at GSLIB-export time via the pre-existing, already-verified `toGslibAzimuth()`.)

Converting to radians and taking sines/cosines (`cosa=cos(alpha)`, `sina=sin(alpha)`, `cosb=cos(beta)`,
`sinb=sin(beta)`, `cost=cos(theta)`, `sint=sin(theta)`), the reconstructed rotation matrix `R` (rows
are the structure's own major/minor/vertical axes, expressed in terms of the original `(dx,dy,dz)`)
is:

```
R11 = cosb*cosa                      R12 = cosb*sina                      R13 = -sinb
R21 = -cost*sina + sint*sinb*cosa    R22 = cost*cosa + sint*sinb*sina     R23 = sint*cosb
R31 = sint*sina + cost*sinb*cosa     R32 = -sint*cosa + cost*sinb*sina    R33 = cost*cosb

dMajor = R11*dx + R12*dy + R13*dz
dMinor = R21*dx + R22*dy + R23*dz
dVert  = R31*dx + R32*dy + R33*dz
```

(GSLIB's own `rotmat` additionally folds each row's anisotropy-ratio division directly into the
matrix via `afac1`/`afac2` scale factors; this codebase's existing 2D `evaluateStructureAnisotropic`
instead divides by each axis's own range AFTER rotating — `R` above is the pure rotation, unscaled,
matching that existing division-after-rotation pattern rather than GSLIB's fold-it-into-the-matrix
approach, for consistency with the 2D code already in this file.)

**Reduces exactly to the existing 2D formula** when `ang2=0, ang3=0` (`beta=0,theta=0` ⇒
`cosb=1,sinb=0,cost=1,sint=0`): `R` collapses to
`R11=cosa,R12=sina,R13=0 / R21=-sina,R22=cosa,R23=0 / R31=0,R32=0,R33=1`, i.e.
`dMajor = dx*cosa+dy*sina`, `dMinor = -dx*sina+dy*cosa` — **exactly** the existing 2D
`evaluateStructureAnisotropic`'s `dMajor`/`dMinor` formulas — and `dVert = dz`. With `rangeVert`
defaulting to `rangeMajor`, this is the required "3D-oblivious caller gets identical results"
reduction.

**Orthonormality check (self-consistency, not a GSLIB-fidelity proof)**: expanding
`R11²+R12²+R13²`, `R21²+R22²+R23²`, `R31²+R32²+R33²`, and the three row-pairwise dot products
symbolically (done by hand during this plan's writing, using exact `alpha=30°,beta=-45°,theta=60°`
surd values) confirms `R` is exactly orthonormal for that combination — every row has unit length
and every pair of rows is orthogonal. This is a **necessary** condition for `R` to be a valid
rotation matrix (holds regardless of whether the specific sign/row convention matches GSLIB's own).
**Task 4's Step 1 test `evaluate3DMatchesIsotropicEvaluateWhenAllRangesEqual` below encodes this
exact property as a regression guard**: when `rangeMajor=rangeMinor=rangeVert`, rotation cannot
change the reduced distance at all (a rotation preserves vector length), so
`evaluate(dx,dy,dz)` must equal the isotropic `evaluate(sqrt(dx²+dy²+dz²))` for ANY `angleDeg`/
`ang2`/`ang3` — if the implemented `R` is not orthonormal (e.g. a transcription sign error), this
test will fail for generic angles, not just the one hand-worked example below.

**Hand-worked numeric example** (used directly as
`evaluate3DMatchesHandDerivedRotationExample` in Step 1 below): `alpha=30°` (i.e.
`NestedStructure::angleDeg = 30.0`), `ang2=45°`, `ang3=60°` — chosen so every trig value is an exact
surd (`sin30=1/2, cos30=√3/2, sin45=cos45=√2/2, sin60=√3/2, cos60=1/2`), keeping the arithmetic
checkable by hand rather than an opaque decimal blob:

```
sina=1/2, cosa=√3/2 ; sinb=-√2/2, cosb=√2/2 ; sint=√3/2, cost=1/2

R11 = √6/4 ≈ 0.612372   R12 = √2/4 ≈ 0.353553   R13 = √2/2 ≈ 0.707107
R21 ≈ -0.780330         R22 ≈ 0.126826           R23 = √6/4 ≈ 0.612372
R31 ≈ 0.126826           R32 ≈ -0.926777          R33 = √2/4 ≈ 0.353553
```

For `dx=10, dy=20, dz=30`:

```
dMajor = R11*10+R12*20+R13*30 ≈ 34.40800
dMinor = R21*10+R22*20+R23*30 ≈ 13.10440
dVert  = R31*10+R32*20+R33*30 ≈ -6.66067
```

(Sanity check: `dMajor²+dMinor²+dVert² ≈ 1400.00 = 10²+20²+30² = |dx,dy,dz|²`, confirming length
preservation, i.e. orthonormality, for this specific `R` instance too.)

With `rangeMajor=200, rangeMinor=100, rangeVert=50`:

```
ratioMajor = dMajor/200 ≈ 0.172040
ratioMinor = dMinor/100 ≈ 0.131044
ratioVert  = dVert/50   ≈ -0.133213

reducedH = rangeMajor * sqrt(ratioMajor² + ratioMinor² + ratioVert²)
         ≈ 200 * sqrt(0.064516) ≈ 200 * 0.254000 ≈ 50.8000
```

For a Spherical structure with `sill=10` (`reducedH < rangeMajor`, so the ramp formula applies):
`hr = reducedH/rangeMajor ≈ 0.254000`,
`gamma = sill*(1.5*hr - 0.5*hr³) ≈ 10*(0.381000 - 0.008194) ≈ 3.7281`.

**If `evaluate3DMatchesHandDerivedRotationExample` fails to match within its stated tolerance once
actually compiled, re-derive this hand computation independently (e.g. a short scratch Python/
calculator check) before assuming the implementation is wrong** — this hand arithmetic chains
several 9-10-significant-figure multiplications and carries real risk of an accumulated rounding
slip; do not loosen the test's tolerance without first determining which side (the hand derivation
above, or the compiled code) is actually incorrect, matching this codebase's established
investigate-before-adjusting precedent (Plans 8/10/15/18).

- [ ] **Step 1: Write the failing tests**

Add these test methods to `VarioWinReborn/tests/test_variogram_model.cpp`, inside
`TestVariogramModel`, right after the existing `evaluateDxDyIgnoresAnisotropyForPowerModel` test,
before the closing `};`:

```cpp
    void defaultRangeVertAndAnglesReduceExactlyTo2DBehavior() {
        NestedStructure s{ModelType::Spherical, 10.0, 120.0, 40.0, 37.0}; // pre-3D 5-arg form
        QCOMPARE(s.rangeVert, s.rangeMajor);
        QCOMPARE(s.ang2, 0.0);
        QCOMPARE(s.ang3, 0.0);

        VariogramModel m;
        m.setNugget(1.0);
        m.addStructure(s);

        for (double dx : {0.0, 30.0, -20.0, 45.0}) {
            for (double dy : {0.0, 15.0, -35.0, 60.0}) {
                QVERIFY(qAbs(m.evaluate(dx, dy, 0.0) - m.evaluate(dx, dy)) < 1e-9);
            }
        }
    }

    void evaluate3DMatchesIsotropicEvaluateWhenAllRangesEqual() {
        // When rangeMajor==rangeMinor==rangeVert, ANY rotation must leave
        // the reduced distance unchanged (a rotation preserves vector
        // length) -- true for arbitrary angleDeg/ang2/ang3, not just angle
        // combinations with special structure. This is a strong regression
        // guard on R's orthonormality: a transcription sign error in the
        // rotation matrix would generically break this for most angle
        // triples, not just the specific hand-worked example below.
        VariogramModel m;
        m.setNugget(0.5);
        NestedStructure s{ModelType::Exponential, 4.0, 60.0, 60.0, 37.0};
        s.rangeVert = 60.0;
        s.ang2 = 15.0;
        s.ang3 = 50.0;
        m.addStructure(s);

        for (double dx : {0.0, 30.0, -20.0}) {
            for (double dy : {0.0, 15.0, -35.0}) {
                for (double dz : {0.0, 10.0, -25.0}) {
                    const double h = std::sqrt(dx * dx + dy * dy + dz * dz);
                    QVERIFY(qAbs(m.evaluate(dx, dy, dz) - m.evaluate(h)) < 1e-9);
                }
            }
        }
    }

    void evaluate3DMatchesHandDerivedRotationExample() {
        // Hand-derived against a from-scratch reconstruction of GSLIB's
        // setrot.f -- see this plan's Task 4 math-derivation preamble for
        // the full symbolic algebra and an EXPLICIT flag that this
        // reconstruction needs independent verification against a primary
        // GSLIB source. alpha=30, ang2=45, ang3=60 chosen for exact surd
        // (root-2/root-3/root-6) trig values, keeping the manual arithmetic
        // checkable rather than an opaque decimal blob.
        VariogramModel m;
        NestedStructure s{ModelType::Spherical, 10.0, 200.0, 100.0, 30.0};
        s.rangeVert = 50.0;
        s.ang2 = 45.0;
        s.ang3 = 60.0;
        m.addStructure(s);

        // dx=10, dy=20, dz=30 -> hand-derived reducedH ~= 50.800, hr ~=
        // 0.254, spherical gamma = sill*(1.5*hr - 0.5*hr^3) ~= 3.7281.
        QVERIFY(qAbs(m.evaluate(10.0, 20.0, 30.0) - 3.7281) < 1e-3);
    }

    void evaluate3DIgnoresAnisotropyForPowerModel() {
        VariogramModel m;
        NestedStructure s{ModelType::Power, 1.5, 1.2, 999.0, 45.0}; // nonsense rangeMinor/angle
        s.rangeVert = 777.0; // nonsense too -- Power ignores it exactly like rangeMinor/angleDeg
        s.ang2 = 20.0;
        s.ang3 = 20.0;
        m.addStructure(s);

        QVERIFY(qAbs(m.evaluate(10.0, 0.0, 0.0) - m.evaluate(10.0)) < 1e-9);
        QVERIFY(qAbs(m.evaluate(6.0, 8.0, 0.0) - m.evaluate(10.0)) < 1e-9); // same |h|=10
    }
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_variogram_model`
Expected: FAIL to compile — `NestedStructure::rangeVert`/`ang2`/`ang3` and
`VariogramModel::evaluate(dx,dy,dz)` don't exist yet.

- [ ] **Step 3: Extend `variogram_model.hpp`**

Replace the full contents of
`VarioWinReborn/src/core/vw_types/include/vw/types/variogram_model.hpp` with:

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
    // Math convention: 0 = East (+X), increasing counterclockwise. This is
    // GSLIB's "alpha" (alpha = 90 - ang1), not ang1 itself -- ang1 is only
    // materialized at GSLIB-export time (see vw::io::gslib::formatVariogramModel).
    // Used by evaluate(dx,dy) and evaluate(dx,dy,dz) below; ignored by the
    // isotropic evaluate(lag) overload.
    double angleDeg = 0.0;
    // 3D fields (Phase 1 3D support). Defaults reduce exactly to 2D
    // behavior: a caller building a NestedStructure via the pre-3D 5-field
    // aggregate form (type, sill, rangeMajor, rangeMinor, angleDeg) gets
    // rangeVert defaulted to rangeMajor's own value (self-referencing
    // default member initializer -- legal C++: rangeVert is declared after
    // rangeMajor, so rangeMajor is already initialized by the time
    // rangeVert's default runs) and ang2/ang3 defaulted to 0.0, exactly
    // matching evaluate(dx,dy,dz)'s isotropic-vertical / no-dip /
    // no-rotation reduction to the existing evaluate(dx,dy) formula. Placed
    // after angleDeg (not interleaved with the pre-3D fields) so every
    // existing 5-argument positional construction across the codebase and
    // test suite keeps compiling and behaving identically.
    double rangeVert = rangeMajor; // GSLIB a_vert.
    double ang2 = 0.0; // GSLIB dip angle (degrees); positive tilts the major axis upward from horizontal.
    double ang3 = 0.0; // GSLIB rotation about the (tilted) major axis (degrees).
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
    // (Power: as the exponent), ignores rangeMinor/angleDeg/rangeVert/ang2/ang3.
    double evaluate(double lag) const;

    // Direction-aware evaluation under 2D geometric anisotropy: each
    // structure's own rangeMajor/rangeMinor/angleDeg are used (not ignored,
    // unlike the isotropic evaluate(lag) overload above); rangeVert/ang2/
    // ang3 are NOT consulted by this overload (use evaluate(dx,dy,dz) below
    // for 3D). angleDeg is the direction of the structure's MAJOR axis,
    // math convention (0=East, CCW+). Power structures have no
    // physically-meaningful anisotropy (rangeMajor is reused as the
    // exponent there, not a distance) and fall back to the isotropic
    // formula regardless of rangeMinor/angleDeg.
    double evaluate(double dx, double dy) const;

    // Direction-aware evaluation under 3D geometric anisotropy: rotates
    // (dx,dy,dz) into each structure's own (major,minor,vertical) axes via
    // GSLIB's setrot.f rotation-matrix construction (angleDeg == GSLIB's
    // alpha = 90-ang1, already used by evaluate(dx,dy) above; ang2 ==
    // GSLIB dip; ang3 == GSLIB rotation about the tilted major axis),
    // divides each rotated axis by its own range
    // (rangeMajor/rangeMinor/rangeVert), and combines the three
    // axis-normalized distances in quadrature -- the direct 3D
    // generalization of evaluate(dx,dy) above, and reduces to it exactly
    // when ang2=0, ang3=0, rangeVert=rangeMajor (this overload's defaults).
    // Power structures fall back to the isotropic formula, for the same
    // reason evaluate(dx,dy) does.
    double evaluate(double dx, double dy, double dz) const;

private:
    double nugget_ = 0.0;
    std::vector<NestedStructure> structures_;
};

} // namespace vw
```

- [ ] **Step 4: Extend `variogram_model.cpp`**

Replace the full contents of `VarioWinReborn/src/core/vw_types/src/variogram_model.cpp` with:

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

double evaluateStructureAnisotropic(const NestedStructure& s, double dx, double dy) {
    if (s.type == ModelType::Power || s.rangeMinor <= 0.0) {
        // Power: no meaningful anisotropy (see header doc). rangeMinor<=0
        // guard: a degenerate/unset minor range falls back to isotropic
        // rather than dividing by zero.
        return evaluateStructure(s, std::sqrt(dx * dx + dy * dy));
    }

    const double angleRad = s.angleDeg * 3.14159265358979323846 / 180.0;
    const double cosA = std::cos(angleRad);
    const double sinA = std::sin(angleRad);
    // Rotate the lag vector into the structure's own (major, minor) axes.
    const double dMajor = dx * cosA + dy * sinA;
    const double dMinor = -dx * sinA + dy * cosA;

    const double ratio = dMajor / s.rangeMajor;
    const double ratioMinor = dMinor / s.rangeMinor;
    const double reducedH = s.rangeMajor * std::sqrt(ratio * ratio + ratioMinor * ratioMinor);

    return evaluateStructure(s, reducedH);
}

// 3D generalization of evaluateStructureAnisotropic above -- see this
// plan's Task 4 math-derivation preamble for the full reconstruction of
// GSLIB's setrot.f rotation matrix and an explicit flag that it needs
// independent verification against a primary source.
double evaluateStructureAnisotropic3D(const NestedStructure& s, double dx, double dy, double dz) {
    if (s.type == ModelType::Power || s.rangeMinor <= 0.0 || s.rangeVert <= 0.0) {
        return evaluateStructure(s, std::sqrt(dx * dx + dy * dy + dz * dz));
    }

    const double alpha = s.angleDeg * 3.14159265358979323846 / 180.0; // existing 2D convention
    const double beta = -s.ang2 * 3.14159265358979323846 / 180.0;     // GSLIB dip, negated
    const double theta = s.ang3 * 3.14159265358979323846 / 180.0;     // GSLIB rotation about major axis

    const double cosa = std::cos(alpha), sina = std::sin(alpha);
    const double cosb = std::cos(beta), sinb = std::sin(beta);
    const double cost = std::cos(theta), sint = std::sin(theta);

    // GSLIB setrot.f's 3x3 rotation matrix rows (major, minor, vertical
    // axes) -- R is orthonormal (hand-verified during this plan's writing,
    // see the math-derivation preamble); anisotropy (division by each
    // structure's own range) is applied separately below, matching this
    // file's existing 2D evaluateStructureAnisotropic pattern rather than
    // folding it into R the way GSLIB's own rotmat does.
    const double r11 = cosb * cosa;
    const double r12 = cosb * sina;
    const double r13 = -sinb;
    const double r21 = -cost * sina + sint * sinb * cosa;
    const double r22 = cost * cosa + sint * sinb * sina;
    const double r23 = sint * cosb;
    const double r31 = sint * sina + cost * sinb * cosa;
    const double r32 = -sint * cosa + cost * sinb * sina;
    const double r33 = cost * cosb;

    const double dMajor = r11 * dx + r12 * dy + r13 * dz;
    const double dMinor = r21 * dx + r22 * dy + r23 * dz;
    const double dVert  = r31 * dx + r32 * dy + r33 * dz;

    const double ratioMajor = dMajor / s.rangeMajor;
    const double ratioMinor = dMinor / s.rangeMinor;
    const double ratioVert  = dVert / s.rangeVert;
    const double reducedH = s.rangeMajor *
        std::sqrt(ratioMajor * ratioMajor + ratioMinor * ratioMinor + ratioVert * ratioVert);

    return evaluateStructure(s, reducedH);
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

double VariogramModel::evaluate(double dx, double dy) const {
    if (dx == 0.0 && dy == 0.0) {
        return 0.0;
    }
    double total = nugget_;
    for (const auto& s : structures_) {
        total += evaluateStructureAnisotropic(s, dx, dy);
    }
    return total;
}

double VariogramModel::evaluate(double dx, double dy, double dz) const {
    if (dx == 0.0 && dy == 0.0 && dz == 0.0) {
        return 0.0;
    }
    double total = nugget_;
    for (const auto& s : structures_) {
        total += evaluateStructureAnisotropic3D(s, dx, dy, dz);
    }
    return total;
}

} // namespace vw
```

- [ ] **Step 5: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R VariogramModelTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_variogram_model && cd build-linux && ctest --output-on-failure -R VariogramModelTest"`
Expected on both: `100% tests passed`.

If `evaluate3DMatchesHandDerivedRotationExample` fails: re-derive the hand computation
independently (see the preamble's instruction above) before touching the implementation or
loosening the tolerance. If `evaluate3DMatchesIsotropicEvaluateWhenAllRangesEqual` fails: this is a
strong signal `R` is not orthonormal (a real implementation bug, likely a transcribed sign error
against this plan's `R11..R33` formulas above) — do not adjust the test.

Then the full suite on both platforms:
Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 29`.

- [ ] **Step 6: Commit**

```bash
git add VarioWinReborn/src/core/vw_types/include/vw/types/variogram_model.hpp VarioWinReborn/src/core/vw_types/src/variogram_model.cpp VarioWinReborn/tests/test_variogram_model.cpp
git commit -m "feat(types): NestedStructure 3D fields + GSLIB setrot.f 3D rotation (evaluate(dx,dy,dz))"
```

---

## Task 5: Fixed-Angle 3D Auto-Fit

**Files:**
- Modify: `VarioWinReborn/src/core/vw_model/include/vw/model/auto_fit.hpp`
- Modify: `VarioWinReborn/src/core/vw_model/src/auto_fit.cpp`
- Modify: `VarioWinReborn/tests/test_auto_fit.cpp`

**Interfaces:**
- Produces: `vw::model::FitStructureSpec3D`, `vw::model::AutoFitParams3D`,
  `vw::model::kMinDirectionsForFit3D`, `vw::model::autoFit3D(experimental, params)` (reuses the
  existing `vw::model::AutoFitResult` return type unchanged, and reuses the existing
  `vw::model::countUsableDirections` from Plan 15 unchanged — its logic is purely about
  `pairCount`/`meanDistance` filtering, dimension-agnostic, so no new "3D" variant of it is needed).
  Unlike Plan 15's `autoFitAnisotropic` (which FITS `angleDeg` via the `cos2θ/sin2θ` trick),
  `autoFit3D` fits **only** the range magnitudes (`sill`, `rangeMajor`, `rangeMinor`, `rangeVert`
  per structure, plus `nugget`) — `angleDeg`/`ang2`/`ang3` are **fixed inputs**, matching the design
  doc's "manual model building / auto-fit is fixed-angle by construction" decision. This is a pure
  core-library function; no GUI wiring is added in this plan (see the plan header's GUI scope-
  boundary note).
- Consumed by: nothing in this plan (deliberately core-only, see above) — a future GUI-wiring plan
  would call this the same way Plan 15's Task 2 called `autoFitAnisotropic`.

- [ ] **Step 1: Write the failing tests**

Add these `using` declarations to the top of `VarioWinReborn/tests/test_auto_fit.cpp`, alongside the
existing ones:

```cpp
using vw::model::AutoFitParams3D;
using vw::model::autoFit3D;
using vw::model::FitStructureSpec3D;
using vw::model::kMinDirectionsForFit3D;
```

Add this helper inside the existing anonymous namespace, right after `syntheticMultiDirectionFrom`
(added by the anisotropic-autofit plan):

```cpp
// 3D generalization of syntheticMultiDirectionFrom above: builds noiseless
// synthetic data across several (azimuth,dip) directions from a known 3D
// model, using the 3D-anisotropy-aware evaluate(dx,dy,dz) overload so a
// genuinely 3D-anisotropic trueModel produces direction-dependent curves.
ExperimentalVariogram syntheticMultiDirection3DFrom(
    const VariogramModel& model, const std::vector<std::pair<double, double>>& azimuthDipPairs,
    int numLags, double lagSpacing) {
    std::vector<DirectionalVariogram> directions;
    for (const auto& [azDeg, dipDeg] : azimuthDipPairs) {
        DirectionalVariogram dv;
        dv.directionDeg = azDeg;
        dv.dipDeg = dipDeg;
        const double azRad = azDeg * 3.14159265358979323846 / 180.0;
        const double dipRad = dipDeg * 3.14159265358979323846 / 180.0;
        const double ux = std::cos(dipRad) * std::cos(azRad);
        const double uy = std::cos(dipRad) * std::sin(azRad);
        const double uz = std::sin(dipRad);
        for (int i = 1; i <= numLags; ++i) {
            const double lag = i * lagSpacing;
            VariogramLagBin bin;
            bin.pairCount = 100;
            bin.meanDistance = lag;
            bin.variogramValue = model.evaluate(lag * ux, lag * uy, lag * uz);
            dv.lags.push_back(bin);
        }
        directions.push_back(dv);
    }
    return ExperimentalVariogram(directions);
}
```

Add these test methods inside `TestAutoFit`, right after the anisotropic-autofit plan's
`countUsableDirectionsRespectsPairCountAndMaxLag` test, before the closing `};`:

```cpp
    void recoversKnownRangeMagnitudesFromMultipleDirectionsWithFixedAngles() {
        VariogramModel trueModel;
        trueModel.setNugget(1.5);
        NestedStructure s{ModelType::Spherical, 10.0, 120.0, 40.0, 30.0};
        s.rangeVert = 70.0;
        s.ang2 = 20.0;
        s.ang3 = 10.0;
        trueModel.addStructure(s);

        // 4 directions spanning distinct (azimuth,dip) combinations -- one
        // horizontal-ish pair perpendicular to each other, one steeply
        // dipping, one intermediate -- needed to jointly separate all 3
        // range magnitudes.
        auto synthetic = syntheticMultiDirection3DFrom(
            trueModel, {{0.0, 0.0}, {90.0, 0.0}, {0.0, 60.0}, {45.0, 30.0}}, 10, 15.0);

        AutoFitParams3D params;
        params.initialNugget = 0.3; // deliberately wrong
        FitStructureSpec3D spec;
        spec.type = ModelType::Spherical;
        spec.initialSill = 4.0;         // deliberately wrong
        spec.initialRangeMajor = 60.0;  // deliberately wrong, deliberately isotropic seed
        spec.initialRangeMinor = 60.0;
        spec.initialRangeVert = 60.0;
        // Angles are FIXED at the true values -- this is a fixed-angle fit,
        // not a free-rotation one (see this task's Interfaces note).
        spec.fixedAngleDeg = 30.0;
        spec.fixedAng2 = 20.0;
        spec.fixedAng3 = 10.0;
        params.structures.push_back(spec);
        params.maxIterations = 400;

        auto result = autoFit3D(synthetic, params);

        QVERIFY(qAbs(result.model.nugget() - 1.5) < 0.05);
        QVERIFY(qAbs(result.model.structures()[0].sill - 10.0) < 0.05);
        QVERIFY(qAbs(result.model.structures()[0].rangeMajor - 120.0) < 2.0);
        QVERIFY(qAbs(result.model.structures()[0].rangeMinor - 40.0) < 2.0);
        QVERIFY(qAbs(result.model.structures()[0].rangeVert - 70.0) < 2.0);
        // Angles were FIXED, not fit -- must come back exactly unchanged.
        QCOMPARE(result.model.structures()[0].angleDeg, 30.0);
        QCOMPARE(result.model.structures()[0].ang2, 20.0);
        QCOMPARE(result.model.structures()[0].ang3, 10.0);
        QVERIFY(result.finalCost < 1e-4);
    }

    void recovers3DAndPowerStructuresTogether() {
        VariogramModel trueModel;
        trueModel.setNugget(0.5);
        NestedStructure s{ModelType::Spherical, 6.0, 90.0, 30.0, 60.0};
        s.rangeVert = 45.0;
        s.ang2 = 10.0;
        s.ang3 = 5.0;
        trueModel.addStructure(s);
        trueModel.addStructure(NestedStructure{ModelType::Power, 1.0, 0.8, 0.8, 0.0});

        auto synthetic = syntheticMultiDirection3DFrom(
            trueModel, {{0.0, 0.0}, {60.0, 0.0}, {0.0, 45.0}}, 8, 12.0);

        AutoFitParams3D params;
        params.initialNugget = 0.1;
        FitStructureSpec3D sphSpec;
        sphSpec.type = ModelType::Spherical;
        sphSpec.initialSill = 3.0;
        sphSpec.initialRangeMajor = 50.0;
        sphSpec.initialRangeMinor = 50.0;
        sphSpec.initialRangeVert = 50.0;
        sphSpec.fixedAngleDeg = 60.0;
        sphSpec.fixedAng2 = 10.0;
        sphSpec.fixedAng3 = 5.0;
        params.structures.push_back(sphSpec);

        FitStructureSpec3D powerSpec;
        powerSpec.type = ModelType::Power;
        powerSpec.initialSill = 0.5;
        powerSpec.initialRangeMajor = 0.9; // exponent seed
        powerSpec.initialRangeMinor = 0.0; // ignored for Power
        powerSpec.initialRangeVert = 0.0;  // ignored for Power
        powerSpec.fixedAngleDeg = 0.0;
        powerSpec.fixedAng2 = 0.0;
        powerSpec.fixedAng3 = 0.0;
        params.structures.push_back(powerSpec);
        params.maxIterations = 400;

        auto result = autoFit3D(synthetic, params);

        QVERIFY(qAbs(result.model.structures()[0].sill - 6.0) < 0.2);
        QVERIFY(qAbs(result.model.structures()[0].rangeMajor - 90.0) < 3.0);
        QVERIFY(qAbs(result.model.structures()[0].rangeMinor - 30.0) < 3.0);
        QVERIFY(qAbs(result.model.structures()[0].rangeVert - 45.0) < 3.0);
        QVERIFY(qAbs(result.model.structures()[1].sill - 1.0) < 0.1);
        QVERIFY(qAbs(result.model.structures()[1].rangeMajor - 0.8) < 0.05); // Power's exponent
        QCOMPARE(result.model.structures()[1].rangeMinor, result.model.structures()[1].rangeMajor);
        QCOMPARE(result.model.structures()[1].rangeVert, result.model.structures()[1].rangeMajor);
    }

    void throwsWhenFewerThanThreeUsableDirections3D() {
        VariogramModel trueModel;
        NestedStructure s{ModelType::Spherical, 5.0, 80.0, 40.0, 20.0};
        s.rangeVert = 60.0;
        trueModel.addStructure(s);
        auto synthetic =
            syntheticMultiDirection3DFrom(trueModel, {{0.0, 0.0}, {90.0, 0.0}, {0.0, 45.0}}, 10, 15.0);

        std::vector<DirectionalVariogram> directions(synthetic.directions().begin(),
                                                       synthetic.directions().end());
        for (auto& bin : directions[2].lags) bin.pairCount = 0; // 3rd direction unusable
        ExperimentalVariogram onlyTwoUsable(directions);

        AutoFitParams3D params;
        FitStructureSpec3D spec;
        spec.type = ModelType::Spherical;
        spec.initialSill = 5.0;
        spec.initialRangeMajor = 80.0;
        spec.initialRangeMinor = 80.0;
        spec.initialRangeVert = 80.0;
        params.structures.push_back(spec);
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, autoFit3D(onlyTwoUsable, params));
    }

    void throwsOnEmptyStructures3D() {
        ExperimentalVariogram empty;
        AutoFitParams3D params; // no structures added
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, autoFit3D(empty, params));
    }

    void throwsWhenAnyDirectionLacksDipDeg() {
        // Hand-build an ExperimentalVariogram bypassing computeExperimentalVariogram's
        // own validation (Task 3), to prove autoFit3D defends itself too.
        std::vector<DirectionalVariogram> directions;
        for (double az : {0.0, 90.0, 180.0}) {
            DirectionalVariogram dv;
            dv.directionDeg = az;
            if (az != 180.0) dv.dipDeg = 0.0; // the 180-degree direction is left 2D-only
            VariogramLagBin bin;
            bin.pairCount = 10;
            bin.meanDistance = 10.0;
            bin.variogramValue = 5.0;
            dv.lags.push_back(bin);
            directions.push_back(dv);
        }
        ExperimentalVariogram experimental(directions);

        AutoFitParams3D params;
        FitStructureSpec3D spec;
        spec.type = ModelType::Spherical;
        spec.initialSill = 5.0;
        spec.initialRangeMajor = 80.0;
        spec.initialRangeMinor = 80.0;
        spec.initialRangeVert = 80.0;
        params.structures.push_back(spec);
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, autoFit3D(experimental, params));
    }

    void throwsWhenTooFewUsableLagsForParameterCount3D() {
        VariogramModel trueModel;
        NestedStructure s{ModelType::Spherical, 5.0, 80.0, 40.0, 20.0};
        s.rangeVert = 60.0;
        trueModel.addStructure(s);
        // 1 lag per direction * 3 directions = 3 usable lags total, but a
        // single 3D Spherical structure needs 1 (nugget) + 4 (sill,
        // rangeMajor, rangeMinor, rangeVert) = 5 free parameters.
        auto synthetic = syntheticMultiDirection3DFrom(
            trueModel, {{0.0, 0.0}, {60.0, 0.0}, {120.0, 0.0}}, 1, 20.0);

        AutoFitParams3D params;
        FitStructureSpec3D spec;
        spec.type = ModelType::Spherical;
        spec.initialSill = 5.0;
        spec.initialRangeMajor = 80.0;
        spec.initialRangeMinor = 80.0;
        spec.initialRangeVert = 80.0;
        params.structures.push_back(spec);
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, autoFit3D(synthetic, params));
    }
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_auto_fit`
Expected: FAIL — `vw::model::autoFit3D`, `AutoFitParams3D`, `FitStructureSpec3D`,
`kMinDirectionsForFit3D` don't exist yet.

- [ ] **Step 3: Extend `auto_fit.hpp`**

In `VarioWinReborn/src/core/vw_model/include/vw/model/auto_fit.hpp`, add the following right after
the existing `autoFitAnisotropic` declaration and its doc comment, before the closing
`} // namespace vw::model`:

```cpp
struct FitStructureSpec3D {
    vw::ModelType type;
    double initialSill;
    double initialRangeMajor;
    double initialRangeMinor; // ignored (physically meaningless) for ModelType::Power
    double initialRangeVert;  // ignored (physically meaningless) for ModelType::Power
    // Held FIXED (not fit) at these values for this structure -- this is a
    // fixed-angle 3D auto-fit. Manual model building is fixed-angle by
    // construction (a user building a 3D model by hand always sets
    // angleDeg/ang2/ang3 directly, exactly as 2D manual fitting already
    // requires setting angleDeg directly today), and there is no
    // free-rotation 3D auto-fit concept in this plan (no clean
    // unconstrained-optimizer analogue to 2D's cos2theta/sin2theta trick
    // for three simultaneous rotation angles -- research-grade, explicitly
    // deferred). Ignored (physically meaningless) for ModelType::Power.
    double fixedAngleDeg;
    double fixedAng2;
    double fixedAng3;
};

struct AutoFitParams3D {
    double initialNugget = 0.0;
    std::vector<FitStructureSpec3D> structures;
    // Only experimental lags with meanDistance <= maxLag are used; <= 0
    // means no limit, same convention as AutoFitParams::maxLag.
    double maxLag = 0.0;
    int maxIterations = 200;
};

// Minimum number of distinct USABLE 3D directions ((azimuth,dip) pairs)
// required to jointly constrain a structure's 3 independent range
// magnitudes (rangeMajor, rangeMinor, rangeVert). Unlike
// kMinDirectionsForAnisotropicFit (which exists because a 2D anisotropy
// ellipse has 3 geometric degrees of freedom including a FITTED angle),
// autoFit3D's angles are FIXED inputs, not fit parameters -- the unknowns
// here are literally the 3 range magnitudes, and a single direction can at
// best constrain one combined reduced-range value per lag, so 3 directions
// spanning genuinely different (azimuth,dip) combinations are still
// required to separate them. Numerically equal to
// kMinDirectionsForAnisotropicFit but declared as its own constant since
// the underlying reasons are different and could diverge in a future
// revision (e.g. a hypothetical free-rotation 3D fit).
inline constexpr int kMinDirectionsForFit3D = 3;

// Fits nugget + each structure's (sill, rangeMajor, rangeMinor, rangeVert)
// via Levenberg-Marquardt, jointly against EVERY usable direction in
// `experimental` simultaneously -- the multi-direction pattern from
// autoFitAnisotropic, extended to 3 range magnitudes instead of 2 (and with
// angleDeg/ang2/ang3 held FIXED at each structure's
// fixedAngleDeg/fixedAng2/fixedAng3, never fit -- see FitStructureSpec3D's
// doc comment). Each residual uses VariogramModel::evaluate(dx,dy,dz),
// with (dx,dy,dz) derived from each lag's own direction's
// (directionDeg,dipDeg) and meanDistance, weighted by pairCount, exactly
// mirroring autoFitAnisotropic's residual construction. ModelType::Power
// structures are fit exactly as autoFitUnivariate/autoFitAnisotropic fit
// them (sill + bounded exponent only, no rangeMinor/rangeVert parameters),
// matching evaluate(dx,dy,dz)'s own Power fallback to isotropic.
//
// countUsableDirections (declared above, from autoFitAnisotropic) is reused
// unchanged here -- its "at least one usable lag bin" logic is purely about
// pairCount/meanDistance filtering, dimension-agnostic, so no separate "3D"
// variant is needed.
//
// Throws std::invalid_argument if params.structures is empty; if any
// direction in `experimental` does not have dipDeg set (every direction
// used by a 3D fit must itself be 3D -- checked directly by this function,
// not merely inherited from computeExperimentalVariogram's own validation,
// since a caller could hand-construct an ExperimentalVariogram bypassing
// that); if fewer than kMinDirectionsForFit3D usable directions exist; or
// if fewer usable lags (summed across all directions) exist than free
// parameters (1 + sum of 2-per-Power-structure or 4-per-other-structure).
AutoFitResult autoFit3D(const vw::ExperimentalVariogram& experimental,
                         const AutoFitParams3D& params);
```

- [ ] **Step 4: Extend `auto_fit.cpp`**

Add `#include <string>` if not already present (it already is, from the anisotropic-autofit plan).
Inside the existing anonymous namespace, right after the existing `computeJacobianAniso` function
and before the closing `} // namespace`, add:

```cpp
struct FitLag3D {
    double dx;
    double dy;
    double dz;
    double value;
    double weight;
};

std::size_t numParamsFor3D(const std::vector<vw::model::FitStructureSpec3D>& specs) {
    std::size_t n = 1; // nugget
    for (const auto& spec : specs) {
        n += (spec.type == vw::ModelType::Power) ? 2 : 4;
    }
    return n;
}

// theta -> 3D VariogramModel. Layout per structure: Power gets
// [sill_raw, exponent_raw] (2 slots, same square/logistic reparameterization
// as buildModel/buildModelAniso above). Every other type gets
// [sill_raw, rangeMajor_raw, rangeMinor_raw, rangeVert_raw] (4 slots) --
// NO angle slots, since angleDeg/ang2/ang3 are FIXED inputs taken directly
// from each spec (fixedAngleDeg/fixedAng2/fixedAng3), not fit.
vw::VariogramModel buildModel3D(const std::vector<double>& theta,
                                 const std::vector<vw::model::FitStructureSpec3D>& specs) {
    vw::VariogramModel model;
    model.setNugget(theta[0] * theta[0]);

    std::size_t idx = 1;
    for (const auto& spec : specs) {
        vw::NestedStructure structure;
        structure.type = spec.type;
        structure.angleDeg = spec.fixedAngleDeg;
        structure.ang2 = spec.fixedAng2;
        structure.ang3 = spec.fixedAng3;
        if (spec.type == vw::ModelType::Power) {
            structure.sill = theta[idx] * theta[idx];
            const double exponent = 2.0 / (1.0 + std::exp(-theta[idx + 1]));
            structure.rangeMajor = exponent;
            structure.rangeMinor = exponent;
            structure.rangeVert = exponent;
            idx += 2;
        } else {
            structure.sill = theta[idx] * theta[idx];
            structure.rangeMajor = theta[idx + 1] * theta[idx + 1];
            structure.rangeMinor = theta[idx + 2] * theta[idx + 2];
            structure.rangeVert = theta[idx + 3] * theta[idx + 3];
            idx += 4;
        }
        model.addStructure(structure);
    }
    return model;
}

std::vector<double> computeResiduals3D(const std::vector<double>& theta,
                                        const std::vector<vw::model::FitStructureSpec3D>& specs,
                                        const std::vector<FitLag3D>& lags) {
    const auto model = buildModel3D(theta, specs);
    std::vector<double> residuals(lags.size());
    for (std::size_t i = 0; i < lags.size(); ++i) {
        const double modelValue = model.evaluate(lags[i].dx, lags[i].dy, lags[i].dz);
        residuals[i] = std::sqrt(lags[i].weight) * (modelValue - lags[i].value);
    }
    return residuals;
}

std::vector<std::vector<double>> computeJacobian3D(
    const std::vector<double>& theta, const std::vector<vw::model::FitStructureSpec3D>& specs,
    const std::vector<FitLag3D>& lags) {
    const std::size_t m = lags.size();
    const std::size_t n = theta.size();
    std::vector<std::vector<double>> J(m, std::vector<double>(n, 0.0));

    for (std::size_t j = 0; j < n; ++j) {
        const double h = std::max(1e-6, 1e-6 * std::abs(theta[j]));
        std::vector<double> thetaPlus = theta;
        std::vector<double> thetaMinus = theta;
        thetaPlus[j] += h;
        thetaMinus[j] -= h;

        const auto rPlus = computeResiduals3D(thetaPlus, specs, lags);
        const auto rMinus = computeResiduals3D(thetaMinus, specs, lags);

        for (std::size_t i = 0; i < m; ++i) {
            J[i][j] = (rPlus[i] - rMinus[i]) / (2.0 * h);
        }
    }
    return J;
}
```

Then, right after `autoFitAnisotropic`'s closing `}` (still inside `namespace vw::model`, before
the final `} // namespace vw::model`), add:

```cpp
AutoFitResult autoFit3D(const vw::ExperimentalVariogram& experimental,
                         const AutoFitParams3D& params) {
    if (params.structures.empty()) {
        throw std::invalid_argument("autoFit3D: at least one structure is required");
    }

    for (const auto& direction : experimental.directions()) {
        if (!direction.dipDeg.has_value()) {
            throw std::invalid_argument(
                "autoFit3D: every direction in experimental must have dipDeg set (found a "
                "2D-only direction) -- a fixed-angle 3D fit requires genuinely 3D experimental "
                "data");
        }
    }

    const int usableDirections = countUsableDirections(experimental, params.maxLag);
    if (usableDirections < kMinDirectionsForFit3D) {
        throw std::invalid_argument(
            "autoFit3D: at least " + std::to_string(kMinDirectionsForFit3D) +
            " directions with usable lags are required to jointly constrain 3 independent "
            "range magnitudes (found " + std::to_string(usableDirections) + ")");
    }

    std::vector<FitLag3D> lags;
    for (const auto& direction : experimental.directions()) {
        const double dirRad = direction.directionDeg * 3.14159265358979323846 / 180.0;
        const double dipRad = direction.dipDeg.value() * 3.14159265358979323846 / 180.0;
        const double ux = std::cos(dipRad) * std::cos(dirRad);
        const double uy = std::cos(dipRad) * std::sin(dirRad);
        const double uz = std::sin(dipRad);
        for (const auto& bin : direction.lags) {
            if (bin.pairCount == 0) continue;
            if (params.maxLag > 0.0 && bin.meanDistance > params.maxLag) continue;
            lags.push_back({bin.meanDistance * ux, bin.meanDistance * uy, bin.meanDistance * uz,
                             bin.variogramValue, static_cast<double>(bin.pairCount)});
        }
    }

    const std::size_t numParams = numParamsFor3D(params.structures);
    if (lags.size() < numParams) {
        throw std::invalid_argument(
            "autoFit3D: not enough usable experimental lags (across all directions) for the "
            "requested number of parameters");
    }

    std::vector<double> theta(numParams);
    theta[0] = std::sqrt(std::max(1e-6, params.initialNugget));
    std::size_t idx = 1;
    for (const auto& spec : params.structures) {
        theta[idx] = std::sqrt(std::max(1e-6, spec.initialSill));
        if (spec.type == vw::ModelType::Power) {
            const double e0 = std::clamp(spec.initialRangeMajor, 0.01, 1.99);
            theta[idx + 1] = std::log(e0 / (2.0 - e0));
            idx += 2;
        } else {
            theta[idx + 1] = std::sqrt(std::max(1e-6, spec.initialRangeMajor));
            theta[idx + 2] = std::sqrt(std::max(1e-6, spec.initialRangeMinor));
            theta[idx + 3] = std::sqrt(std::max(1e-6, spec.initialRangeVert));
            idx += 4;
        }
    }

    auto residuals = computeResiduals3D(theta, params.structures, lags);
    double cost = costFromResiduals(residuals);

    double lambda = 1e-3;
    const double nu = 2.0;
    bool converged = false;
    bool stalled = false;
    double initialGradientNorm = 0.0;
    double finalGradientNorm = 0.0;
    int iter = 0;

    for (; iter < params.maxIterations; ++iter) {
        auto J = computeJacobian3D(theta, params.structures, lags);

        const std::size_t n = numParams;
        std::vector<std::vector<double>> JtJ(n, std::vector<double>(n, 0.0));
        std::vector<double> Jtr(n, 0.0);
        for (std::size_t i = 0; i < lags.size(); ++i) {
            for (std::size_t a = 0; a < n; ++a) {
                Jtr[a] += J[i][a] * residuals[i];
                for (std::size_t b = 0; b < n; ++b) {
                    JtJ[a][b] += J[i][a] * J[i][b];
                }
            }
        }

        const double gradientNorm = gradientL2Norm(Jtr);
        if (iter == 0) {
            initialGradientNorm = gradientNorm;
        }
        finalGradientNorm = gradientNorm;

        bool stepAccepted = false;
        for (int attempt = 0; attempt < 30 && !stepAccepted; ++attempt) {
            std::vector<std::vector<double>> A = JtJ;
            for (std::size_t d = 0; d < n; ++d) {
                A[d][d] += lambda * std::max(JtJ[d][d], 1e-12);
            }
            std::vector<double> negJtr(n);
            for (std::size_t a = 0; a < n; ++a) negJtr[a] = -Jtr[a];

            std::vector<double> delta;
            try {
                delta = solveLinearSystem(A, negJtr);
            } catch (const std::runtime_error&) {
                lambda *= nu;
                continue;
            }

            std::vector<double> newTheta(n);
            for (std::size_t a = 0; a < n; ++a) newTheta[a] = theta[a] + delta[a];

            auto newResiduals = computeResiduals3D(newTheta, params.structures, lags);
            const double newCost = costFromResiduals(newResiduals);

            if (newCost < cost) {
                theta = newTheta;
                residuals = newResiduals;
                const double improvement = cost - newCost;
                cost = newCost;
                lambda = std::max(lambda / nu, 1e-12);
                stepAccepted = true;
                if (improvement < 1e-12 * (cost + 1e-12)) {
                    const bool gradientVanished =
                        gradientNorm < kGradientRelativeTolerance * initialGradientNorm +
                                           kGradientAbsoluteFloor;
                    if (gradientVanished) {
                        converged = true;
                    } else {
                        stalled = true;
                    }
                }
            } else {
                lambda *= nu;
            }
        }

        if (!stepAccepted || converged || stalled) {
            break;
        }
    }

    AutoFitResult result;
    result.model = buildModel3D(theta, params.structures);
    result.finalCost = cost;
    result.finalGradientNorm = finalGradientNorm;
    result.iterations = iter;
    result.converged = converged;
    result.stalled = stalled;
    return result;
}
```

(No CMake changes needed — `auto_fit.cpp` is already part of `vw_model`'s existing source list.)

- [ ] **Step 5: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R AutoFitTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_auto_fit && cd build-linux && ctest --output-on-failure -R AutoFitTest"`
Expected on both: `100% tests passed`.

If `recoversKnownRangeMagnitudesFromMultipleDirectionsWithFixedAngles` or
`recovers3DAndPowerStructuresTogether` fail to converge within the stated tolerances from the
initial guesses given, investigate via a real trace/grid-search (not guessing) before adjusting
either the initial guess or the tolerance — follow the exact precedent set by Plans 8/10/15's
convergence investigations (documented in `.superpowers/sdd/progress.md` and
`.superpowers/sdd/task-3-bugfix-report.md`), and document what was found and why the adjustment is
correct, re-verified against the actually-compiled test.

Then the full suite on both platforms:
Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 29`.

- [ ] **Step 6: Commit**

```bash
git add VarioWinReborn/src/core/vw_model/include/vw/model/auto_fit.hpp VarioWinReborn/src/core/vw_model/src/auto_fit.cpp VarioWinReborn/tests/test_auto_fit.cpp
git commit -m "feat(model): add autoFit3D (fixed-angle multi-direction LM fit for 3D range magnitudes)"
```

---

## Task 6: 3D Cell Declustering

**Files:**
- Modify: `VarioWinReborn/src/core/vw_geometry/include/vw/geometry/cell_declustering.hpp`
- Modify: `VarioWinReborn/src/core/vw_geometry/src/cell_declustering.cpp`
- Modify: `VarioWinReborn/tests/test_cell_declustering.cpp`

**Interfaces:**
- Produces: `vw::geometry::cellWeightsForSize3D(points, cellSizeX, cellSizeY, cellSizeZ,
  numOffsets)` (new public function, mirroring `cellWeightsForSize`'s existing signature/contract
  with a Z axis added), `CellDeclusterParams::anisotropyZ` (defaults to `1.0`, mirroring the
  existing `anisotropyY`; only consulted when the input dataset is 3D). `declusterCell`'s existing
  body gains exactly one conditional branch (dispatch to `cellWeightsForSize3D` when
  `dataset.is3D()`, otherwise the pre-existing call to `cellWeightsForSize` unchanged) — the
  surrounding candidate-cell-size search loop and weight-normalization logic (dimension-agnostic)
  is untouched. `cellWeightsForSize` itself (the existing, directly-unit-tested 2D function) is
  **not modified at all** — the 2D path's behavior is therefore guaranteed byte-for-byte unchanged
  by construction, not merely by inspection.
- **Deviation from a literal reading of the design doc's "packed (icx,icy,icz) key" phrasing**: the
  existing 2D `cellWeightsForSize` packs `(icx,icy)` into one 64-bit `long long` (32 bits per axis).
  A naive 3-way extension of that same scheme would need ~21 bits per axis to fit in 64 bits, an
  unverified new bit-packing scheme with real overflow risk the 2D version doesn't have to worry
  about. This task instead uses `std::tuple<long long,long long,long long>` as the
  `std::map` key — same per-cell-size weighting *algorithm* as the 2D version (declus.f's inner
  loop, one more axis), just a safer, more idiomatic C++ key type instead of inventing an unverified
  bit-packing scheme. Flagged here and in Self-Review Notes as a deliberate, justified deviation.

- [ ] **Step 1: Write the failing tests**

Add these test methods to `VarioWinReborn/tests/test_cell_declustering.cpp`, inside
`TestCellDeclustering`, right after the existing `cellWeightsForSizeMatchesHandTracedTwoOffsetExample`
test, before the closing `};`. Also add `using vw::geometry::cellWeightsForSize3D;` to the existing
`using` block at the top of the file.

```cpp
    // Hand-traced 3D example, numOffsets=1 for simplicity. Points A(0,0,0),
    // B(0,1,0) share an XY cell under cellSize=3 (same as the flagship 2D
    // test above); C(0,0,10) shares that SAME XY position with A but has
    // z=10, which cellSizeZ=3 must split into a DIFFERENT cell from A/B
    // (icz differs: floor(10/3)=3 vs floor(0/3)=0) -- proving the Z axis
    // genuinely participates rather than being silently ignored.
    //
    // xo1=xmin-0.01=-0.01, yo1=ymin-0.01=-0.01, zo1=zmin-0.01=-0.01.
    // icx for all three points: x=0 -> floor((0+0.01)/3)=0.
    // icy: A,B -> floor((0+0.01)/3)=0, floor((1+0.01)/3)=0. C -> y=0 -> 0.
    // icz: A,B -> z=0 -> floor((0+0.01)/3)=0. C -> z=10 -> floor((10+0.01)/3)=3.
    // -> A,B share cell (0,0,0) (count 2); C alone in cell (0,0,3) (count 1).
    // sumInvCount = 1/2+1/2+1 = 2, normalizer = 1/2.
    // wt(A)=wt(B) = (1/2)*(1/2) = 1/4. wt(C) = (1/1)*(1/2) = 1/2.
    void cellWeightsForSize3DMatchesHandTracedExample() {
        std::vector<vw::DataPoint> points = {
            {0.0, 0.0, {1.0}, 1.0, 0.0},
            {0.0, 1.0, {1.0}, 1.0, 0.0},
            {0.0, 0.0, {1.0}, 1.0, 10.0},
        };

        auto weights = cellWeightsForSize3D(points, 3.0, 3.0, 3.0, 1);

        QCOMPARE(weights.size(), std::size_t(3));
        QVERIFY(qAbs(weights[0] - 0.25) < 1e-9);
        QVERIFY(qAbs(weights[1] - 0.25) < 1e-9);
        QVERIFY(qAbs(weights[2] - 0.5) < 1e-9);
    }

    void declusterCellHandles3DDatasetAndNormalizesToSumN() {
        Dataset ds({"v"}, {
            {0.0, 0.0, {10.0}, 1.0, 0.0},
            {0.0, 1.0, {20.0}, 1.0, 0.0},
            {0.0, 0.0, {30.0}, 1.0, 10.0},
        });
        QVERIFY(ds.is3D());

        CellDeclusterParams params;
        params.numCellSizes = 1;
        params.minCellSize = 3.0;
        params.maxCellSize = 3.0;
        params.numOffsets = 1;
        params.anisotropyY = 1.0;
        params.anisotropyZ = 1.0;
        params.minimize = true;

        auto result = declusterCell(ds, 0, params);

        QCOMPARE(result.weights.size(), std::size_t(3));
        double sum = 0.0;
        for (double w : result.weights) sum += w;
        QVERIFY(qAbs(sum - 3.0) < 1e-9);
        // Un-normalized 0.25,0.25,0.5 (sum=1.0) rescaled by facto=3/1=3:
        QVERIFY(qAbs(result.weights[0] - 0.75) < 1e-9);
        QVERIFY(qAbs(result.weights[1] - 0.75) < 1e-9);
        QVERIFY(qAbs(result.weights[2] - 1.5) < 1e-9);
    }

    void declusterCellStill2DPathUnchangedForA2DDataset() {
        // Regression guard: a 2D dataset run through the SAME declusterCell
        // entry point must still dispatch to the untouched
        // cellWeightsForSize (not cellWeightsForSize3D) and reproduce this
        // codebase's original flagship 2D result exactly.
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {0.0, 1.0, {1.0}, 1.0},
            {5.0, 5.0, {1.0}, 1.0},
            {5.0, 6.0, {1.0}, 1.0},
        });
        QVERIFY(!ds.is3D());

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
        QVERIFY(qAbs(result.weights[0] - (2.0 / 3.0)) < 1e-9);
        QVERIFY(qAbs(result.weights[2] - (4.0 / 3.0)) < 1e-9);
    }
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_cell_declustering`
Expected: `cellWeightsForSize3DMatchesHandTracedExample` and
`declusterCellHandles3DDatasetAndNormalizesToSumN` FAIL to compile (`cellWeightsForSize3D` doesn't
exist, `CellDeclusterParams::anisotropyZ` doesn't exist, `DataPoint`'s 5th positional `z` argument
requires Task 1). `declusterCellStill2DPathUnchangedForA2DDataset` should already PASS once the file
compiles (it exercises only the pre-existing 2D path) — include it anyway as an explicit, named
regression guard rather than relying on the pre-existing `declusterCellNormalizesWeightsToSumN`
test alone to prove the 2D path stayed untouched.

- [ ] **Step 3: Extend `cell_declustering.hpp`**

Replace the full contents of
`VarioWinReborn/src/core/vw_geometry/include/vw/geometry/cell_declustering.hpp` with:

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

// 3D generalization of cellWeightsForSize above -- identical per-cell-size
// weighting logic (declus.f's algorithm), extended with a Z axis (zmin/zmax,
// cellSizeZ, and a 3-way (icx,icy,icz) cell key). Every point in `points`
// MUST have z set -- only called by declusterCell below when
// dataset.is3D() is true, which guarantees this.
std::vector<double> cellWeightsForSize3D(const std::vector<DataPoint>& points,
                                          double cellSizeX, double cellSizeY, double cellSizeZ,
                                          int numOffsets);

struct CellDeclusterParams {
    int numCellSizes = 10;   // GSLIB's "ncell": grid has numCellSizes+1 candidate sizes
    double minCellSize = 1.0;
    double maxCellSize = 10.0;
    int numOffsets = 4;
    double anisotropyY = 1.0; // ycs = anisotropyY * cellSizeX
    bool minimize = true;     // true: pick cell size minimizing declustered mean
    // zcs = anisotropyZ * cellSizeX, mirroring anisotropyY above. Only
    // consulted when declusterCell's input dataset is 3D (Dataset::is3D());
    // ignored for a 2D dataset.
    double anisotropyZ = 1.0;
};

struct CellDeclusterResult {
    std::vector<double> weights;    // final weights, rescaled to sum to N
    double bestCellSize = 0.0;
    double declusteredMean = 0.0;
    std::vector<std::pair<double, double>> curve; // (cellSize, declusteredMean) per candidate
};

// Dispatches to cellWeightsForSize3D (3D) or cellWeightsForSize (2D,
// UNCHANGED) based on dataset.is3D() -- see cell_declustering.cpp for the
// single dispatch point.
CellDeclusterResult declusterCell(const Dataset& dataset, int variableIndex,
                                   const CellDeclusterParams& params);

} // namespace vw::geometry
```

- [ ] **Step 4: Extend `cell_declustering.cpp`**

Replace the full contents of `VarioWinReborn/src/core/vw_geometry/src/cell_declustering.cpp` with:

```cpp
// VarioWinReborn/src/core/vw_geometry/src/cell_declustering.cpp
#include "vw/geometry/cell_declustering.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <tuple>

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

std::vector<double> cellWeightsForSize3D(const std::vector<DataPoint>& points,
                                          double cellSizeX, double cellSizeY, double cellSizeZ,
                                          int numOffsets) {
    const std::size_t n = points.size();
    std::vector<double> weights(n, 0.0);
    if (n == 0 || cellSizeX <= 0.0 || cellSizeY <= 0.0 || cellSizeZ <= 0.0 || numOffsets <= 0) {
        return weights;
    }

    double xmin = std::numeric_limits<double>::max();
    double ymin = std::numeric_limits<double>::max();
    double zmin = std::numeric_limits<double>::max();
    double xmax = std::numeric_limits<double>::lowest();
    double ymax = std::numeric_limits<double>::lowest();
    double zmax = std::numeric_limits<double>::lowest();
    for (const auto& p : points) {
        xmin = std::min(xmin, p.x);
        ymin = std::min(ymin, p.y);
        zmin = std::min(zmin, p.z.value());
        xmax = std::max(xmax, p.x);
        ymax = std::max(ymax, p.y);
        zmax = std::max(zmax, p.z.value());
    }

    const double xo1 = xmin - 0.01;
    const double yo1 = ymin - 0.01;
    const double zo1 = zmin - 0.01;
    const double xfac = std::min(cellSizeX / numOffsets,
                                  0.5 * std::max(xmax - xmin, 1e-9));
    const double yfac = std::min(cellSizeY / numOffsets,
                                  0.5 * std::max(ymax - ymin, 1e-9));
    const double zfac = std::min(cellSizeZ / numOffsets,
                                  0.5 * std::max(zmax - zmin, 1e-9));

    for (int kp = 1; kp <= numOffsets; ++kp) {
        const double xo = xo1 - (kp - 1) * xfac;
        const double yo = yo1 - (kp - 1) * yfac;
        const double zo = zo1 - (kp - 1) * zfac;

        std::vector<std::tuple<long long, long long, long long>> cellOf(n);
        std::map<std::tuple<long long, long long, long long>, int> countInCell;
        for (std::size_t i = 0; i < n; ++i) {
            const long long icx = static_cast<long long>((points[i].x - xo) / cellSizeX);
            const long long icy = static_cast<long long>((points[i].y - yo) / cellSizeY);
            const long long icz = static_cast<long long>((points[i].z.value() - zo) / cellSizeZ);
            const auto key = std::make_tuple(icx, icy, icz);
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
        const double cellSizeZ = params.anisotropyZ * cellSizeX;
        if (cellSizeX <= 0.0) {
            continue;
        }

        // Only dispatch point: everything else in this loop is
        // dimension-agnostic. cellWeightsForSize (the 2D function) is
        // called with EXACTLY the same arguments as before this task, so
        // the 2D path's output is unchanged by construction.
        auto weights = dataset.is3D()
            ? cellWeightsForSize3D(points, cellSizeX, cellSizeY, cellSizeZ, params.numOffsets)
            : cellWeightsForSize(points, cellSizeX, cellSizeY, params.numOffsets);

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

    if (bestWeights.empty()) {
        return result;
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

- [ ] **Step 5: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R CellDeclusteringTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_cell_declustering && cd build-linux && ctest --output-on-failure -R CellDeclusteringTest"`
Expected on both: `100% tests passed`. In particular, confirm the pre-existing
`cellWeightsForSizeMatchesHandTracedExample`, `declusterCellNormalizesWeightsToSumN`,
`declusterCellPicksMinimizingCellSize`, `declusterCellHandlesDegenerateCellSizesWithoutCrashing`,
and `cellWeightsForSizeMatchesHandTracedTwoOffsetExample` tests still pass with their ORIGINAL
expected values (none of them touch a 3D dataset, so all still exercise the untouched
`cellWeightsForSize` 2D function).

Then the full suite on both platforms:
Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 29`.

- [ ] **Step 6: Commit**

```bash
git add VarioWinReborn/src/core/vw_geometry/include/vw/geometry/cell_declustering.hpp VarioWinReborn/src/core/vw_geometry/src/cell_declustering.cpp VarioWinReborn/tests/test_cell_declustering.cpp
git commit -m "feat(geometry): 3D cell declustering (cellWeightsForSize3D, CellDeclusterParams::anisotropyZ)"
```

---

## Task 7: GSLIB Export — Populate Real 3D Fields

**Files:**
- Modify: `VarioWinReborn/src/io/gslib/src/variogram_export.cpp`
- Modify: `VarioWinReborn/tests/test_gslib_export.cpp`

**Interfaces:**
- Modifies: `formatVariogramModel` now sources `ang2`, `ang3`, and `a_vert` directly from
  `NestedStructure::ang2`, `NestedStructure::ang3`, and `NestedStructure::rangeVert` instead of the
  previous hardcoded literals (`0.0`, `0.0`, and `s.rangeMajor` respectively). Since those three
  fields default to exactly the values that were previously hardcoded (Task 4), this produces
  **byte-for-byte identical output text** for any structure built the pre-3D way — confirmed by the
  existing tests continuing to pass unchanged (Step 5) rather than merely asserted.

- [ ] **Step 1: Write the failing tests**

Add these test methods to `VarioWinReborn/tests/test_gslib_export.cpp`, inside `TestGslibExport`,
right after the existing `multipleStructuresEachGetOwnLinePair` test, before the closing `};`:

```cpp
    void populatesRealAng2Ang3AndAVertFrom3DFields() {
        VariogramModel m;
        NestedStructure s{ModelType::Spherical, 1.0, 100.0, 50.0, 0.0};
        s.rangeVert = 25.0;
        s.ang2 = 15.0;
        s.ang3 = 45.0;
        m.addStructure(s);

        auto text = QString::fromStdString(formatVariogramModel(m));
        // Math 0deg (East) -> GSLIB ang1 = 90-0 = 90.
        QVERIFY(text.contains("90.0   15.0   45.0")); // ang1, ang2, ang3
        QVERIFY(text.contains("100.0  50.0  25.0"));  // a_hmax, a_hmin, a_vert
    }

    void defaultConstructedStructureStillExportsIsotropicVerticalAndZeroAngles() {
        // Regression guard: a 3D-oblivious caller's structure (built the
        // old, pre-3D way) must still export EXACTLY as before -- ang2=0.0,
        // ang3=0.0, a_vert=a_hmax -- now sourced from the real fields
        // (which default to exactly those values) rather than hardcoded
        // literals.
        VariogramModel m;
        m.addStructure(NestedStructure{ModelType::Spherical, 1.0, 5.0, 5.0, 30.0});
        auto text = QString::fromStdString(formatVariogramModel(m));
        QVERIFY(text.contains("60.0   0.0   0.0"));
        QVERIFY(text.contains("5.0  5.0  5.0"));
    }
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_gslib_export`
Expected: `populatesRealAng2Ang3AndAVertFrom3DFields` FAILS (currently exports hardcoded
`ang2=0.0, ang3=0.0, a_vert=100.0` — the `ang2=15.0/ang3=45.0/a_vert=25.0` this test expects are not
yet emitted). `defaultConstructedStructureStillExportsIsotropicVerticalAndZeroAngles` PASSES
already (current hardcoded behavior happens to match) — included anyway as an explicit named
regression guard for Step 4's change.

- [ ] **Step 3: (n/a — no header changes needed; `variogram_export.hpp` is untouched)**

- [ ] **Step 4: Extend `variogram_export.cpp`**

In `VarioWinReborn/src/io/gslib/src/variogram_export.cpp`, replace the structure-formatting loop
inside `formatVariogramModel`:

```cpp
    for (const auto& s : model.structures()) {
        const double ang1 = toGslibAzimuth(s.angleDeg);
        out << gslibModelCode(s.type) << "    " << formatNumber(s.sill) << "  "
            << formatNumber(ang1) << "   0.0   0.0             \\it,cc,ang1,ang2,ang3\n";
        out << "         " << formatNumber(s.rangeMajor) << "  "
            << formatNumber(s.rangeMinor) << "  " << formatNumber(s.rangeMajor)
            << "        \\a_hmax, a_hmin, a_vert\n";
    }
```

with:

```cpp
    for (const auto& s : model.structures()) {
        const double ang1 = toGslibAzimuth(s.angleDeg);
        out << gslibModelCode(s.type) << "    " << formatNumber(s.sill) << "  "
            << formatNumber(ang1) << "   " << formatNumber(s.ang2) << "   "
            << formatNumber(s.ang3) << "             \\it,cc,ang1,ang2,ang3\n";
        out << "         " << formatNumber(s.rangeMajor) << "  "
            << formatNumber(s.rangeMinor) << "  " << formatNumber(s.rangeVert)
            << "        \\a_hmax, a_hmin, a_vert\n";
    }
```

(No other change to the file — `toGslibAzimuth`/`formatNumber` are unchanged, and no new includes
are needed.)

- [ ] **Step 5: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R GslibExportTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_gslib_export && cd build-linux && ctest --output-on-failure -R GslibExportTest"`
Expected on both: `100% tests passed`. In particular, confirm every pre-existing
`GslibExportTest` case (`formatsSingleSphericalStructure`, `directionZeroEastConvertsToGslibAzimuth90`,
`directionThirtyConvertsToGslibAzimuthSixty`, `powerModelUsesCode4`,
`multipleStructuresEachGetOwnLinePair`) still passes with its ORIGINAL expected substring
assertions unchanged — every one of them builds structures the pre-3D way, so `ang2`/`ang3`/
`rangeVert` all take their Task-4 defaults (`0.0`/`0.0`/`rangeMajor`), which the new code reads
instead of the old hardcoded literals but produces textually identical output.

Then the full suite on both platforms:
Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 29`.

- [ ] **Step 6: Commit**

```bash
git add VarioWinReborn/src/io/gslib/src/variogram_export.cpp VarioWinReborn/tests/test_gslib_export.cpp
git commit -m "feat(gslib): export real ang2/ang3/a_vert from NestedStructure's 3D fields"
```

---

## Self-Review Notes

**Spec coverage — every design-doc requirement mapped to a task:**
- Data Model (`DataPoint::z`, `Dataset::is3D()`, mixed-dimensionality rejection) → Task 1.
- GeoEAS reader Z-column GUI wiring (existing column-picker pattern, GDAL field-picker precedent,
  default-unchanged 2D behavior) → Task 2.
- Direction Representation (`DirectionalParams::dipDeg`, 2D/3D direction validation) → Task 3.
- Experimental Variogram Computation (3D unit vector, `sqrt(dx²+dy²+dz²)` lag, new code path
  alongside — not a modification of — the 2D one; `computeVariogramSurface` explicitly NOT touched)
  → Task 3.
- Model & Anisotropy (`NestedStructure` 3D fields with 2D-reducing defaults,
  `evaluateStructureAnisotropic` 3D overload via GSLIB `setrot.f` generalization, reuse of the
  dimension-agnostic `evaluateStructure(s,h)` helper, "manual model building is fixed-angle by
  construction") → Task 4.
- Auto-fit (fixed-angle 3D, three range magnitudes via square-reparameterization, angles held
  fixed, 3+ directions required) → Task 5.
- Declustering (cell declustering only, 3D bounds/cell-size/cell-key with a Z axis; polygonal
  declustering explicitly NOT touched, per its own "needs a new dependency" out-of-scope note) →
  Task 6.
- Export (GSLIB `ang2`/`ang3`/`a_vert` populated from real fields instead of hardcoded; Surfer
  `.GRD` explicitly NOT touched, per its own "genuinely 2D-only format" out-of-scope note) →
  Task 7.
- Testing Strategy (hand-derivable/independently-verifiable ground truth for every new 3D code
  path; the 3D rotation specifically hand-verified against a from-scratch `setrot.f`
  reconstruction; every task re-verifies the full pre-existing suite with unchanged expected
  values) → addressed inside every task's Step 1 (tests) and final build+test step.
- Explicitly Out of Scope (3D grid/voxel visualization, free-rotation 3D auto-fit, 3D polygonal
  declustering, Surfer `.GRD` 3D export) → none of these are touched by any task in this plan;
  confirmed by re-reading each task's file list against the out-of-scope list above.

**Placeholder scan:** none — every task has complete, compilable code for every file touched,
including full replacements of `dataset.hpp`/`dataset.cpp`, `variogram_model.hpp`/
`variogram_model.cpp`, `experimental_variogram.hpp` (both the `vw_types` and `vw_variogram` ones)/
`experimental_variogram.cpp`, `cell_declustering.hpp`/`cell_declustering.cpp`, and exact diffs (not
"update accordingly") for `Project.hpp`/`.cpp`, `DataTabWidget.hpp`/`.cpp`, `auto_fit.hpp`/`.cpp`,
and `variogram_export.cpp`. No test uses a placeholder assertion — every test asserts an actual
computed or hand-derived expected value.

**Type/interface consistency across tasks (re-checked, not assumed):** `Dataset::is3D()`
(Task 1) is read identically by Task 3's `computeExperimentalVariogram` dispatcher and Task 6's
`declusterCell` dispatcher. `DataPoint::z` (Task 1, `std::optional<double>`, last field) is read
identically by Task 2's `loadGeoEas`, Task 3's 3D loop (`.value()`), and Task 6's
`cellWeightsForSize3D` (`.value()`). `DirectionalParams::dipDeg`/`DirectionalVariogram::dipDeg`
(Task 3, both `std::optional<double>`) are produced/consumed with the exact same type and
`.value()`/`.has_value()` usage in Task 5's `autoFit3D`. `NestedStructure::rangeVert`/`ang2`/`ang3`
(Task 4) are read identically by Task 5's `buildModel3D` (assigns `fixedAngleDeg`/`fixedAng2`/
`fixedAng3` into them) and Task 7's `formatVariogramModel` (reads them directly). `VariogramModel::
evaluate(dx,dy,dz)` (Task 4) is called identically by Task 5's `computeResiduals3D`. `AutoFitResult`
(pre-existing, Plan 18's `converged`/`stalled`/`finalGradientNorm` fields) is reused unchanged by
Task 5's `autoFit3D`, including the same gradient-norm convergence criterion already merged into
`autoFitUnivariate`/`autoFitAnisotropic` — a fresh optimizer function added today should not omit
criteria the codebase already established as necessary (Plan 18's whole point).

**Two deviations from a literal reading of the design doc, both already flagged above and in the
relevant task:** (1) field placement for every newly-added optional/trailing field (`DataPoint::z`,
`DirectionalParams::dipDeg`, `NestedStructure::rangeVert`/`ang2`/`ang3`) is chosen specifically to
preserve every existing positional aggregate-initialization call site, verified by grep before
writing each task, not merely asserted; (2) Task 6's `cellWeightsForSize3D` uses a
`std::tuple<long long,long long,long long>` map key instead of extending the 2D version's 32-bit-
per-axis bit-packing scheme to 3 axes (which would need ~21 bits/axis and introduce new overflow
risk this plan judged not worth taking on) — same weighting *algorithm*, safer key type.

**One place flagged for independent verification during implementation, not silently presented as
verified**: Task 4's GSLIB `setrot.f` 3D rotation-matrix reconstruction. Confidence level: **moderate
recall, algebraically self-consistent (proven orthonormal for the hand-worked example, and reduces
exactly to the already-verified 2D case), but NOT checked against a live primary source while
writing this plan.** The implementer must independently verify the row layout and sign conventions
(the `beta = -ang2` negation in particular) against an actual `setrot.f` source or the GSLIB book
before trusting it beyond this plan's own self-consistency checks — this is called out three times
(Global Constraints, Task 4's preamble, and here) precisely so it cannot be missed or silently
waved through.

**Cross-platform:** every task specifies the identical Windows/Linux clean-rebuild-plus-full-ctest
verification pair used by every plan since Plan 6, with no platform-specific code introduced
anywhere in this plan (pure C++20/Qt6 Core throughout, matching the design doc's Tech Stack
section: "no new dependencies for this plan").

**No new CMake targets:** all 7 tasks extend already-registered test executables. ctest count stays
**29** throughout this plan, verified explicitly in every task's full-suite run.

---

**Plan complete and saved to `docs/superpowers/plans/2026-07-24-variowin-reborn-3d-core.md`.**
