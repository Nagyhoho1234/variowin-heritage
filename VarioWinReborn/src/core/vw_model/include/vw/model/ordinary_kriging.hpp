// VarioWinReborn/src/core/vw_model/include/vw/model/ordinary_kriging.hpp
#pragma once

#include <vector>

#include "vw/types/dataset.hpp"
#include "vw/types/variogram_model.hpp"

namespace vw::model {

struct KrigingResult {
    double estimate = 0.0;
    double variance = 0.0;
};

// Ordinary kriging point estimate at (targetX, targetY), using every point in
// `neighbors` (brute-force -- no search-neighborhood filtering) and
// semivariances from `model` via VariogramModel::evaluate(dx, dy) (the
// anisotropy-aware overload from Plan 11, so an anisotropic fitted model is
// honored correctly, not silently downgraded to isotropic). variableIndex
// selects which value in each DataPoint::values is estimated.
// DataPoint::weight (declustering weight) is NOT used -- ordinary kriging
// solves its own weights from the variogram model and point geometry alone,
// per standard OK theory; declustering weights only affect experimental
// variogram estimation (vw::variogram::computeExperimentalVariogram), not
// kriging.
//
// Uses the semivariance-direct matrix formulation (not the covariance-form
// conversion), required for correctness because ModelType::Power structures
// are unbounded (no finite total sill) -- see the design doc's "Kriging
// math" section for the full derivation and formulation-choice rationale.
//
// Throws std::invalid_argument if neighbors.empty(). Throws
// std::runtime_error if the kriging system is numerically singular (e.g. two
// neighbors at the exact same location) -- same failure convention as
// vw::model::autoFitUnivariate's internal Gaussian-elimination solver.
KrigingResult ordinaryKrigingEstimate(const std::vector<vw::DataPoint>& neighbors,
                                       int variableIndex, double targetX, double targetY,
                                       const vw::VariogramModel& model);

} // namespace vw::model
