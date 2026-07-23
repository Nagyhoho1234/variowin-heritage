# Changelog

## v0.1.0 — Initial public release

First public release. Dual-platform (Windows/Linux) C++20/Qt6 reimplementation of
VarioWin, source-buildable and fully tested (29 test executables on both platforms).

**Legacy compatibility**
- GeoEAS `.DAT` reader, Surfer `.GRD` reader/writer

**Modern I/O**
- GDAL-based vector I/O (CSV, Shapefile, GeoPackage) with an interactive field picker
  when a source has multiple numeric attributes
- GDAL-based GeoTIFF raster I/O
- GSLIB parameter file export (with correct compass-azimuth angle conversion)
- JPG/PNG grid export

**Declustering**
- Cell declustering
- Polygonal (Voronoi) declustering via GEOS

**Variogram**
- Five measures: variogram, standardized variogram, covariance, correlogram, madogram
- Multi-direction computation, comparison, and 2D experimental variogram surfaces

**Model fitting**
- Manual nested-structure model building (nugget, spherical, exponential, Gaussian, power)
- Automatic fitting via Levenberg-Marquardt: isotropic (single-direction) and anisotropic
  (multi-direction, joint minor-range/angle estimation), with a gradient-norm convergence
  criterion that correctly distinguishes genuine convergence from an ill-conditioned
  optimizer stall
- Goodness-of-fit scoring

**Validation**
- Leave-one-out cross-validation, built on a from-scratch ordinary kriging solver

**Data preparation**
- Log and normal-score data transforms, declustering-weight-aware

**Project management**
- Save/load full sessions to `.vwproj` (JSON): data source, declustering, computed
  variogram, and fitted model

**Not yet included**
- Packaged binary installers (Windows installer, Linux AppImage/DEB) — build from source
- Cross-variogram / cokriging for multivariate datasets
