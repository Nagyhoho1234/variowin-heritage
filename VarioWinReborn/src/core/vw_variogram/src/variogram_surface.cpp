// VarioWinReborn/src/core/vw_variogram/src/variogram_surface.cpp
#include "vw/variogram/variogram_surface.hpp"

#include <cmath>
#include <stdexcept>
#include <vector>

namespace vw::variogram {

namespace {

// Cell centers are at -halfExtent, -halfExtent+cellSize, ..., +halfExtent
// (node-centered, matching Grid2D's own convention), so each cell covers
// [center-cellSize/2, center+cellSize/2) -- binning to the NEAREST center
// needs an offset of half a cell before rounding down to an index; without
// it, values bin against cell EDGES aligned at -halfExtent instead of cell
// centers, shifting every result by half a cell (a real bug an external
// review caught before this code was ever run: verify against the plan's
// own hand-traced values in Step 1's test before trusting any change here).
//
// s = (h + halfExtent) / cellSize is h's position in cell-size units from
// the grid's low edge; the nearest-cell index is s rounded to the nearest
// integer, and floor(s + 0.5) ("round half up") gives that unambiguously,
// including at exact ties (s = k+0.5). Earlier versions of this function
// tried to independently round both (dx,dy) and its negation (-dx,-dy) here,
// which meant ties needed special-case handling to keep the two results
// summing to gridSize-1 (see below) -- but that tie logic was itself broken
// exactly at the grid's center tie (s = c/2), where both a lag and its
// negation are ties and round the SAME way instead of oppositely. Plain
// rounding is safe now because the caller (computeVariogramSurface) no
// longer independently re-bins the negated offset at all: it rounds
// (dx,dy) once and derives the mirror cell's index directly as
// (gridSize-1-ix, gridSize-1-iy), which sums to gridSize-1 by construction
// for every ix/iy in [0, gridSize), tie or not. This function's only job is
// to bin ONE offset to its nearest cell.
// Returns -1 if h falls outside the grid's extent for that axis.
int cellIndexForOffset(double h, double halfExtent, double cellSize, int gridSize) {
    const double s = (h + halfExtent) / cellSize;
    const int idx = static_cast<int>(std::floor(s + 0.5));
    if (idx < 0 || idx >= gridSize) {
        return -1;
    }
    return idx;
}

} // namespace

vw::Grid2D computeVariogramSurface(const Dataset& dataset, int variableIndex,
                                    const SurfaceComputeParams& params) {
    if (params.gridSize < 2 || params.halfExtent <= 0.0) {
        throw std::invalid_argument(
            "computeVariogramSurface: gridSize must be >= 2 and halfExtent must be > 0");
    }

    const auto n = static_cast<std::size_t>(params.gridSize);
    const double cellSize = (2.0 * params.halfExtent) / static_cast<double>(params.gridSize - 1);
    vw::Grid2D grid(n, n, -params.halfExtent, -params.halfExtent, cellSize, cellSize);

    std::vector<double> sumWSq(n * n, 0.0);
    std::vector<double> sumW(n * n, 0.0);
    std::vector<std::size_t> count(n * n, 0);

    const auto& points = dataset.points();
    const auto vi = static_cast<std::size_t>(variableIndex);

    auto accumulateAt = [&](std::size_t ix, std::size_t iy, double weight, double diffSq) {
        const std::size_t idx = iy * n + ix;
        sumWSq[idx] += weight * diffSq;
        sumW[idx] += weight;
        count[idx] += 1;
    };

    for (std::size_t i = 0; i < points.size(); ++i) {
        for (std::size_t j = i + 1; j < points.size(); ++j) {
            const double dx = points[j].x - points[i].x;
            const double dy = points[j].y - points[i].y;
            const double diff = points[i].values[vi] - points[j].values[vi];
            const double diffSq = diff * diff;
            const double weight = points[i].weight * points[j].weight;

            // Bin (dx,dy) once, then derive the mirror cell for its
            // negation (-dx,-dy) by index reflection rather than
            // independently re-binning it: reflecting guarantees
            // ix+mirrorIx == gridSize-1 (and likewise for iy) for every
            // in-range ix/iy, keeping the surface point-symmetric even at
            // grid-center ties, which independent rebinning could not.
            const int ix = cellIndexForOffset(dx, params.halfExtent, cellSize, params.gridSize);
            const int iy = cellIndexForOffset(dy, params.halfExtent, cellSize, params.gridSize);
            if (ix < 0 || iy < 0) {
                // Out of extent: matches prior behavior where an
                // out-of-range lag (and thus its negation) contributes
                // nothing.
                continue;
            }
            accumulateAt(static_cast<std::size_t>(ix), static_cast<std::size_t>(iy), weight, diffSq);

            const std::size_t mirrorIx = static_cast<std::size_t>(params.gridSize - 1 - ix);
            const std::size_t mirrorIy = static_cast<std::size_t>(params.gridSize - 1 - iy);
            accumulateAt(mirrorIx, mirrorIy, weight, diffSq);
        }
    }

    for (std::size_t iy = 0; iy < n; ++iy) {
        for (std::size_t ix = 0; ix < n; ++ix) {
            const std::size_t idx = iy * n + ix;
            if (count[idx] > 0 && sumW[idx] > 0.0) {
                grid.set(ix, iy, sumWSq[idx] / (2.0 * sumW[idx]));
            }
            // else: leave at Grid2D's default blankValue() (grid constructor
            // already initializes every cell to it).
        }
    }

    return grid;
}

} // namespace vw::variogram
