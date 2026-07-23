# VarioWin Heritage

A modern, dual-platform (Windows/Linux) reimplementation of **VarioWin** — the classic
1996 Windows 3.1 tool for 2D spatial continuity analysis by Yvan Pannatier — built with
C++20 and Qt6.

VarioWin was distributed as freeware alongside the book *"VARIOWIN: Software for Spatial
Data Analysis in 2D"* (Pannatier, Springer-Verlag, 1996, ISBN 0-387-94679-9), but as a
16-bit Windows 3.1 application it no longer runs on any current operating system. VarioWin
Heritage is a from-scratch, clean-room reimplementation of its methodology and workflow —
**no original source code was used**, and this project is not affiliated with or endorsed
by the original author. See [`CITATION.cff`](CITATION.cff) for how to credit both this
project and the original work it's inspired by.

## What it does

VarioWin Heritage covers the same four-stage workflow as the original — load data,
decluster, model the variogram, view the result as a grid — and extends it with
capabilities the 1996 tool never had:

**Legacy compatibility**
- Reads GeoEAS `.DAT` files and Surfer `.GRD` grids, matching the original's exact
  file formats
- Reads modern formats via GDAL: CSV, Shapefile, GeoPackage (vector), GeoTIFF (raster)

**Declustering**
- Cell declustering (GSLIB-style)
- Polygonal (Voronoi) declustering via GEOS

**Variogram computation**
- Five measures: variogram, standardized variogram, covariance, correlogram, madogram
- Multi-direction computation and side-by-side comparison
- 2D experimental variogram surfaces

**Model fitting**
- Manual nested-structure model building (nugget, spherical/exponential/Gaussian/power)
- Automatic fitting via Levenberg-Marquardt, both isotropic (single direction) and
  anisotropic (multi-direction, jointly fitting a genuine anisotropy ellipse)
- Goodness-of-fit scoring against experimental data
- Correct gradient-based convergence detection (distinguishes a genuine fit from an
  ill-conditioned optimizer stall, rather than reporting both as "converged")

**Validation**
- Leave-one-out cross-validation, built on a from-scratch ordinary kriging solver

**Data preparation**
- Log and normal-score transforms (GSLIB-convention, declustering-weight-aware)

**Interoperability**
- GSLIB parameter file export (with correct compass-azimuth angle conversion)
- GeoTIFF and JPG/PNG grid export
- Project save/load (`.vwproj`, JSON) — persists the full session: data source,
  declustering, computed variogram, and fitted model

## Building

Requires a C++20 compiler, CMake ≥3.20, Qt6, GDAL, and GEOS.

### Windows (vcpkg)

```powershell
cmake -S . -B build ^
  -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake ^
  -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64 ^
  -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

vcpkg will fetch GDAL and GEOS automatically via the manifest in
`VarioWinReborn/vcpkg.json`. Point `CMAKE_PREFIX_PATH` at your local Qt6 installation.

### Linux

```bash
sudo apt install qt6-base-dev libgeos-dev libgdal-dev cmake ninja-build
cmake -S . -B build-linux -G Ninja
cmake --build build-linux -j$(nproc)
cd build-linux && ctest --output-on-failure
```

Both platforms are verified with the same test suite (29 test executables) before every
change is merged.

## Status

Source-buildable and fully tested on both platforms. Binary installers (Windows
installer, Linux AppImage/DEB) are not yet packaged — build from source for now.

## Project layout

```
VarioWinReborn/
  src/core/           # Pure C++ libraries: geometry, model fitting, variogram computation,
                       # transforms, shared types — no Qt dependency
  src/gui/             # Qt6 widgets: MainWindow + four tabs (Data, Variogram, Model, Grid)
  src/io/               # File I/O: legacy GeoEAS/Surfer, GSLIB export, GDAL vector/raster
  tests/                # QtTest-based test suite, one file per module/widget
docs/superpowers/      # Design specs and implementation plans for every feature
```

## Citing

If you use this software, please cite it — see [`CITATION.cff`](CITATION.cff) for the
full reference, and please also cite the original VarioWin book (Pannatier, 1996) whose
methodology this project reimplements.

## License

MIT — see [`LICENSE`](LICENSE).
