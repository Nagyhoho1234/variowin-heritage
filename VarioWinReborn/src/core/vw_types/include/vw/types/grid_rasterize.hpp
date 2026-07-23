// VarioWinReborn/src/core/vw_types/include/vw/types/grid_rasterize.hpp
#pragma once

#include "vw/types/grid2d.hpp"
#include "vw/types/variogram_model.hpp"

namespace vw {

// Rasterizes a VariogramModel into a square grid of variogram surface
// values, centered at (dx,dy)=(0,0), covering [-halfExtent, halfExtent] in
// both axes. Cell (ix,iy)'s value is model.evaluate(dx, dy), where (dx,dy)
// is the offset from the grid origin to that cell's center. This uses the
// anisotropic overload, so each structure's own rangeMajor/rangeMinor/
// angleDeg are honored: the surface is elliptical when a structure has
// geometric anisotropy, and reduces to the isotropic circular case when
// rangeMinor == rangeMajor for every structure.
// Throws std::invalid_argument if gridSize < 2 or halfExtent <= 0.
Grid2D rasterizeModelToGrid(const VariogramModel& model, double halfExtent, int gridSize);

} // namespace vw
