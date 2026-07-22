// VarioWinReborn/src/core/vw_types/include/vw/types/grid2d.hpp
#pragma once

#include <cstddef>
#include <limits>
#include <stdexcept>
#include <vector>

namespace vw {

class Grid2D {
public:
    Grid2D() = default;
    Grid2D(std::size_t nx, std::size_t ny, double xmin, double ymin,
           double xsize, double ysize);

    std::size_t nx() const { return nx_; }
    std::size_t ny() const { return ny_; }
    double xmin() const { return xmin_; }
    double ymin() const { return ymin_; }
    double xsize() const { return xsize_; }
    double ysize() const { return ysize_; }

    // Throws std::out_of_range if ix >= nx() or iy >= ny().
    double at(std::size_t ix, std::size_t iy) const;
    void set(std::size_t ix, std::size_t iy, double value);

    // Surfer DSAA ASCII grid's documented sentinel for a blank/no-data cell.
    static constexpr double blankValue() { return 1.70141e38; }

private:
    std::size_t index(std::size_t ix, std::size_t iy) const;

    std::size_t nx_ = 0;
    std::size_t ny_ = 0;
    double xmin_ = 0.0;
    double ymin_ = 0.0;
    double xsize_ = 0.0;
    double ysize_ = 0.0;
    std::vector<double> values_;
};

} // namespace vw
