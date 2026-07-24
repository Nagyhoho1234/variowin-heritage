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

// PLACEHOLDER: no data-driven kriged grid/map exists anywhere in this app today (2D or 3D) --
// ordinaryKrigingEstimate above is only ever called point-by-point, by leaveOneOutCrossValidate.
// A "krig the dataset onto a regular grid" feature (dimension-agnostic
// ordinaryKrigingEstimate3D + krigGrid/krigGrid3D driver + a new Grid3D type + a "Kriged Map"
// panel in GridTabWidget) is designed in
// docs/superpowers/specs/2026-07-24-kriged-grid-design.md, but implementation is intentionally
// deferred here: the user is building this from a different angle (a from-scratch GSLIB port to
// C++ using polymorphism) in a separate effort. Do not implement this function/feature from the
// design spec above without checking with the user first -- it may be superseded by that other
// port.

} // namespace vw::model
