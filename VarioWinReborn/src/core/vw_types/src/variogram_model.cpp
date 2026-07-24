// VarioWinReborn/src/core/vw_types/src/variogram_model.cpp
#include "vw/types/variogram_model.hpp"

#include <cmath>
#include <stdexcept>

namespace vw {

int gslibModelCode(ModelType type) {
    switch (type) {
        case ModelType::Spherical:   return 1;
        case ModelType::Exponential: return 2;
        case ModelType::Gaussian:    return 3;
        case ModelType::Power:       return 4;
        case ModelType::Nugget:
            throw std::invalid_argument(
                "gslibModelCode: nugget has no GSLIB structure code; "
                "use VariogramModel::nugget() instead");
    }
    throw std::invalid_argument("gslibModelCode: unrecognized ModelType");
}

namespace {

double evaluateStructure(const NestedStructure& s, double h) {
    if (h <= 0.0) {
        return 0.0;
    }
    switch (s.type) {
        case ModelType::Spherical: {
            if (h >= s.rangeMajor) {
                return s.sill;
            }
            const double hr = h / s.rangeMajor;
            return s.sill * (1.5 * hr - 0.5 * hr * hr * hr);
        }
        case ModelType::Exponential:
            return s.sill * (1.0 - std::exp(-3.0 * h / s.rangeMajor));
        case ModelType::Gaussian: {
            const double hr = h / s.rangeMajor;
            return s.sill * (1.0 - std::exp(-3.0 * hr * hr));
        }
        case ModelType::Power:
            return s.sill * std::pow(h, s.rangeMajor);
        case ModelType::Nugget:
            return 0.0;
    }
    return 0.0;
}

double evaluateStructureAnisotropic(const NestedStructure& s, double dx, double dy) {
    if (s.type == ModelType::Power || s.rangeMinor <= 0.0) {
        // Power: no meaningful anisotropy (see header doc). rangeMinor<=0
        // guard: a degenerate/unset minor range falls back to isotropic
        // rather than dividing by zero.
        return evaluateStructure(s, std::sqrt(dx * dx + dy * dy));
    }

    const double angleRad = s.angleDeg * 3.14159265358979323846 / 180.0;
    const double cosA = std::cos(angleRad);
    const double sinA = std::sin(angleRad);
    // Rotate the lag vector into the structure's own (major, minor) axes.
    const double dMajor = dx * cosA + dy * sinA;
    const double dMinor = -dx * sinA + dy * cosA;

    const double ratio = dMajor / s.rangeMajor;
    const double ratioMinor = dMinor / s.rangeMinor;
    const double reducedH = s.rangeMajor * std::sqrt(ratio * ratio + ratioMinor * ratioMinor);

    return evaluateStructure(s, reducedH);
}

// 3D generalization of evaluateStructureAnisotropic above -- see this
// plan's Task 4 math-derivation preamble for the full reconstruction of
// GSLIB's setrot.f rotation matrix and an explicit flag that it needs
// independent verification against a primary source.
double evaluateStructureAnisotropic3D(const NestedStructure& s, double dx, double dy, double dz) {
    if (s.type == ModelType::Power || s.rangeMinor <= 0.0 || s.rangeVert <= 0.0) {
        return evaluateStructure(s, std::sqrt(dx * dx + dy * dy + dz * dz));
    }

    const double alpha = s.angleDeg * 3.14159265358979323846 / 180.0; // existing 2D convention
    const double beta = -s.ang2 * 3.14159265358979323846 / 180.0;     // GSLIB dip, negated
    const double theta = s.ang3 * 3.14159265358979323846 / 180.0;     // GSLIB rotation about major axis

    const double cosa = std::cos(alpha), sina = std::sin(alpha);
    const double cosb = std::cos(beta), sinb = std::sin(beta);
    const double cost = std::cos(theta), sint = std::sin(theta);

    // GSLIB setrot.f's 3x3 rotation matrix rows (major, minor, vertical
    // axes) -- R is orthonormal (hand-verified during this plan's writing,
    // see the math-derivation preamble); anisotropy (division by each
    // structure's own range) is applied separately below, matching this
    // file's existing 2D evaluateStructureAnisotropic pattern rather than
    // folding it into R the way GSLIB's own rotmat does.
    const double r11 = cosb * cosa;
    const double r12 = cosb * sina;
    const double r13 = -sinb;
    const double r21 = -cost * sina + sint * sinb * cosa;
    const double r22 = cost * cosa + sint * sinb * sina;
    const double r23 = sint * cosb;
    const double r31 = sint * sina + cost * sinb * cosa;
    const double r32 = -sint * cosa + cost * sinb * sina;
    const double r33 = cost * cosb;

    const double dMajor = r11 * dx + r12 * dy + r13 * dz;
    const double dMinor = r21 * dx + r22 * dy + r23 * dz;
    const double dVert  = r31 * dx + r32 * dy + r33 * dz;

    const double ratioMajor = dMajor / s.rangeMajor;
    const double ratioMinor = dMinor / s.rangeMinor;
    const double ratioVert  = dVert / s.rangeVert;
    const double reducedH = s.rangeMajor *
        std::sqrt(ratioMajor * ratioMajor + ratioMinor * ratioMinor + ratioVert * ratioVert);

    return evaluateStructure(s, reducedH);
}

} // namespace

void VariogramModel::addStructure(NestedStructure structure) {
    structures_.push_back(structure);
}

double VariogramModel::evaluate(double lag) const {
    if (lag <= 0.0) {
        return 0.0;
    }
    double total = nugget_;
    for (const auto& s : structures_) {
        total += evaluateStructure(s, lag);
    }
    return total;
}

double VariogramModel::evaluate(double dx, double dy) const {
    if (dx == 0.0 && dy == 0.0) {
        return 0.0;
    }
    double total = nugget_;
    for (const auto& s : structures_) {
        total += evaluateStructureAnisotropic(s, dx, dy);
    }
    return total;
}

double VariogramModel::evaluate(double dx, double dy, double dz) const {
    if (dx == 0.0 && dy == 0.0 && dz == 0.0) {
        return 0.0;
    }
    double total = nugget_;
    for (const auto& s : structures_) {
        total += evaluateStructureAnisotropic3D(s, dx, dy, dz);
    }
    return total;
}

} // namespace vw
