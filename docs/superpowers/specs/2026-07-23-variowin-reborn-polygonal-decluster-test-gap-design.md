# VarioWin Reborn — Polygonal Declustering Non-Rectangular-Hull Test Gap Design

## Background

Flagged in the "do all" + ideation checklist (`.superpowers/sdd/progress.md`, after Plan 15) as
"polygonal declustering's non-rectangular-hull test gap." Plan 6 (Polygonal Declustering via GEOS)
shipped `vw::geometry::declusterPolygon` with a "flagship" correctness test —
`squareCornersGetEqualWeights` — that verifies exact per-point weights on a square. Plan 6's final
review also caught and fixed a real HIGH-severity double-free (a collinear-input degenerate case
freeing the same `sitePoints[]` twice, once on the success path and again in the `catch` block),
closed with a dedicated regression test, `throwsCleanlyOnCollinearPoints`. The gap noted at the time:
every test that checks exact per-point weight values uses a rectangular (square) point
configuration, leaving non-rectangular convex-hull shapes without direct ground-truth coverage of
the Voronoi-based weighting itself.

## Feasibility investigation (done first, before any design)

**Read `VarioWinReborn/src/core/vw_geometry/src/polygon_declustering.cpp` and its header in full.**
Confirmed the algorithm: build a GEOS `MultiPoint` from the dataset, compute its convex hull via
`GEOSConvexHull_r`, compute a Voronoi diagram via `GEOSVoronoiDiagram_r` (no `env` argument passed —
GEOS auto-pads the diagram's extent; the hull clip is **not** done via that bbox, it's done
explicitly below), match each site point to its own cell via `GEOSCovers_r`, clip that cell to the
*actual* convex hull via `GEOSIntersection_r`, measure the clipped area via `GEOSArea_r`, then
normalize `weight_i = (area_i / sum(area)) * n`. This is the exact real-hull clip the ledger
documents Plan 6's fable review demanding (`env`-bbox → explicit hull intersection was one of the
NO-GO → fixed items) — nothing bbox-shaped survives in the shipped code. The double-free fix is also
present and correct: the success-path `sitePoints[]` cleanup loop (lines 151–154) runs before the
`sumAreas <= 0.0` throw, and the `catch` block's cleanup loop (lines 169–171) is null-safe
(`if (sitePoints[i])`) specifically so re-destroying already-nulled pointers is a no-op, not a
double-free.

**Is the gap actually real, or does an existing test already cover this?** Read
`VarioWinReborn/tests/test_polygon_declustering.cpp` in full (5 tests). Two of the five already use
non-rectangular point configurations:
- `isolatedPointGetsMoreWeightThanClusteredPoints` — 4 points (3 clustered + 1 isolated), but only
  asserts a qualitative inequality (`weights[3] > weights[0] * 10.0`), no exact value.
- `weightsSumToPointCount` — 5 points in a genuinely irregular, non-rectangular convex configuration
  `(0,0), (5,1), (2,8), (9,4), (6,6)`, but only asserts the aggregate invariant `sum(weights) ≈ n`,
  never any individual point's value.

So the gap is real but narrower than "no non-rectangular test exists at all": what's actually
missing is a non-rectangular configuration with **exact, independently hand-derived per-point
weights** — the same rigor `squareCornersGetEqualWeights` provides for the rectangular case. Neither
existing non-rectangular test provides that; both would still pass even if the Voronoi weighting had
a shape-dependent bug that happened to preserve the sum-to-n invariant and the isolated-point
ordering (e.g. a systematic area-computation bias that scales all cells similarly).

**Does the algorithm have a real bug for non-rectangular shapes?** Traced it by hand for a concrete
non-square case (the right-triangle example below, worked through the exact GEOS call sequence: convex
hull of 3 non-collinear points = the triangle itself; Voronoi diagram of 3 sites = 3 half-plane-bounded
cells meeting at the circumcenter; clipping each cell to the hull is exactly the same operation
whether the hull is a square or a triangle). No shape-specific special-casing exists anywhere in
`declusterPolygon` — hull computation, Voronoi computation, per-cell matching, and area measurement
are all shape-agnostic GEOS calls. Concluded: **no production bug found; this is a pure test-coverage
gap**, matching the ledger's original framing. One pre-existing, already-logged, unrelated finding is
worth restating for context (not fixed here, out of scope): Plan 14 Task 2's review noted
`declusterPolygon`'s per-point weight has no individual zero-area guard (only the aggregate
`sumAreas <= 0.0` case throws) — a boundary-adjacent point could in principle produce `weight == 0.0`
silently. That is a separate, already-tracked item, not something this plan's scope should absorb.

## Goal

Add non-rectangular test coverage to `test_polygon_declustering.cpp` with genuine, independently
verifiable ground truth — not "run it and see it doesn't crash," and not another qualitative-only
check like the two that already exist.

## Chosen test cases

**Primary (exact, asymmetric ground truth): a 3-4-5 right triangle.**
Points `P0=(0,0)` (right-angle vertex), `P1=(4,0)`, `P2=(0,3)`. With only 3 points, the convex hull
*is* the triangle, so no "clip Voronoi to hull" complexity beyond the triangle itself. The key
geometric fact that makes this hand-derivable: **the circumcenter of a right triangle is exactly the
midpoint of its hypotenuse** — no equation-solving needed to locate it. Here that's
`O = midpoint(P1, P2) = (2, 1.5)`.

Because `P0` is the right-angle vertex, the two bisectors through `O` bounding its cell are
axis-aligned (bisector of `P0P1` is the vertical line `x=2`; bisector of `P0P2` is the horizontal
line `y=1.5`), so `P0`'s Voronoi cell clipped to the triangle is exactly the **rectangle**
`(0,0)-(2,0)-(2,1.5)-(0,1.5)`, area `= 2 × 1.5 = 3.0`. Clipping the triangle by `x>2` gives `P1`'s
cell — the sub-triangle `(4,0)-(2,0)-(2,1.5)`, area `= 0.5 × 2 × 1.5 = 1.5` (confirmed the
`P1`/`P2` perpendicular bisector, a line through `O` with direction `(3,4)` perpendicular to the
hypotenuse, only touches this sub-triangle at the single vertex `O` and does not cut through it,
so the whole sub-triangle belongs to `P1`). By the symmetric argument, `P2`'s cell (clip by
`y>1.5`) is the sub-triangle `(0,3)-(0,1.5)-(2,1.5)`, area `= 0.5 × 2 × 1.5 = 1.5`. Total
`3.0+1.5+1.5=6.0`, exactly the whole triangle's area (`0.5×4×3=6.0`) — a built-in cross-check that
the three regions partition the hull exactly, with no gap or overlap.

Normalized (`weight_i = area_i / sumAreas × n`, `n=3`): **`P0 → 1.5`, `P1 → 0.75`, `P2 → 0.75`**,
exact rational values, no floating-point rounding in the derivation itself. This is a materially
stronger test than the square case: it produces **unequal** weights from a **non-symmetric**
(non-right-angle-only) shape, so a bug that happens to be invisible on a fully symmetric
configuration (square, or the secondary equilateral-triangle case below) has nowhere to hide.

**Secondary (exact, symmetric ground truth, different symmetry class): an equilateral triangle.**
Points `(0,0), (10,0), (5, 5√3)`. Same symmetry argument `squareCornersGetEqualWeights` already uses
("hand-provable: each corner's Voronoi cell, clipped to the hull, is exactly one third by symmetry")
but under 3-fold **rotational** symmetry (120°) instead of the square's 4-fold
rotational-plus-reflection symmetry — confirms equal-weight handling isn't coincidentally tied to
90°-angle geometry. Expected: all three weights `= 1.0` (same pattern as the square test, different
shape family).

**Tertiary (invariant-based, broader shape coverage): pentagon + concave point cloud.**
Per the task's own fallback guidance, a defense-in-depth layer beyond the two analytic cases above,
covering shapes an exact hand-derivation would be disproportionately expensive for (5+ points, and a
genuinely **concave** input point set, i.e. more points than the hull has vertices). Two
configurations, checked via the invariants `declusterPolygon` must always satisfy regardless of
shape: `weights.size() == n`, `sum(weights)` within `1e-6` of `n`, and every weight `> 0` (strict
positivity — meaningful because points are in general position, no exact ties/duplicates, so no
Voronoi cell should be degenerate-zero):
- An irregular convex pentagon: `(0,0), (4,0), (6,3), (3,6), (-1,4)`.
- A concave "L-shaped" point cloud: `(0,0), (0,10), (2,10), (2,2), (6,2), (6,0)` — six points where
  `(2,2)` is strictly interior to the convex hull of the other five (hand-checked: the hull is the
  pentagon `(0,0)-(6,0)-(6,2)-(2,10)-(0,10)`, and `(2,2)` satisfies every one of that pentagon's
  half-plane inequalities), so this specifically exercises an interior, non-hull-vertex point
  receiving its own (smaller, but still positive) Voronoi weight.

This is not a substitute for the two exact cases above — it is explicitly the "next-best rigorous
alternative" the task calls for, applied *in addition to*, not instead of, real ground truth,
because a pentagon/concave-cloud's Voronoi cell areas are not cheaply hand-derivable the way a
right triangle's are (no shortcut analogous to "circumcenter = hypotenuse midpoint" for 5+ points in
general position), while the invariants themselves are still a genuine, non-tautological check (a
sign error, an inverted clip, or an off-by-one in the cell-matching loop would violate them).

## Why not other candidate ground-truth shapes

- **Regular hexagon**: same symmetry-argument style as the equilateral triangle, adds no new
  correctness signal (6-fold rotational symmetry is not qualitatively different from 3-fold for what
  this test needs to prove) — redundant with the equilateral-triangle case.
- **General (non-right, non-equilateral) triangle with an obtuse angle** (circumcenter outside the
  triangle): would be a genuinely interesting additional analytic case (a different partition
  topology — the "kite" decomposition used for the right-triangle case doesn't apply once the
  circumcenter falls outside the hull), but deriving its exact cell areas requires solving for the
  circumcenter from the general two-bisector intersection (no shortcut), then intersecting each
  half-plane pair with the triangle's edges by hand — meaningfully more derivation effort for
  marginal additional confidence beyond what the right-triangle (unequal weights, general position)
  and the invariant-based pentagon/concave-cloud tests (broader shape coverage, always-true
  properties) already jointly provide. Not included, to keep this plan's scope proportionate to a
  "close a test gap" task rather than open-ended geometry-proof generation.

## Scope decision

**Pure test-file addition — no production code changes.** The feasibility investigation above found
`declusterPolygon`'s hull/Voronoi/clip logic is shape-agnostic; no non-rectangular-specific bug was
found or is expected. Everything lives in `VarioWinReborn/tests/test_polygon_declustering.cpp`; the
existing `PolygonDeclusteringTest` CMake target already builds this file, so no `CMakeLists.txt`
change and no new ctest target — the ctest total count is unchanged (still 29), only the number of
`QtTest` slots inside the existing `PolygonDeclusteringTest` binary grows.

## Testing approach

Three new `QtTest` private slots added to the existing `TestPolygonDeclustering` class:
`rightTriangleGetsHandDerivedWeights` (primary, exact unequal weights), `equilateralTriangleGetsEqualWeights`
(secondary, exact equal weights, different symmetry class), and
`nonRectangularConfigurationsSatisfyDeclusteringInvariants` (tertiary, invariant checks across the
pentagon and concave-cloud configurations). Same tolerance convention already used in this file
(`qAbs(w - expected) < 1e-6`).

## Open questions for the user

None identified as blocking. One judgment call made without asking, flagged here for visibility: an
obtuse-triangle exact-derivation case was considered and deliberately not included (see "Why not
other candidate ground-truth shapes" above) — if the user wants that extra analytic rigor (a
circumcenter-outside-the-hull topology is genuinely different from the right-triangle case), it is a
small, easy follow-up addition to this same test file, not a reason to block this plan.
