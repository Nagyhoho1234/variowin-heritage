// VarioWinReborn/src/core/vw_types/include/vw/types/experimental_variogram.hpp
#pragma once

#include <cstddef>
#include <optional>
#include <vector>

namespace vw {

struct VariogramLagBin {
    std::size_t pairCount = 0;
    double meanDistance = 0.0;
    double variogramValue = 0.0;

    // Tail ("-h") / head ("+h") statistics, canonicalized by direction: head
    // is the point reached by moving along +direction from tail. Pair-weighted
    // by w_i*w_j, same convention as variogramValue.
    double meanTail = 0.0;
    double meanHead = 0.0;
    double varTail = 0.0;
    double varHead = 0.0;

    // Derived from the fields above (see Task 2 for the confirmed formulas):
    double stdVariogramValue = 0.0;
    double covarianceValue = 0.0;
    double correlogramValue = 0.0;
    // Mean absolute difference, same 1/2N convention as variogramValue:
    double madogramValue = 0.0;
};

struct DirectionalVariogram {
    // Math convention: 0 = East (+X), increasing counterclockwise.
    double directionDeg = 0.0;
    std::vector<VariogramLagBin> lags;
    // Unset (default) means this direction was computed against a 2D
    // dataset (existing behavior). Set exactly when the
    // vw::variogram::DirectionalParams that produced this had dipDeg set
    // (see computeExperimentalVariogram's 3D path) -- the output-side twin
    // of DirectionalParams::dipDeg, letting a consumer of an already-
    // computed ExperimentalVariogram (e.g. Task 5's autoFit3D) recover
    // which (azimuth,dip) pair produced each direction.
    std::optional<double> dipDeg = std::nullopt;
};

// Unit vector along a (azimuthDeg, dipDeg) direction, math convention:
// azimuth 0 = East (+X), increasing counterclockwise; dip 0 = horizontal,
// +90 = straight up (+Z). dip=0 reduces exactly to the 2D (cos(az), sin(az),
// 0) vector used throughout this codebase's 2D paths. Shared building block
// behind computeExperimentalVariogram's 3D path, autoFit3D, and the matching
// synthetic-data test helper -- previously duplicated verbatim in all three.
struct UnitVector3 {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};
UnitVector3 unitVectorFromAzimuthDip(double azimuthDeg, double dipDeg);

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
