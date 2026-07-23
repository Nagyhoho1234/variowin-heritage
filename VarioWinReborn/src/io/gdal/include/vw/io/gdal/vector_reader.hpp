// VarioWinReborn/src/io/gdal/include/vw/io/gdal/vector_reader.hpp
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace vw::io::gdal {

struct VectorPoint {
    double x = 0.0;
    double y = 0.0;
    std::vector<std::pair<std::string, double>> attributes; // field name -> value
};

struct VectorTable {
    std::vector<std::string> fieldNames; // non-geometry attribute field names
    std::vector<VectorPoint> points;
};

// Reads point features from any GDAL/OGR-supported vector format (Shapefile,
// GeoPackage, or CSV with X/Y or Longitude/Latitude columns -- GDAL's OGR CSV
// driver auto-detects those specific names; arbitrary CSV column naming is
// not supported in this version). Format is auto-detected from the file by
// GDAL, not from the extension by this code. Only Point-geometry features are
// included; non-point features in a mixed-geometry layer are skipped.
// Throws std::runtime_error on open failure or if the layer has no readable
// point features.
VectorTable readVectorPoints(const std::string& path);

} // namespace vw::io::gdal
