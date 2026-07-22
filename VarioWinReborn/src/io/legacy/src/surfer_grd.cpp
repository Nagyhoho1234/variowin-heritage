// VarioWinReborn/src/io/legacy/src/surfer_grd.cpp
#include "vw/io/legacy/surfer_grd.hpp"

#include <algorithm>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace vw::io {

vw::Grid2D readSurferGrd(const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        throw std::runtime_error("readSurferGrd: could not open file: " + path);
    }

    std::string tag;
    in >> tag;
    if (tag != "DSAA") {
        throw std::runtime_error("readSurferGrd: missing DSAA header: " + path);
    }

    std::size_t nx = 0, ny = 0;
    double xlo = 0, xhi = 0, ylo = 0, yhi = 0, zlo = 0, zhi = 0;
    if (!(in >> nx >> ny) || !(in >> xlo >> xhi) || !(in >> ylo >> yhi) ||
        !(in >> zlo >> zhi)) {
        throw std::runtime_error("readSurferGrd: malformed header: " + path);
    }
    if (nx < 2 || ny < 2) {
        throw std::runtime_error("readSurferGrd: nx/ny must be >= 2: " + path);
    }

    const double xsize = (xhi - xlo) / static_cast<double>(nx - 1);
    const double ysize = (yhi - ylo) / static_cast<double>(ny - 1);
    vw::Grid2D grid(nx, ny, xlo, ylo, xsize, ysize);

    for (std::size_t iy = 0; iy < ny; ++iy) {
        for (std::size_t ix = 0; ix < nx; ++ix) {
            double value = 0.0;
            if (!(in >> value)) {
                throw std::runtime_error(
                    "readSurferGrd: not enough data values (row " +
                    std::to_string(iy) + "): " + path);
            }
            grid.set(ix, iy, value);
        }
    }

    return grid;
}

void writeSurferGrd(const std::string& path, const vw::Grid2D& grid) {
    std::ofstream out(path);
    if (!out) {
        throw std::runtime_error("writeSurferGrd: could not open file for writing: " + path);
    }

    double zlo = std::numeric_limits<double>::max();
    double zhi = std::numeric_limits<double>::lowest();
    bool any = false;
    for (std::size_t iy = 0; iy < grid.ny(); ++iy) {
        for (std::size_t ix = 0; ix < grid.nx(); ++ix) {
            const double v = grid.at(ix, iy);
            if (v == vw::Grid2D::blankValue()) {
                continue;
            }
            any = true;
            zlo = std::min(zlo, v);
            zhi = std::max(zhi, v);
        }
    }
    if (!any) {
        zlo = 0.0;
        zhi = 0.0;
    }

    const double xhi = grid.xmin() + grid.xsize() * static_cast<double>(grid.nx() - 1);
    const double yhi = grid.ymin() + grid.ysize() * static_cast<double>(grid.ny() - 1);

    out << "DSAA\n";
    out << grid.nx() << " " << grid.ny() << "\n";
    out << grid.xmin() << " " << xhi << "\n";
    out << grid.ymin() << " " << yhi << "\n";
    out << zlo << " " << zhi << "\n";

    for (std::size_t iy = 0; iy < grid.ny(); ++iy) {
        for (std::size_t ix = 0; ix < grid.nx(); ++ix) {
            out << grid.at(ix, iy);
            out << (ix + 1 < grid.nx() ? ' ' : '\n');
        }
    }

    if (!out) {
        throw std::runtime_error("writeSurferGrd: write failed: " + path);
    }
}

} // namespace vw::io
