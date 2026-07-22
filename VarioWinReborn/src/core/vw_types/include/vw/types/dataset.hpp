// VarioWinReborn/src/core/vw_types/include/vw/types/dataset.hpp
#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

namespace vw {

struct DataPoint {
    double x = 0.0;
    double y = 0.0;
    std::vector<double> values;
    double weight = 1.0;
};

class Dataset {
public:
    Dataset() = default;
    Dataset(std::vector<std::string> variableNames, std::vector<DataPoint> points);

    const std::vector<std::string>& variableNames() const { return variableNames_; }
    const std::vector<DataPoint>& points() const { return points_; }
    std::vector<DataPoint>& points() { return points_; }

    std::size_t variableCount() const { return variableNames_.size(); }
    std::size_t pointCount() const { return points_.size(); }

    // Throws std::invalid_argument if weights.size() != pointCount().
    void setWeights(const std::vector<double>& weights);

private:
    std::vector<std::string> variableNames_;
    std::vector<DataPoint> points_;
};

} // namespace vw
