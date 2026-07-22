// VarioWinReborn/src/core/vw_types/src/grid_rasterize.cpp
#include "vw/types/grid_rasterize.hpp"

#include <cmath>
#include <stdexcept>

namespace vw {

Grid2D rasterizeModelToGrid(const VariogramModel& model, double halfExtent, int gridSize) {
    if (gridSize < 2 || halfExtent <= 0.0) {
        throw std::invalid_argument(
            "rasterizeModelToGrid: gridSize must be >= 2 and halfExtent must be > 0");
    }

    const auto n = static_cast<std::size_t>(gridSize);
    const double size = (2.0 * halfExtent) / static_cast<double>(gridSize - 1);
    Grid2D grid(n, n, -halfExtent, -halfExtent, size, size);

    for (std::size_t iy = 0; iy < n; ++iy) {
        const double y = -halfExtent + static_cast<double>(iy) * size;
        for (std::size_t ix = 0; ix < n; ++ix) {
            const double x = -halfExtent + static_cast<double>(ix) * size;
            const double h = std::sqrt(x * x + y * y);
            grid.set(ix, iy, model.evaluate(h));
        }
    }

    return grid;
}

} // namespace vw
