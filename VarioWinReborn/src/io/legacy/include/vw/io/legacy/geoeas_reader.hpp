// VarioWinReborn/src/io/legacy/include/vw/io/legacy/geoeas_reader.hpp
#pragma once

#include <string>
#include <vector>

namespace vw::io {

struct GeoEasTable {
    std::string title;
    std::vector<std::string> variableNames;
    std::vector<std::vector<double>> rows;
};

// Throws std::runtime_error (with a message identifying the file path and the
// specific problem) if the file can't be opened, the variable-count line isn't
// a valid integer, or any data row doesn't have exactly variableNames.size()
// whitespace-separated numeric tokens.
GeoEasTable readGeoEas(const std::string& path);

} // namespace vw::io
