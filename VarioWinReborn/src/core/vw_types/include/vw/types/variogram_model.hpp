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
    // Math convention: 0 = East (+X), increasing counterclockwise. This is
    // GSLIB's "alpha" (alpha = 90 - ang1), not ang1 itself -- ang1 is only
    // materialized at GSLIB-export time (see vw::io::gslib::formatVariogramModel).
    // Used by evaluate(dx,dy) and evaluate(dx,dy,dz) below; ignored by the
    // isotropic evaluate(lag) overload.
    double angleDeg = 0.0;
    // 3D fields (Phase 1 3D support). Defaults reduce exactly to 2D
    // behavior: a caller building a NestedStructure via the pre-3D 5-field
    // aggregate form (type, sill, rangeMajor, rangeMinor, angleDeg) gets
    // rangeVert defaulted to rangeMajor's own value (self-referencing
    // default member initializer -- legal C++: rangeVert is declared after
    // rangeMajor, so rangeMajor is already initialized by the time
    // rangeVert's default runs) and ang2/ang3 defaulted to 0.0, exactly
    // matching evaluate(dx,dy,dz)'s isotropic-vertical / no-dip /
    // no-rotation reduction to the existing evaluate(dx,dy) formula. Placed
    // after angleDeg (not interleaved with the pre-3D fields) so every
    // existing 5-argument positional construction across the codebase and
    // test suite keeps compiling and behaving identically.
    double rangeVert = rangeMajor; // GSLIB a_vert.
    double ang2 = 0.0; // GSLIB dip angle (degrees); positive tilts the major axis upward from horizontal.
    double ang3 = 0.0; // GSLIB rotation about the (tilted) major axis (degrees).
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

    // Direction-aware evaluation under 3D geometric anisotropy: rotates
    // (dx,dy,dz) into each structure's own (major,minor,vertical) axes via
    // GSLIB's setrot.f rotation-matrix construction (angleDeg == GSLIB's
    // alpha = 90-ang1, already used by evaluate(dx,dy) above; ang2 ==
    // GSLIB dip; ang3 == GSLIB rotation about the tilted major axis),
    // divides each rotated axis by its own range
    // (rangeMajor/rangeMinor/rangeVert), and combines the three
    // axis-normalized distances in quadrature -- the direct 3D
    // generalization of evaluate(dx,dy) above, and reduces to it exactly
    // when ang2=0, ang3=0, rangeVert=rangeMajor (this overload's defaults).
    // Power structures fall back to the isotropic formula, for the same
    // reason evaluate(dx,dy) does.
    double evaluate(double dx, double dy, double dz) const;

private:
    double nugget_ = 0.0;
    std::vector<NestedStructure> structures_;
};

} // namespace vw
