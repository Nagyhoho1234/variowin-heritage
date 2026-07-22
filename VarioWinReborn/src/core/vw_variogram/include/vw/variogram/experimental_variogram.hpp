// VarioWinReborn/src/core/vw_variogram/include/vw/variogram/experimental_variogram.hpp
#pragma once

#include <vector>

#include "vw/types/dataset.hpp"
#include "vw/types/experimental_variogram.hpp"

namespace vw::variogram {

struct DirectionalParams {
    // Math convention: 0 = East (+X), increasing counterclockwise.
    double directionDeg = 0.0;
    double angleToleranceDeg = 22.5;
};

struct ComputeParams {
    double lagSpacing = 0.0;
    // <= 0 means "default to lagSpacing / 2", matching gamv.f's xltol default.
    double lagTolerance = -1.0;
    int numLags = 10;
    std::vector<DirectionalParams> directions;
};

// Pairs with h == 0 (coincident locations) are assigned to lag bin 0 for every
// requested direction, since direction is undefined at zero distance.
vw::ExperimentalVariogram computeExperimentalVariogram(const Dataset& dataset,
                                                         int variableIndex,
                                                         const ComputeParams& params);

} // namespace vw::variogram
