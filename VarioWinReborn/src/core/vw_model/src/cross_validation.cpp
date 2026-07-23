// VarioWinReborn/src/core/vw_model/src/cross_validation.cpp
#include "vw/model/cross_validation.hpp"

#include <cmath>
#include <stdexcept>

#include "vw/model/ordinary_kriging.hpp"

namespace vw::model {

CrossValidationResult leaveOneOutCrossValidate(const vw::Dataset& dataset, int variableIndex,
                                                const vw::VariogramModel& model) {
    const auto& points = dataset.points();
    if (points.size() < 2) {
        throw std::invalid_argument(
            "leaveOneOutCrossValidate: dataset must have at least 2 points (need >= 1 "
            "neighbor remaining after removing the target point)");
    }

    CrossValidationResult result;
    result.points.reserve(points.size());

    for (std::size_t target = 0; target < points.size(); ++target) {
        std::vector<vw::DataPoint> neighbors;
        neighbors.reserve(points.size() - 1);
        for (std::size_t j = 0; j < points.size(); ++j) {
            if (j != target) {
                neighbors.push_back(points[j]);
            }
        }

        CrossValidationPointResult pointResult;
        pointResult.x = points[target].x;
        pointResult.y = points[target].y;
        pointResult.actual = points[target].values.at(static_cast<std::size_t>(variableIndex));

        try {
            const KrigingResult kriging = ordinaryKrigingEstimate(
                neighbors, variableIndex, points[target].x, points[target].y, model);
            pointResult.estimate = kriging.estimate;
            pointResult.krigingVariance = kriging.variance;
            pointResult.error = kriging.estimate - pointResult.actual;
            pointResult.standardizedError =
                (kriging.variance > 0.0) ? (pointResult.error / std::sqrt(kriging.variance)) : 0.0;
            pointResult.ok = true;
        } catch (const std::runtime_error&) {
            pointResult.ok = false;
        }

        result.points.push_back(pointResult);
    }

    result.summary.pointCount = static_cast<int>(points.size());
    int successCount = 0;
    double sumError = 0.0;
    double sumSquaredError = 0.0;
    double sumStandardizedError = 0.0;
    for (const auto& p : result.points) {
        if (!p.ok) continue;
        ++successCount;
        sumError += p.error;
        sumSquaredError += p.error * p.error;
        sumStandardizedError += p.standardizedError;
    }
    result.summary.successCount = successCount;
    if (successCount > 0) {
        result.summary.meanError = sumError / successCount;
        result.summary.meanSquaredError = sumSquaredError / successCount;
        result.summary.meanStandardizedError = sumStandardizedError / successCount;
    }
    if (successCount > 1) {
        double sumSqDevFromMean = 0.0;
        for (const auto& p : result.points) {
            if (!p.ok) continue;
            const double dev = p.standardizedError - result.summary.meanStandardizedError;
            sumSqDevFromMean += dev * dev;
        }
        result.summary.stdDevStandardizedError = std::sqrt(sumSqDevFromMean / (successCount - 1));
    }

    return result;
}

} // namespace vw::model
