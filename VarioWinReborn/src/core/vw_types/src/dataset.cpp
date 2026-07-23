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
    if (points_.empty()) {
        return false;
    }
    // Re-scan every point (same check the constructor performs) rather than
    // trusting points_.front() alone: the mutable points() accessor lets
    // callers violate homogeneity after construction, and per this
    // codebase's convention (see the constructor above) a broken
    // homogeneity invariant is reported by throwing std::invalid_argument,
    // not by silently returning a stale/majority answer.
    if (!pointsAreHomogeneousDimensionality(points_)) {
        throw std::invalid_argument(
            "Dataset::is3D: mixed 2D/3D points detected -- dataset homogeneity invariant was "
            "violated after construction (e.g. via points() mutation)");
    }
    return points_.front().z.has_value();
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
