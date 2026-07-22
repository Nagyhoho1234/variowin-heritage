// VarioWinReborn/src/core/vw_types/src/dataset.cpp
#include "vw/types/dataset.hpp"

namespace vw {

Dataset::Dataset(std::vector<std::string> variableNames, std::vector<DataPoint> points)
    : variableNames_(std::move(variableNames)), points_(std::move(points)) {}

void Dataset::setWeights(const std::vector<double>& weights) {
    if (weights.size() != points_.size()) {
        throw std::invalid_argument(
            "Dataset::setWeights: weights.size() must equal pointCount()");
    }
    for (std::size_t i = 0; i < points_.size(); ++i) {
        points_[i].weight = weights[i];
    }
}

} // namespace vw
