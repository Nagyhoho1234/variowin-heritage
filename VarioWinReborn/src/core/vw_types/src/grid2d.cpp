// VarioWinReborn/src/core/vw_types/src/grid2d.cpp
#include "vw/types/grid2d.hpp"

namespace vw {

Grid2D::Grid2D(std::size_t nx, std::size_t ny, double xmin, double ymin,
               double xsize, double ysize)
    : nx_(nx), ny_(ny), xmin_(xmin), ymin_(ymin), xsize_(xsize), ysize_(ysize),
      values_(nx * ny, blankValue()) {}

std::size_t Grid2D::index(std::size_t ix, std::size_t iy) const {
    if (ix >= nx_ || iy >= ny_) {
        throw std::out_of_range("Grid2D: index out of range");
    }
    return iy * nx_ + ix;
}

double Grid2D::at(std::size_t ix, std::size_t iy) const {
    return values_[index(ix, iy)];
}

void Grid2D::set(std::size_t ix, std::size_t iy, double value) {
    values_[index(ix, iy)] = value;
}

} // namespace vw
