// VarioWinReborn/src/core/vw_types/include/vw/types/grid_rasterize.hpp
#pragma once

#include "vw/types/grid2d.hpp"
#include "vw/types/variogram_model.hpp"

namespace vw {

// Rasterizes an isotropic VariogramModel into a square grid of variogram
// surface values, centered at h=(0,0), covering [-halfExtent, halfExtent] in
// both axes. Cell (ix,iy)'s value is model.evaluate(distance from the grid
// origin to that cell's center). Since VariogramModel::evaluate() is
// isotropic-only, contours are circular, not elliptical.
// Throws std::invalid_argument if gridSize < 2 or halfExtent <= 0.
Grid2D rasterizeModelToGrid(const VariogramModel& model, double halfExtent, int gridSize);

} // namespace vw
