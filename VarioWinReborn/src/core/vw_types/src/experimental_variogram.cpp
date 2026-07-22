// VarioWinReborn/src/core/vw_types/src/experimental_variogram.cpp
#include "vw/types/experimental_variogram.hpp"
#include <utility>

namespace vw {

ExperimentalVariogram::ExperimentalVariogram(std::vector<DirectionalVariogram> directions)
    : directions_(std::move(directions)) {}

void ExperimentalVariogram::addDirection(DirectionalVariogram direction) {
    directions_.push_back(std::move(direction));
}

} // namespace vw
