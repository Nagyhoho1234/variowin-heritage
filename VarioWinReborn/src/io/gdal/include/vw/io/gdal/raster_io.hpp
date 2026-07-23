// VarioWinReborn/src/io/gdal/include/vw/io/gdal/raster_io.hpp
#pragma once

#include <string>

#include "vw/types/grid2d.hpp"

namespace vw::io::gdal {

// Reads a single-band GeoTIFF into a Grid2D. The raster's NoData value (or
// Grid2D::blankValue() if none is set) maps to Grid2D::blankValue() cells.
// Throws std::runtime_error on open/read failure.
vw::Grid2D readGeoTiff(const std::string& path);

// Writes a Grid2D as a single-band Float64 GeoTIFF, with
// Grid2D::blankValue() cells written as the raster's NoData value.
void writeGeoTiff(const std::string& path, const vw::Grid2D& grid);

} // namespace vw::io::gdal
