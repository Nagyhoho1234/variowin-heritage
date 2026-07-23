// VarioWinReborn/src/core/vw_model/include/vw/model/cross_validation.hpp
#pragma once

#include <vector>

#include "vw/types/dataset.hpp"
#include "vw/types/variogram_model.hpp"

namespace vw::model {

struct CrossValidationPointResult {
    double x = 0.0;
    double y = 0.0;
    double actual = 0.0;
    double estimate = 0.0;
    double error = 0.0;             // estimate - actual
    double krigingVariance = 0.0;
    double standardizedError = 0.0; // error / sqrt(krigingVariance); 0.0 if !ok
    bool ok = false;                // false if this point's OK system was singular (e.g. a
                                     // duplicate/coincident neighbor location) -- excluded from
                                     // summary statistics below, but still listed here
};

struct CrossValidationSummary {
    int pointCount = 0;    // total points in the dataset
    int successCount = 0;  // points where ok == true (used for every statistic below)
    double meanError = 0.0;
    double meanSquaredError = 0.0;
    double meanStandardizedError = 0.0;
    double stdDevStandardizedError = 0.0; // sample stddev (successCount-1 denominator); 0.0 if
                                           // successCount < 2. Ideally near 1.0 for a
                                           // well-calibrated model (meanStandardizedError near 0.0).
};

struct CrossValidationResult {
    std::vector<CrossValidationPointResult> points; // same order as dataset.points()
    CrossValidationSummary summary;
};

// Leave-one-out cross-validation: for each point in `dataset`, removes it,
// estimates its value via ordinaryKrigingEstimate from every other point
// using `model` (brute-force, no search-neighborhood filtering), and records
// per-point error statistics. variableIndex selects which value in each
// DataPoint::values is validated (Project always uses 0 today). A single
// point whose kriging system is singular (e.g. a duplicate/coincident
// location among its remaining neighbors) is marked ok=false and excluded
// from summary statistics, not allowed to abort the whole run. Throws
// std::invalid_argument if dataset.pointCount() < 2 (need at least one
// neighbor remaining after removing the target point).
CrossValidationResult leaveOneOutCrossValidate(const vw::Dataset& dataset, int variableIndex,
                                                const vw::VariogramModel& model);

} // namespace vw::model
