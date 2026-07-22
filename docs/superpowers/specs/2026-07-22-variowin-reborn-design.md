# VarioWin Reborn — Design Spec

## Background

`ZZ_Dos/VARIOWIN` and `ZZ_Dos/VARIOINStaller` contain VARIOWIN 2.2/2.21 — Yvan Pannatier's
2D geostatistics package (PhD, University of Lausanne, 1995; published with Springer, 1996;
freeware since March 1995). Four programs: PREVAR2D (data prep), VARIO2DP (experimental
variogram), MODEL (variogram model fitting), GDISPLAY (grid/surface display).

The binaries are 16-bit Windows 3.1 (NE format) executables. No source code exists anywhere
in the archive. 64-bit Windows dropped the WOW16 subsystem entirely, so these do not run on
Windows 11, and never ran natively on Mac/Linux. There is no supported emulation path being
pursued here — the decision made was to **reimplement**, not emulate.

The original binaries, installer, help files, and sample datasets (`GOSSAN.DAT`, `EXAMPLE.DAT`,
`X1.VAR`, `MODEL.GRD`, `PCA.PCF`, etc.) are preserved in this repo and doubly useful: they are
also the **ground-truth regression fixtures** for the rewrite (see Testing).

## Goal

A single modern desktop application, "VarioWin Reborn," that reproduces and extends VARIOWIN's
full workflow: load/prepare data → compute experimental variograms → fit models (manual and
auto) → compare experimental vs. modeled surfaces → export.

## Scope

**In scope (v1):**
- Single Qt6 app, 4 tabs (Data, Variogram, Model, Grid Display), office-style toolbar, shared
  project state flowing between tabs.
- Cell declustering and polygonal (Voronoi) declustering.
- Experimental variogram: cloud, h-scatterplot, directional surface; optionally
  declustering-weighted.
- Model fitting: manual (drag parameters, live overlay — preserved from the original UX),
  univariate auto-fit (per-structure or global), cross-variogram/cokriging auto-fit
  (shared-range Linear Model of Coregionalization, PSD-constrained sill matrices).
- Grid Display: experimental vs. modeled surface, side-by-side/overlay comparison.
- Export: GSLIB-format model parameters (with explicit azimuth-convention conversion),
  grids as Surfer `.GRD` / GeoTIFF, images as JPG/PNG.
- Read: legacy GeoEAS-style `.DAT`, Surfer `.GRD`; modern CSV, SHP, GeoPackage (via GDAL/OGR).
- Windows-first build; code kept portable (pure Qt6/C++20/GDAL, no Win32-only APIs) so Mac/Linux
  builds are a later CMake/CI addition, not a rewrite.

**Out of scope (v1) / Future work:**
- Simulation/estimation wizards (sgsim, sisim, kriging, etc.), using GSLIB Reborn
  (`C:\Codename_EpicFury\gslib2_opt`, which already has `sgsim` and `sisim`) as the compute
  backend, auto-generating `.par` files from the fitted model produced in Tab 3. This is the
  natural next project once v1's GSLIB export exists, not part of this spec.
- Cross-platform CI/packaging (Mac/Linux).
- `.PCF` binary format support (undocumented, would need byte-level reverse engineering;
  not required since we own our own project file format).

## Architecture

```
VarioWinReborn/
  src/core/
    vw_geometry/    — cell + polygonal (GEOS-based) declustering
    vw_variogram/   — experimental variogram: cloud, h-scatterplot, surface (weighted/unweighted)
    vw_model/       — model structures; manual-fit math; univariate auto-fit (Levenberg-Marquardt);
                       cross-variogram/cokriging auto-fit (LMC, Goulard & Voltz-style, PSD-constrained)
    vw_grid/         — grid ops; JPG/PNG/GRD/GeoTIFF export
  src/io/
    legacy/         — GeoEAS-style .DAT reader, Surfer DSAA .GRD reader/writer, .VAR writer
    modern/         — GDAL/OGR bridge: CSV, SHP, GeoPackage (vector); GeoTIFF (raster)
    gslib/          — GSLIB variogram-parameter export (model-type codes, azimuth conversion,
                       multivariate/LMC block export)
  src/gui/
    MainWindow, 4 tab widgets (Data / Variogram / Model / Grid Display), shared Project
    document model, office-style QToolBar
  tests/            — unit tests per core library, using bundled sample data as golden fixtures
  CMakeLists.txt
```

Follows the same core/io/gui split as `MyTerrsetImprovement` (Qt6 Widgets, GDAL, CMake,
CTest, CPack+windeployqt for portable packaging).

**Why this split matters for how it gets built:** `vw_geometry`, `vw_variogram`, `vw_model`,
`vw_grid`, and the `io/` parsers depend only on a small set of shared data types
(`Dataset`, `ExperimentalVariogram`, `VariogramModel`, `Grid2D`) — not on each other. Once
those shared type headers are fixed (a sequential first step), each library can be
implemented, tested, and iterated on independently. That's the intended unit of parallel
work — e.g., one agent/session on `vw_variogram`, one on `vw_model`'s cokriging fit, one on
legacy I/O, one on the GUI shell — each verifiable against bundled sample data without
waiting on the others. The implementation plan (next step, via `writing-plans`) will be
structured around these boundaries as independent tasks rather than one linear sequence.

## Components

**Tab 1 — Data**
- Load legacy `.DAT`, CSV, SHP, GeoPackage.
- Cell declustering (ported from GSLIB Reborn's `declus.f`: grid the domain at varying cell
  sizes/origin offsets, weight = 1/(points per occupied cell), averaged over offsets; cell-size
  sensitivity plot; pick min/max declustered mean).
- Polygonal declustering (Voronoi/Thiessen polygon area per point, clipped to convex
  hull/boundary; via GEOS).
- Naive vs. declustered statistics/histograms. Weights stored per-point in the shared
  `Dataset`, available (opt-in) to downstream variogram computation.

**Tab 2 — Variogram**
- Experimental variogram: cloud, h-scatterplot, directional surface. Weighted or unweighted
  (uses Tab 1's declustering weights if present).
- Pair selection linking cloud ↔ h-scatterplot ↔ surface (preserved from original).

**Tab 3 — Model**
- Manual fit: add/remove nested structures (nugget, spherical, exponential, gaussian, power),
  drag sill/range/anisotropy with live overlay — same interaction as the original MODEL.EXE.
- Univariate auto-fit: Levenberg-Marquardt within a user-selected lag range and chosen model
  type(s); triggerable per-structure or globally. Populates the same parameters manual mode
  edits, so "auto-fit then refine by hand" is the default workflow.
- Cross-variogram/cokriging auto-fit (2-variable case only): separate code path — joint fit of
  direct-1, direct-2, and cross variograms sharing structure ranges/angles (LMC), sill matrices
  constrained to positive semi-definite (Goulard & Voltz 1992-style).
- Export: GSLIB parameter format (`nst, c0` / `it, cc, ang1, ang2, ang3` / `a_hmax, a_hmin,
  a_vert`, format confirmed against `kt3d.par` in GSLIB Reborn), including model-type code
  mapping (spherical→1, exponential→2, gaussian→3, power→4) and azimuth conversion. Internal
  angle convention is standard math (0°=East/+X, counterclockwise); GSLIB uses compass azimuth
  (0°=North/+Y, clockwise, confirmed from `setrot.f`: `alpha = 90 - ang1`). Export applies
  `gslib_ang1 = (90 - math_angle_deg) mod 360`. The 0°=East reference axis is corroborated (user
  recalls this directly from using VW), matching the `.VAR` sample data's `Direction: 0` /
  `Direction: 90` pair (East, then North). What's still unconfirmed is the *rotational sense*
  between those two — clockwise or counterclockwise — since VARIOWIN.HLP's documented
  convention could not be extracted (WinHelp 3.1 compresses topic text). Must be empirically
  verified during implementation (fit a known anisotropic dataset, compare orientation against
  GSLIB output) before the conversion formula above is trusted as-is; if VW turns out to be
  clockwise-from-East instead of counterclockwise, the conversion becomes `gslib_ang1 =
  (90 + math_angle_deg) mod 360` instead.
- Cross-variogram export: same block structure repeated once per variable-pair (direct-1,
  direct-2, cross-1-2), sharing ranges/angles per structure index, differing only in `cc`.
- Grid/image export: JPG and PNG (via `QImageWriter`), same code path for both.

**Tab 4 — Grid Display**
- View grids as color-mapped pixel maps.
- Side-by-side/overlay comparison of experimental vs. modeled variogram surface (the
  original's key feature per its own changelog: *"Experimental and modeled variogram
  surfaces can now be compared on-screen"*).
- Export: Surfer `.GRD`, GeoTIFF, JPG, PNG.

## Data Flow

`Dataset` (loaded, optionally declustering-weighted)
→ `ExperimentalVariogram` (per direction; cloud/h-scatterplot/surface; weighted or not)
→ `VariogramModel` (manual / univariate auto-fit / cross-variogram auto-fit)
→ `Grid2D` (experimental surface from variogram computation; modeled surface generated from
  the fitted model)
→ Tab 4 comparison view + exports (GRD/GeoTIFF/JPG/PNG); Tab 3 GSLIB parameter export.

Editing upstream (e.g. changing declustering method in Tab 1) invalidates downstream
derived state (experimental variogram, fitted model) — consuming tabs must reflect that
rather than silently showing stale results.

## Error Handling

Validate only at boundaries:
- Malformed legacy/modern input files → actionable message in Tab 1, not a crash or silent
  partial load.
- Degenerate fits (non-convergent Levenberg-Marquardt, too few pairs at a lag) → flagged in
  Tab 3, not silently accepted.
- Cokriging fits that fail the PSD constraint → flagged with which structure/eigenvalue
  failed, never silently clipped without telling the user — this is a research tool; a
  quietly "fixed" fit is a wrong fit.

## Testing

Bundled sample data doubles as ground truth: `X1.VAR`, `GOSSAN.DAT`, `EXAMPLE.DAT`,
`MODEL.GRD` are real outputs from the original 1996 binary. Core-library unit tests regress
against these numbers directly — e.g. `vw_variogram` computing `GOSSAN.DAT`'s direction-0
variogram must reproduce `X1.VAR`'s lag-0 value (8.07702e+03) — instead of relying on
synthetic fixtures. GSLIB export is cross-checked by feeding output into GSLIB Reborn's own
programs where possible.

## Packaging

Portable Windows build: `windeployqt` + CPack, no installer, no registry writes — same
pattern as `MyTerrsetImprovement`.
