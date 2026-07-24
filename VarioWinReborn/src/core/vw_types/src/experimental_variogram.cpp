// VarioWinReborn/src/core/vw_types/src/experimental_variogram.cpp
#include "vw/types/experimental_variogram.hpp"
#include <cmath>
#include <utility>

namespace vw {

namespace {
constexpr double kPi = 3.14159265358979323846;
}

UnitVector3 unitVectorFromAzimuthDip(double azimuthDeg, double dipDeg) {
    const double azRad = azimuthDeg * kPi / 180.0;
    const double dipRad = dipDeg * kPi / 180.0;
    return UnitVector3{std::cos(dipRad) * std::cos(azRad), std::cos(dipRad) * std::sin(azRad),
                        std::sin(dipRad)};
}

ExperimentalVariogram::ExperimentalVariogram(std::vector<DirectionalVariogram> directions)
    : directions_(std::move(directions)) {}

void ExperimentalVariogram::addDirection(DirectionalVariogram direction) {
    directions_.push_back(std::move(direction));
}

} // namespace vw
