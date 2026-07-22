// VarioWinReborn/src/core/vw_variogram/include/vw/variogram/variogram_surface.hpp
#pragma once

#include "vw/types/dataset.hpp"
#include "vw/types/grid2d.hpp"

namespace vw::variogram {

struct SurfaceComputeParams {
    double halfExtent = 0.0; // grid covers [-halfExtent, halfExtent] on both axes
    int gridSize = 0;        // cells per axis, must be >= 2
};

// Direct 2D lag-vector binning: cell (ix,iy) accumulates the classic
// variogram (weighted sum-of-squared-differences / 2*sum-weight) over every
// pair whose lag vector (points[j]-points[i]) OR its negation falls in that
// cell -- both directions of a pair are binned, since a lag vector and its
// opposite describe the same physical pair relationship, making the surface
// always point-symmetric about the origin. Cells with zero contributing
// pairs (including the center, h=(0,0), which real data has no exact
// zero-distance pairs to fill) are left at Grid2D::blankValue().
// Throws std::invalid_argument if gridSize < 2 or halfExtent <= 0.
vw::Grid2D computeVariogramSurface(const Dataset& dataset, int variableIndex,
                                    const SurfaceComputeParams& params);

} // namespace vw::variogram
