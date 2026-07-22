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
// integer, and for a NON-tie s (fractional part != 0.5) floor(s + 0.5)
// ("round half up") gives that unambiguously. Ties need special handling:
// computeVariogramSurface bins both (dx,dy) and its negation (-dx,-dy) for
// every pair, and the two axis offsets for a negated lag satisfy the exact
// identity s(-h) = (gridSize-1) - s(h). Writing c = gridSize-1 (always an
// integer), the two must round to indices that sum to c for the surface to
// stay point-symmetric, i.e. round(s) + round(c-s) == c. That holds for
// every non-tie s automatically, but AT a tie (s = k+0.5) round-half-up
// always rounds toward +infinity regardless of which side of the grid's
// center (c/2) s is on -- so round(k+0.5)=k+1 while its mirror c-s is ALSO
// pushed toward +infinity by the same rule instead of being pushed the
// opposite way, breaking the identity. The fix used below only changes tie
// handling: round away from the grid's center (c/2) instead of always up,
// which restores round(s) + round(c-s) == c at ties too, while leaving
// every non-tie s (including every value in matchesHandTracedValues, which
// contains no exact half-cell ties) identical to plain nearest-rounding.
// Verified against the gridSize=5 four-point dataset in
// surfaceIsPointSymmetric, whose C-D pair has dy=-15 (s=0.5, an exact tie
// with cellSize=10) and previously landed off-by-one from its mirror cell.
// Returns -1 if h falls outside the grid's extent for that axis.
int cellIndexForOffset(double h, double halfExtent, double cellSize, int gridSize) {
    const double s = (h + halfExtent) / cellSize;
    const double c = static_cast<double>(gridSize - 1);
    const double frac = s - std::floor(s);
    int idx;
    if (std::abs(frac - 0.5) < 1e-9) {
        // Exact tie: round away from the grid's center so the mirrored
        // offset (c - s, also an exact tie) rounds the opposite way.
        idx = (s < c / 2.0) ? static_cast<int>(std::floor(s)) : static_cast<int>(std::ceil(s));
    } else {
        idx = static_cast<int>(std::floor(s + 0.5));
    }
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

    auto accumulate = [&](double dx, double dy, double weight, double diffSq) {
        const int ix = cellIndexForOffset(dx, params.halfExtent, cellSize, params.gridSize);
        const int iy = cellIndexForOffset(dy, params.halfExtent, cellSize, params.gridSize);
        if (ix < 0 || iy < 0) {
            return;
        }
        const std::size_t idx = static_cast<std::size_t>(iy) * n + static_cast<std::size_t>(ix);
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

            accumulate(dx, dy, weight, diffSq);
            accumulate(-dx, -dy, weight, diffSq);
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
