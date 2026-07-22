// VarioWinReborn/src/core/vw_types/include/vw/types/experimental_variogram.hpp
#pragma once

#include <cstddef>
#include <vector>

namespace vw {

struct VariogramLagBin {
    std::size_t pairCount = 0;
    double meanDistance = 0.0;
    double variogramValue = 0.0;
};

struct DirectionalVariogram {
    // Math convention: 0 = East (+X), increasing counterclockwise.
    double directionDeg = 0.0;
    std::vector<VariogramLagBin> lags;
};

class ExperimentalVariogram {
public:
    ExperimentalVariogram() = default;
    explicit ExperimentalVariogram(std::vector<DirectionalVariogram> directions);

    const std::vector<DirectionalVariogram>& directions() const { return directions_; }
    void addDirection(DirectionalVariogram direction);

private:
    std::vector<DirectionalVariogram> directions_;
};

} // namespace vw
