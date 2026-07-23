// VarioWinReborn/src/core/vw_types/include/vw/types/variogram_model.hpp
#pragma once

#include <vector>

namespace vw {

enum class ModelType { Nugget, Spherical, Exponential, Gaussian, Power };

// GSLIB structure-type codes: spherical=1, exponential=2, gaussian=3, power=4.
// Throws std::invalid_argument for ModelType::Nugget — nugget is represented by
// VariogramModel::nugget(), not as a nested structure, matching GSLIB's own
// separation of c0 from the (it, cc, ...) structure list.
int gslibModelCode(ModelType type);

struct NestedStructure {
    ModelType type = ModelType::Spherical;
    double sill = 0.0;
    // For Power, rangeMajor holds the exponent (0 < exponent < 2) instead of a
    // distance, matching GSLIB's reuse of the aa parameter slot for that model.
    double rangeMajor = 0.0;
    double rangeMinor = 0.0;
    // Math convention: 0 = East (+X), increasing counterclockwise. Unused by
    // evaluate() in this isotropic-only version.
    double angleDeg = 0.0;
};

class VariogramModel {
public:
    VariogramModel() = default;

    double nugget() const { return nugget_; }
    void setNugget(double value) { nugget_ = value; }

    const std::vector<NestedStructure>& structures() const { return structures_; }
    void addStructure(NestedStructure structure);
    void clearStructures() { structures_.clear(); }

    // Isotropic evaluation only: uses each structure's rangeMajor as the range
    // (Power: as the exponent), ignores rangeMinor/angleDeg.
    double evaluate(double lag) const;

    // Direction-aware evaluation under geometric anisotropy: each structure's
    // own rangeMajor/rangeMinor/angleDeg are used (not ignored, unlike the
    // isotropic evaluate(lag) overload above). angleDeg is the direction of
    // the structure's MAJOR axis, math convention (0=East, CCW+). Power
    // structures have no physically-meaningful anisotropy (rangeMajor is
    // reused as the exponent there, not a distance) and fall back to the
    // isotropic formula regardless of rangeMinor/angleDeg.
    double evaluate(double dx, double dy) const;

private:
    double nugget_ = 0.0;
    std::vector<NestedStructure> structures_;
};

} // namespace vw
