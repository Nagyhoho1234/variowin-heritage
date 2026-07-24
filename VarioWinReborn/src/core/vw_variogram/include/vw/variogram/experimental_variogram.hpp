// VarioWinReborn/src/core/vw_variogram/include/vw/variogram/experimental_variogram.hpp
#pragma once

#include <optional>
#include <vector>

#include "vw/types/dataset.hpp"
#include "vw/types/experimental_variogram.hpp"

namespace vw::variogram {

struct DirectionalParams {
    // Math convention: 0 = East (+X), increasing counterclockwise.
    double directionDeg = 0.0;
    double angleToleranceDeg = 22.5;
    // Unset (default) means this is a 2D direction (existing behavior,
    // existing math, byte-identical). When set, the dataset queried with
    // this direction must be 3D (Dataset::is3D()); a 3D dataset queried
    // with a direction that leaves this unset is also rejected (see
    // computeExperimentalVariogram's doc comment below) -- "which vertical
    // slice" would otherwise be ambiguous rather than defaulting to
    // something implicit.
    std::optional<double> dipDeg = std::nullopt;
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
//
// Dimensionality: dataset.is3D() selects between two completely separate
// code paths -- 2D (existing, unchanged) or 3D (new). Throws
// std::invalid_argument if any direction's dipDeg presence disagrees with
// dataset.is3D(): a 3D dataset requires EVERY direction to have dipDeg set,
// and a 2D dataset requires NONE of them to. Mixing is not allowed --
// "which vertical slice" would be ambiguous for a 2D-only direction against
// 3D data, and a dip angle is meaningless against 2D data.
vw::ExperimentalVariogram computeExperimentalVariogram(const Dataset& dataset,
                                                         int variableIndex,
                                                         const ComputeParams& params);

} // namespace vw::variogram
