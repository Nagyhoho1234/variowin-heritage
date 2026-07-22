// VarioWinReborn/src/core/vw_model/include/vw/model/auto_fit.hpp
#pragma once

#include <vector>

#include "vw/types/experimental_variogram.hpp"
#include "vw/types/variogram_model.hpp"

namespace vw::model {

struct FitStructureSpec {
    vw::ModelType type;
    double initialSill;
    double initialRange;
};

struct AutoFitParams {
    double initialNugget = 0.0;
    std::vector<FitStructureSpec> structures;
    // Only experimental lags with meanDistance <= maxLag are used; <= 0 means
    // no limit (use every lag with pairCount > 0).
    double maxLag = 0.0;
    int maxIterations = 200;
};

struct AutoFitResult {
    vw::VariogramModel model;
    double finalCost = 0.0; // weighted sum-of-squared-residuals / 2 at the final iterate
    int iterations = 0;
    bool converged = false; // false just means "ran to maxIterations without a tiny final step",
                             // not that the result is unusable -- callers can use model regardless
};

// Fits nugget + each structure's (sill, range) via Levenberg-Marquardt, all
// simultaneously ("global" fit), against experimental's lags (filtered by
// maxLag), weighted by pairCount. Structure TYPES come from params.structures
// and are not themselves fit. Throws std::invalid_argument if
// params.structures is empty, or if fewer usable experimental lags exist
// than free parameters (1 + 2*structures.size()).
AutoFitResult autoFitUnivariate(const vw::DirectionalVariogram& experimental,
                                 const AutoFitParams& params);

} // namespace vw::model
