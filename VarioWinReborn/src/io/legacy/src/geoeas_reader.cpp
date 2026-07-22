// VarioWinReborn/src/io/legacy/src/geoeas_reader.cpp
#include "vw/io/legacy/geoeas_reader.hpp"

#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace vw::io {

namespace {

std::string trimTrailing(std::string s) {
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n')) {
        s.pop_back();
    }
    return s;
}

bool isBlank(const std::string& s) {
    for (char c : s) {
        if (!std::isspace(static_cast<unsigned char>(c))) {
            return false;
        }
    }
    return true;
}

} // namespace

GeoEasTable readGeoEas(const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        throw std::runtime_error("readGeoEas: could not open file: " + path);
    }

    GeoEasTable table;
    std::string line;

    if (!std::getline(in, line)) {
        throw std::runtime_error("readGeoEas: file is empty: " + path);
    }
    table.title = trimTrailing(line);

    if (!std::getline(in, line)) {
        throw std::runtime_error("readGeoEas: missing variable-count line: " + path);
    }
    line = trimTrailing(line);
    int varCount = 0;
    try {
        varCount = std::stoi(line);
    } catch (const std::exception&) {
        throw std::runtime_error(
            "readGeoEas: variable-count line is not an integer ('" + line + "'): " + path);
    }
    if (varCount <= 0) {
        throw std::runtime_error("readGeoEas: variable count must be positive: " + path);
    }

    table.variableNames.reserve(static_cast<std::size_t>(varCount));
    for (int i = 0; i < varCount; ++i) {
        if (!std::getline(in, line)) {
            throw std::runtime_error("readGeoEas: missing variable name line " +
                                      std::to_string(i + 1) + ": " + path);
        }
        table.variableNames.push_back(trimTrailing(line));
    }

    while (std::getline(in, line)) {
        line = trimTrailing(line);
        if (isBlank(line)) {
            continue;
        }
        std::istringstream tokens(line);
        std::vector<double> row;
        row.reserve(static_cast<std::size_t>(varCount));
        double value = 0.0;
        while (tokens >> value) {
            row.push_back(value);
        }
        if (row.size() != static_cast<std::size_t>(varCount)) {
            throw std::runtime_error(
                "readGeoEas: data row has " + std::to_string(row.size()) +
                " values, expected " + std::to_string(varCount) + ": " + path +
                " (line: '" + line + "')");
        }
        table.rows.push_back(std::move(row));
    }

    return table;
}

} // namespace vw::io
