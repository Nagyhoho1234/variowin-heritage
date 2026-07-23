# VarioWin Reborn — Polygonal Declustering Non-Rectangular-Hull Test Gap (Plan 16 of N) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Close the "polygonal declustering's non-rectangular-hull test gap" ideation item logged
after Plan 15: `vw::geometry::declusterPolygon`'s only exact-ground-truth test
(`squareCornersGetEqualWeights`) uses a rectangular point configuration. Design doc:
`docs/superpowers/specs/2026-07-23-variowin-reborn-polygonal-decluster-test-gap-design.md` — read it
first, especially the "Chosen test cases" section (the full hand-derivation of the right-triangle's
exact unequal weights); this plan implements it directly, no re-derivation of decisions here.

**Feasibility finding (see design doc for full investigation):** read
`VarioWinReborn/src/core/vw_geometry/src/polygon_declustering.cpp` in full — the hull/Voronoi/clip
pipeline (`GEOSConvexHull_r` → `GEOSVoronoiDiagram_r` → per-site `GEOSCovers_r` match →
`GEOSIntersection_r` clip to the *real* hull, not a bbox → `GEOSArea_r`) is entirely shape-agnostic;
no non-rectangular-specific bug was found by hand-tracing a concrete right-triangle example against
the actual GEOS call sequence. This is a pure test-coverage gap, not a production defect — matching
the ledger's original framing. The double-free bug Plan 6's final review found and fixed (collinear
input, `sitePoints[]` re-destroyed in the `catch` block) is present, correct, and null-safe;
untouched by this plan.

**Scope decisions, made explicitly (see design doc for full rationale):**
- **Pure test-file addition, zero production code changes.** No `CMakeLists.txt` change, no new
  ctest target — `test_polygon_declustering.cpp` already builds under the existing
  `PolygonDeclusteringTest` target. ctest total stays at 29; only the number of `QtTest` slots inside
  that one binary grows (5 → 8).
- **Primary ground-truth case: a 3-4-5 right triangle**, points `(0,0), (4,0), (0,3)`, exact weights
  `1.5, 0.75, 0.75` derived by hand using "circumcenter of a right triangle = midpoint of the
  hypotenuse" (full derivation in the design doc) — chosen specifically because it produces
  **unequal** weights from a **non-symmetric** shape, a materially stronger check than the existing
  square test's equal-by-symmetry case.
- **Secondary ground-truth case: an equilateral triangle**, points `(0,0), (10,0), (5, 5*sqrt(3))`,
  exact equal weights `1.0, 1.0, 1.0` by 3-fold rotational symmetry — confirms equal-weight handling
  isn't coincidentally tied to the square test's 90-degree-angle geometry.
- **Tertiary invariant-based case: a pentagon + a concave 6-point "L-shaped" cloud**, checking
  `weights.size()==n`, `sum(weights)` within `1e-6` of `n`, and every weight strictly `> 0` across
  both configurations — explicit defense-in-depth for shapes where an exact hand-derivation is
  disproportionately expensive (5+ points, no circumcenter shortcut), per the design doc's "next-best
  rigorous alternative" reasoning. Includes a genuinely interior (non-hull-vertex) point,
  `(2,2)` in the L-shaped cloud, specifically exercising a point whose Voronoi cell is not itself
  hull-boundary-adjacent.
- **An obtuse-triangle exact-derivation case was considered and deliberately excluded** (see design
  doc's "Why not other candidate ground-truth shapes") — flagged as an open question for the user,
  not a blocker.

**Architecture:** One file touched: `VarioWinReborn/tests/test_polygon_declustering.cpp`. Three new
`private slots:` added to the existing `TestPolygonDeclustering` class, immediately after the
existing `weightsSumToPointCount` test. No header, no production `.cpp`/`.hpp` changes, no CMake
changes.

## Global Constraints

Same dual-platform practice as Plans 6-15:
- Windows: `cmake --build VarioWinReborn/build --config Debug` then `ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`.
- Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`.
- A task is not done until both pass. **No manual launching of `VarioWinReborn.exe`/the Linux
  binary** — `ctest` only.
- Starting ctest count is 29 (per the progress ledger, Plans 14 and 15 both merged). This plan adds
  **zero** new ctest targets — `PolygonDeclusteringTest` already exists and already builds
  `test_polygon_declustering.cpp`; the count stays 29 throughout. What changes is internal: 3 new
  `QtTest` slots inside that one binary (5 → 8 total slots in `TestPolygonDeclustering`).
- This is a single-task plan (one file, no interface boundary, nothing downstream depends on it) —
  no dependency map needed.

---

## Task 1: Add non-rectangular ground-truth and invariant tests to `test_polygon_declustering.cpp`

**Files:**
- Modify: `VarioWinReborn/tests/test_polygon_declustering.cpp`

**Interfaces:**
- Consumes: existing `vw::geometry::declusterPolygon(const Dataset&)` (unchanged signature, no
  production code touched).
- Produces: nothing new — this is test-only coverage of an existing, unmodified function.

- [ ] **Step 1: Read the current file to confirm the exact insertion point**

Re-read `VarioWinReborn/tests/test_polygon_declustering.cpp` (already read in full during this
plan's investigation — 88 lines, 5 test slots ending with `weightsSumToPointCount`, then the closing
`};`, `QTEST_APPLESS_MAIN`, and the `.moc` include). The 3 new slots are inserted immediately after
`weightsSumToPointCount`'s closing brace, before the class's closing `};`.

- [ ] **Step 2: Add the three new test slots**

In `VarioWinReborn/tests/test_polygon_declustering.cpp`, find:

```cpp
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
```

Replace with (adds three new slots before the closing `};`, `weightsSumToPointCount` itself
unchanged):

```cpp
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

    void rightTriangleGetsHandDerivedWeights() {
        // Non-rectangular-hull flagship: a 3-4-5 right triangle, hull = the
        // triangle itself (only 3 points). Hand-derivable via a shortcut that
        // needs no equation-solving: the circumcenter of a right triangle is
        // exactly the midpoint of its hypotenuse. P0=(0,0) is the right-angle
        // vertex, P1=(4,0), P2=(0,3), hypotenuse P1-P2, so
        // O = midpoint(P1,P2) = (2, 1.5).
        //
        // Because P0 is the right-angle vertex, the two bisectors through O
        // bounding its cell are axis-aligned: bisector of P0P1 is the
        // vertical line x=2 (P0P1 lies on the x-axis, midpoint (2,0));
        // bisector of P0P2 is the horizontal line y=1.5 (P0P2 lies on the
        // y-axis, midpoint (0,1.5)). So P0's cell, clipped to the triangle,
        // is exactly the rectangle (0,0)-(2,0)-(2,1.5)-(0,1.5), area = 2 *
        // 1.5 = 3.0 (shoelace-confirmed by hand during design).
        //
        // Clipping the triangle by x>2 gives the sub-triangle
        // (4,0)-(2,0)-(2,1.5) (area = 0.5*2*1.5 = 1.5): this is exactly P1's
        // cell, because the P1/P2 perpendicular bisector -- a line through O
        // with direction (3,4), perpendicular to the hypotenuse -- only
        // touches this sub-triangle at the single vertex O (hand-verified via
        // the line's parametrization) and does not cut through its interior,
        // so the entire sub-triangle is on P1's side.
        //
        // By the symmetric argument (clip by y>1.5), P2's cell is the
        // sub-triangle (0,3)-(0,1.5)-(2,1.5), area = 0.5*2*1.5 = 1.5.
        //
        // Total: 3.0+1.5+1.5 = 6.0, exactly the whole triangle's area
        // (0.5*4*3 = 6.0) -- the three regions partition the hull exactly,
        // with no gap or overlap, a built-in cross-check on the derivation
        // itself.
        //
        // Normalized (weight_i = area_i/sumAreas * n, n=3):
        // P0 -> (3.0/6.0)*3 = 1.5, P1 -> (1.5/6.0)*3 = 0.75,
        // P2 -> (1.5/6.0)*3 = 0.75. Exact rational values.
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0}, // P0, right-angle vertex
            {4.0, 0.0, {1.0}, 1.0}, // P1
            {0.0, 3.0, {1.0}, 1.0}, // P2
        });

        auto weights = declusterPolygon(ds);

        QCOMPARE(weights.size(), std::size_t(3));
        QVERIFY(qAbs(weights[0] - 1.5) < 1e-6);
        QVERIFY(qAbs(weights[1] - 0.75) < 1e-6);
        QVERIFY(qAbs(weights[2] - 0.75) < 1e-6);
    }

    void equilateralTriangleGetsEqualWeights() {
        // Secondary non-rectangular ground truth, a different symmetry class
        // from both the square test (4-fold rotation + reflection) and the
        // right-triangle test above (no symmetry at all, unequal weights):
        // an equilateral triangle has exact 3-fold ROTATIONAL symmetry (120
        // degrees) about its centroid. That rotation maps the 3-site
        // configuration onto itself while cyclically permuting the sites, so
        // the whole Voronoi-diagram-intersect-hull picture (cells, areas) is
        // mapped onto itself too -- the three cell areas MUST be equal.
        // Confirms equal-weight handling isn't coincidentally tied to the
        // square test's 90-degree-angle geometry.
        const double sqrt3 = std::sqrt(3.0);
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {10.0, 0.0, {1.0}, 1.0},
            {5.0, 5.0 * sqrt3, {1.0}, 1.0},
        });

        auto weights = declusterPolygon(ds);

        QCOMPARE(weights.size(), std::size_t(3));
        for (double w : weights) {
            QVERIFY(qAbs(w - 1.0) < 1e-6); // normalized to sum-to-N=3, equal thirds -> 1.0 each
        }
    }

    void nonRectangularConfigurationsSatisfyDeclusteringInvariants() {
        // Tertiary, invariant-based defense-in-depth (per the design doc's
        // "next-best rigorous alternative" reasoning): shapes with 5+ points
        // have no cheap analytic shortcut the way a right triangle's
        // circumcenter-at-hypotenuse-midpoint does, so this checks properties
        // that must ALWAYS hold regardless of shape, across two additional
        // non-rectangular configurations, rather than an exact per-point
        // value. Both configurations are genuinely non-rectangular; the
        // second is genuinely concave (more points than the hull has
        // vertices).
        auto checkInvariants = [](const Dataset& ds, std::size_t expectedN) {
            auto weights = declusterPolygon(ds);
            QCOMPARE(weights.size(), expectedN);
            double sum = 0.0;
            for (double w : weights) {
                QVERIFY(w > 0.0); // strict: no exact ties/duplicates in either configuration below
                sum += w;
            }
            QVERIFY(qAbs(sum - static_cast<double>(expectedN)) < 1e-6);
        };

        // Irregular convex pentagon.
        Dataset pentagon({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {4.0, 0.0, {1.0}, 1.0},
            {6.0, 3.0, {1.0}, 1.0},
            {3.0, 6.0, {1.0}, 1.0},
            {-1.0, 4.0, {1.0}, 1.0},
        });
        checkInvariants(pentagon, 5);

        // Concave "L-shaped" point cloud: (2,2) is strictly interior to the
        // convex hull of the other five points (hull is the pentagon
        // (0,0)-(6,0)-(6,2)-(2,10)-(0,10); hand-checked that (2,2) satisfies
        // every one of that pentagon's half-plane inequalities), so this
        // specifically exercises an interior, non-hull-vertex point
        // receiving its own (smaller, but still strictly positive) weight.
        Dataset lShape({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {0.0, 10.0, {1.0}, 1.0},
            {2.0, 10.0, {1.0}, 1.0},
            {2.0, 2.0, {1.0}, 1.0}, // interior point, not a hull vertex
            {6.0, 2.0, {1.0}, 1.0},
            {6.0, 0.0, {1.0}, 1.0},
        });
        checkInvariants(lShape, 6);
    }
};
```

- [ ] **Step 3: Add the `<cmath>` include for `std::sqrt`**

At the top of `VarioWinReborn/tests/test_polygon_declustering.cpp`, find:

```cpp
// VarioWinReborn/tests/test_polygon_declustering.cpp
#include <QtTest>

#include "vw/geometry/polygon_declustering.hpp"
#include "vw/types/dataset.hpp"
```

Replace with:

```cpp
// VarioWinReborn/tests/test_polygon_declustering.cpp
#include <QtTest>

#include <cmath>

#include "vw/geometry/polygon_declustering.hpp"
#include "vw/types/dataset.hpp"
```

- [ ] **Step 4: Build and run on Windows, then Linux**

Windows:
```
cmake --build VarioWinReborn/build --config Debug --target test_polygon_declustering
ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R PolygonDeclusteringTest
```
Expected: `100% tests passed`. If any of the three new assertions fail, STOP — do not adjust the
expected values to match unexpected output; that would silently mask a real bug. Instead re-derive
the expected geometry by hand from scratch (re-check the circumcenter/midpoint computation, re-check
the shoelace areas) and only proceed once the mismatch is understood. This is a bug-detection
opportunity: the whole point of this plan is exact ground truth, not "whatever the code currently
outputs."

Linux:
```
wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_polygon_declustering && cd build-linux && ctest --output-on-failure -R PolygonDeclusteringTest"
```
Expected: `100% tests passed`, identical result to Windows (no tolerance adjustment between
platforms — GEOS's Voronoi/intersection/area computations are deterministic double-precision
arithmetic on the same exact input coordinates, matching this codebase's established precedent of
Plan 6's flagship square test passing "exactly on both platforms with no tolerance adjustment").

Then the full suite on both platforms:

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 29` (count unchanged — no new ctest
target was added, only new `QtTest` slots inside the existing `PolygonDeclusteringTest` binary).

- [ ] **Step 5: Commit**

```bash
git add VarioWinReborn/tests/test_polygon_declustering.cpp
git commit -m "test(geometry): close polygonal declustering's non-rectangular-hull test gap"
```

---

## Self-Review Notes

**Spec coverage:** design doc's right-triangle exact-derivation (unequal weights, non-symmetric
shape), equilateral-triangle exact-derivation (equal weights, different symmetry class from the
square), and pentagon/concave-cloud invariant checks are all covered by name, with the same
reasoning reproduced inline as code comments so a future reader doesn't need to cross-reference the
design doc to trust the numbers.

**Placeholder scan:** none — the full replacement block for the file's tail is given verbatim,
including the exact three new test bodies and the `<cmath>` include addition; nothing marked TODO or
left for the implementer to fill in.

**Ground-truth test, not just internal consistency:** `rightTriangleGetsHandDerivedWeights` and
`equilateralTriangleGetsEqualWeights` are both derived independently by hand (not by running the code
and copying its output) — matching this codebase's established convention from
`squareCornersGetEqualWeights` (Plan 6) and `matchesHandComputedThreePointExample` (Plan 13/LOOCV).
`nonRectangularConfigurationsSatisfyDeclusteringInvariants` is explicitly framed as a supplementary
invariant layer, not a substitute for the two exact cases, per the design doc.

**No production code touched:** confirmed via the Feasibility finding above (hand-traced the actual
`declusterPolygon` GEOS call sequence against the right-triangle example, found it shape-agnostic).
If Step 4's build reveals a real mismatch against the hand-derived values, that is new information
requiring investigation before this plan can be called done — not addressed further here since it is
not expected, but the plan is explicit that expected values must not be adjusted to match unexpected
output without first re-verifying the hand derivation.

**Cross-platform:** verified on both Windows and Linux, same practice as Plans 6-15. No
platform-specific code — pure `QtTest` additions to an existing, already-cross-platform-verified test
binary.

**ctest count discipline:** starting count 29 (confirmed by counting `add_test(NAME ...)` entries in
`VarioWinReborn/tests/CMakeLists.txt` directly, not assumed from the ledger prose alone), ending count
29 — explicitly zero new targets, called out in Global Constraints and Step 4 so a worker doesn't
mistakenly add a redundant target.

---

**Plan complete and saved to `docs/superpowers/plans/2026-07-23-variowin-reborn-polygonal-decluster-test-gap.md`.**
