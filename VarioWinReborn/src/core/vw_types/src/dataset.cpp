// VarioWinReborn/src/core/vw_types/src/dataset.cpp
#include "vw/types/dataset.hpp"

namespace vw {

namespace {

bool pointsAreHomogeneousDimensionality(const std::vector<DataPoint>& points) {
    if (points.empty()) {
        return true;
    }
    const bool firstHasZ = points.front().z.has_value();
    for (const auto& p : points) {
        if (p.z.has_value() != firstHasZ) {
            return false;
        }
    }
    return true;
}

} // namespace

Dataset::Dataset(std::vector<std::string> variableNames, std::vector<DataPoint> points)
    : variableNames_(std::move(variableNames)), points_(std::move(points)) {
    if (!pointsAreHomogeneousDimensionality(points_)) {
        throw std::invalid_argument(
            "Dataset: mixed 2D/3D points not allowed -- every point must have z set, or none "
            "of them (found a mix)");
    }
}

bool Dataset::is3D() const {
    return !points_.empty() && points_.front().z.has_value();
}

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
