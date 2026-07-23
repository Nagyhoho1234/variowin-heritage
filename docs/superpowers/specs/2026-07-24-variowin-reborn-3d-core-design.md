# VarioWinReborn 3D Support — Phase 1: Core Data Model & Math — Design Spec

**Goal:** Extend VarioWinReborn's data model, experimental variogram computation, model
fitting (manual and fixed-angle auto-fit), and cell declustering to support 3D (x,y,z)
datasets, while leaving every existing 2D code path, test, and file format untouched.

**Architecture:** Add an optional Z coordinate to the existing point type rather than
introducing a parallel 3D type hierarchy. Every 3D-aware function detects and validates
3D input explicitly (reject mixed 2D/3D data cleanly); every existing 2D-only function is
left byte-for-byte unchanged. Anisotropy gains a vertical range and two more GSLIB-style
rotation angles, all populated through fields the GSLIB exporter already emits (currently
hardcoded to 2D-equivalent values).

**Tech Stack:** Same as the rest of the codebase — C++20, no new dependencies for this
plan (cell declustering's 3D extension needs no new library; polygonal declustering and
grid visualization, which would need one, are explicitly out of scope here).

## Global Constraints

- Dual-platform: every task verified on both Windows (vcpkg) and Linux (WSL/apt) via a
  clean rebuild + full `ctest` run, per this codebase's established convention.
- No manual launching of the GUI executable under any circumstances — `ctest` only.
- Every existing 2D test must continue to pass unchanged with its original expected
  values — this plan adds 3D capability, it does not modify or reinterpret any 2D
  behavior.
- GSLIB azimuth convention throughout: `ang1` = compass azimuth, clockwise from north
  (existing convention, confirmed via GSLIB's `setrot.f`: `alpha = 90 - ang1`). `ang2` =
  dip angle, positive tilts the axis upward from horizontal (GSLIB convention). `ang3` =
  rotation about the (tilted) major axis. All three follow GSLIB's own field naming and
  sign convention exactly, since the export path already emits them.

---

## Data Model

`DataPoint` (`vw/types/dataset.hpp`) gains `std::optional<double> z` alongside the
existing `x`, `y`, `values`, `weight`. `Dataset` gains `bool is3D() const`, true only
when every point in the dataset has `z` set — a dataset with some 3D and some 2D points
is invalid and must be rejected at load time with a clear error, not silently truncated
to 2D or silently promoted to 3D with a fabricated Z.

The GeoEAS reader already reads an arbitrary number of columns per row with no fixed
spatial-column assumption (confirmed by reading the current parser) — 3D support there
is purely a GUI-level change: the existing column-picker gains an optional "Z column"
selector alongside the existing X/Y/value pickers, following the exact same pattern
established for GDAL's multi-field value-column picker. If no Z column is chosen, the
dataset loads as 2D exactly as it does today (default-unchanged behavior).

## Direction Representation

The existing `DirectionalParams` (`ComputeParams::directions[]`) carries a single
`directionDeg`. For 3D, this becomes an (azimuth, dip) pair: add `std::optional<double>
dipDeg` alongside `directionDeg`. A direction with `dipDeg` unset is a 2D direction
(existing behavior, existing math, byte-identical); a direction with `dipDeg` set
requires the dataset itself to be 3D (`is3D()`), and vice versa — a 3D dataset queried
with a 2D-only (no-dip) direction is also rejected, since "which vertical slice" would be
ambiguous rather than defaulting to something implicit.

## Experimental Variogram Computation

`computeExperimentalVariogram` currently builds a 2D unit vector from `directionDeg` and
tests each point pair's `(dx,dy)` against it via a dot-product/cosine-tolerance test. The
3D path builds a genuine 3D unit vector from `(directionDeg, dipDeg)` and tests
`(dx,dy,dz)` against it the same way — same tolerance-cone logic, one more dimension. Lag
distance becomes `sqrt(dx²+dy²+dz²)` instead of `sqrt(dx²+dy²)`. This is a new code path
alongside the existing 2D one (selected by `dataset.is3D()`), not a modification of it.

`computeVariogramSurface` (the 2D grid-of-lag-vectors surface used for Grid Display) is
explicitly **not** extended in this plan — a 3D equivalent would be a voxel volume, which
is a visualization-adjacent data structure, deferred along with the rest of grid display
to its own future design pass.

## Model & Anisotropy

`NestedStructure` (`vw/types/variogram_model.hpp`) gains `double rangeVert`, `double
ang2`, `double ang3` (all defaulting to values that reduce exactly to today's 2D
behavior: `rangeVert = rangeMajor`, `ang2 = 0.0`, `ang3 = 0.0` — a 3D-oblivious caller
building a `NestedStructure` the old way gets identical results to today).

`evaluateStructureAnisotropic` gains a 3D overload: rotate `(dx,dy,dz)` by all three
GSLIB angles into the structure's own (major, minor, vertical) axes via a proper 3×3
rotation matrix (GSLIB's `setrot.f` construction, generalized — this codebase already
has the 2D single-angle case of this exact rotation hand-verified against `setrot.f`
during Plan 11; the 3D generalization is the same construction with two more angles),
then combine the three axis-normalized distances in quadrature exactly as the existing
2D two-axis version does, and reuse the existing dimension-agnostic `evaluateStructure(s,
h)` scalar helper unchanged (confirmed in the codebase survey: this helper already only
takes a scalar `h`, so 3D reuses it for free).

**Manual model building is fixed-angle by construction**: a user building a 3D model by
hand always sets `ang1/ang2/ang3` directly, exactly as 2D manual fitting already requires
setting `angleDeg` directly today. There is no "free rotation" concept in manual mode —
it doesn't exist in 2D either.

**Auto-fit (fixed-angle 3D)**: extends `autoFitUnivariate`'s existing single-direction
optimizer to a 3D sibling that optimizes exactly the three range magnitudes (major,
minor, vertical) via the same square-reparameterization approach already used for 2D's
sill/range parameters, holding all three angles fixed at whatever the model already has
set. This deliberately sidesteps the free-rotation problem entirely (that stays a later,
research-grade item) — it is a direct, small extension of an already-proven pattern, not
new optimizer design. Requires 3+ directions (now (azimuth,dip) pairs) to jointly
constrain three independent range values, mirroring Plan 15's multi-direction
anisotropic-fit precedent (a single direction cannot separate three range magnitudes any
more than 2D's single direction could separate two).

## Declustering

**Cell declustering only** (`vw/geometry/cell_declustering.cpp`) is extended to 3D: the
existing hardcoded 2D bounds/cell-size/cell-key logic (`xmin/ymin/xmax/ymax`,
`cellSizeX/cellSizeY`, packed `(icx,icy)` key) gains a Z axis
(`zmin/zmax/cellSizeZ`, packed `(icx,icy,icz)` key) when the input dataset is 3D. This is
mechanical, dimension-parameterized work with no algorithmic surprises — the same
weighting logic, one more axis.

**Polygonal declustering is explicitly out of scope.** GEOS's Voronoi support is 2D-only
(confirmed: `GEOSCoordSeq_create_r` is called with an explicit dimension of 2, and GEOS
has no 3D Voronoi/TIN capability at all) — a 3D equivalent needs a different library
entirely (CGAL, Voro++, or Qhull are the standard choices), which is real new-dependency
work deserving its own design pass, not bundled into this one.

## Export

GSLIB parameter export (`variogram_export.cpp`) already emits the full `ang1 ang2 ang3`
and `a_hmax a_hmin a_vert` line format — it currently just hardcodes `ang2=0.0, ang3=0.0,
a_vert=a_hmax`. Once `NestedStructure` carries real 3D fields, this becomes a matter of
populating those fields from the model instead of hardcoding them — the lowest-cost part
of this whole plan, and a nice validation that the target format was already
future-proofed for exactly this.

**Surfer `.GRD` export is explicitly out of scope** — it is a genuinely 2D-only file
format (not a codebase limitation), unrelated to grid visualization being deferred; there
is no 3D Surfer grid to export to in the first place.

## Explicitly Out of Scope (this plan)

- 3D grid/voxel visualization (own future design pass — `Grid2D`→`PixelMapWidget` is
  currently the only rendering paradigm in this app, and a 3D equivalent is a genuine
  open design question, not an extension of the existing one)
- Free-rotation 3D anisotropic auto-fit (no clean unconstrained-optimizer analogue to
  2D's `cos2θ/sin2θ` trick for three simultaneous rotation angles — research-grade,
  deferred)
- 3D polygonal declustering (needs a new dependency; GEOS is a hard 2D wall)
- Surfer `.GRD` 3D export (format itself doesn't support it)

## Testing Strategy

Every new 3D code path needs a hand-derivable or independently-verifiable ground-truth
test, matching this codebase's established standard (e.g. Plan 11's hand-verified 2D
rotation against `setrot.f`, Plan 17's independently-re-derived-by-three-different-people
declustering geometry). In particular: the 3D rotation matrix construction should be
hand-verified against GSLIB's own `setrot.f` for at least one non-trivial
(ang1,ang2,ang3) combination before trusting any auto-fit test built on top of it, the
same way the 2D single-angle case was verified during Plan 11.

Every existing 2D test must be re-run and confirmed unchanged (not just "still passing"
— unchanged expected values) as part of every task in this plan's implementation, since
default-parameter reduction to exact 2D behavior is a correctness claim, not an
assumption.
