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
    double finalGradientNorm = 0.0; // L2 norm of the Gauss-Newton gradient (J^T * r) at the
                                     // most recently evaluated iterate. Near-zero at a genuine
                                     // local minimum (first-order optimality condition) even
                                     // when finalCost itself is not zero (e.g. noisy real data).
                                     // See auto_fit.cpp's kGradientRelativeTolerance and the
                                     // design doc (docs/superpowers/specs/
                                     // 2026-07-23-variowin-reborn-convergence-fix-design.md) for
                                     // how this feeds into converged/stalled below.
    int iterations = 0;
    bool converged = false; // true only when BOTH the cost-improvement criterion AND the
                             // gradient-norm criterion are satisfied at the same accepted step --
                             // a genuine local-minimum stop, not merely "cost stopped improving"
                             // (see stalled below). false means either "ran to maxIterations
                             // while still genuinely improving" or "stalled" -- check `stalled`
                             // to tell those apart.
    bool stalled = false;   // true when the cost-improvement criterion triggered a stop but the
                             // gradient-norm criterion did NOT -- the LM step sizes vanished due
                             // to normal-equations ill-conditioning (e.g. sill/exponent
                             // collinearity for a Power structure), not because the optimizer
                             // reached an actual stationary point. This is the previously
                             // undetectable "false convergence" failure mode documented in
                             // .superpowers/sdd/progress.md (Plan 8/10/15). converged and stalled
                             // are mutually exclusive; both false means "ran to maxIterations
                             // while still genuinely improving."
};

// Fits nugget + each structure's (sill, range) via Levenberg-Marquardt, all
// simultaneously ("global" fit), against experimental's lags (filtered by
// maxLag), weighted by pairCount. Structure TYPES come from params.structures
// and are not themselves fit. Throws std::invalid_argument if
// params.structures is empty, or if fewer usable experimental lags exist
// than free parameters (1 + 2*structures.size()).
AutoFitResult autoFitUnivariate(const vw::DirectionalVariogram& experimental,
                                 const AutoFitParams& params);

struct FitStructureSpecAniso {
    vw::ModelType type;
    double initialSill;
    double initialRangeMajor;
    double initialRangeMinor; // ignored (physically meaningless) for ModelType::Power
    double initialAngleDeg;   // ignored (physically meaningless) for ModelType::Power
};

struct AutoFitAnisotropicParams {
    double initialNugget = 0.0;
    std::vector<FitStructureSpecAniso> structures;
    // Only experimental lags with meanDistance <= maxLag are used; <= 0 means
    // no limit (use every lag with pairCount > 0), same convention as
    // AutoFitParams::maxLag.
    double maxLag = 0.0;
    int maxIterations = 200;
};

// Minimum number of distinct USABLE directions required to constrain a 2D
// anisotropy ellipse (rangeMajor, rangeMinor, angleDeg -- 3 geometric degrees
// of freedom per structure). A single direction constrains only a reduced
// range along its own bearing (cannot separate ellipse size from ellipse
// orientation); two directions are still generally underdetermined for a
// free rotation angle. See the design doc's "minimum-directions requirement"
// section for the full derivation.
inline constexpr int kMinDirectionsForAnisotropicFit = 3;

// Counts how many of `experimental`'s directions have at least one usable lag
// bin (pairCount > 0, and within maxLag if maxLag > 0). "Usable" here matches
// autoFitAnisotropic's own internal filtering exactly, so a caller (e.g. the
// GUI) can decide whether autoFitAnisotropic is applicable
// (>= kMinDirectionsForAnisotropicFit) before calling it, without needing to
// catch-and-fall-back on its std::invalid_argument.
int countUsableDirections(const vw::ExperimentalVariogram& experimental, double maxLag);

// Fits nugget + each structure's (sill, rangeMajor, rangeMinor, angleDeg) via
// Levenberg-Marquardt, jointly against EVERY usable direction in
// `experimental` simultaneously (unlike autoFitUnivariate, which only ever
// sees one direction) -- the only way to constrain a genuine 2D anisotropy
// ellipse, since a single direction cannot separate ellipse size from ellipse
// orientation. Each residual uses VariogramModel::evaluate(dx, dy) (the
// anisotropy-aware overload from Plan 11) with (dx, dy) derived from that
// lag's own direction angle and distance, weighted by pairCount exactly as
// autoFitUnivariate weights its own single-direction residuals -- no
// additional per-direction weighting is applied. ModelType::Power structures
// have no physically-meaningful anisotropy (rangeMajor is reused as the
// exponent) and are fit exactly as autoFitUnivariate fits them (sill +
// bounded exponent only, no rangeMinor/angleDeg parameters), matching
// VariogramModel::evaluate(dx,dy)'s own existing Power fallback to isotropic.
//
// Angle parameterization: internally optimizes (cos 2*angleDeg, sin
// 2*angleDeg) as two unconstrained raw parameters (recovered via atan2/2,
// wrapped into [0,180)), not angleDeg directly -- exploits angleDeg's exact
// 180-degree periodicity under geometric anisotropy to get a smooth,
// boundary-free unconstrained optimization variable. See the design doc's
// "angle parameterization" section for the full justification.
//
// Throws std::invalid_argument if params.structures is empty, if fewer than
// kMinDirectionsForAnisotropicFit usable directions exist in `experimental`,
// or if fewer usable lags (summed across all directions) exist than free
// parameters (1 + sum of 2-per-Power-structure or 5-per-other-structure).
//
// On success, the returned model's output is canonicalized: each fitted
// structure's rangeMajor is guaranteed >= rangeMinor, with angleDeg
// describing that major axis's direction accordingly (matching
// NestedStructure's own doc comment defining angleDeg that way).
AutoFitResult autoFitAnisotropic(const vw::ExperimentalVariogram& experimental,
                                  const AutoFitAnisotropicParams& params);

struct FitStructureSpec3D {
    vw::ModelType type;
    double initialSill;
    double initialRangeMajor;
    double initialRangeMinor; // ignored (physically meaningless) for ModelType::Power
    double initialRangeVert;  // ignored (physically meaningless) for ModelType::Power
    // Held FIXED (not fit) at these values for this structure -- this is a
    // fixed-angle 3D auto-fit. Manual model building is fixed-angle by
    // construction (a user building a 3D model by hand always sets
    // angleDeg/ang2/ang3 directly, exactly as 2D manual fitting already
    // requires setting angleDeg directly today), and there is no
    // free-rotation 3D auto-fit concept in this plan (no clean
    // unconstrained-optimizer analogue to 2D's cos2theta/sin2theta trick
    // for three simultaneous rotation angles -- research-grade, explicitly
    // deferred). Ignored (physically meaningless) for ModelType::Power.
    double fixedAngleDeg;
    double fixedAng2;
    double fixedAng3;
};

struct AutoFitParams3D {
    double initialNugget = 0.0;
    std::vector<FitStructureSpec3D> structures;
    // Only experimental lags with meanDistance <= maxLag are used; <= 0
    // means no limit, same convention as AutoFitParams::maxLag.
    double maxLag = 0.0;
    int maxIterations = 200;
};

// Minimum number of distinct USABLE 3D directions ((azimuth,dip) pairs)
// required to jointly constrain a structure's 3 independent range
// magnitudes (rangeMajor, rangeMinor, rangeVert). Unlike
// kMinDirectionsForAnisotropicFit (which exists because a 2D anisotropy
// ellipse has 3 geometric degrees of freedom including a FITTED angle),
// autoFit3D's angles are FIXED inputs, not fit parameters -- the unknowns
// here are literally the 3 range magnitudes, and a single direction can at
// best constrain one combined reduced-range value per lag, so 3 directions
// spanning genuinely different (azimuth,dip) combinations are still
// required to separate them. Numerically equal to
// kMinDirectionsForAnisotropicFit but declared as its own constant since
// the underlying reasons are different and could diverge in a future
// revision (e.g. a hypothetical free-rotation 3D fit).
inline constexpr int kMinDirectionsForFit3D = 3;

// Fits nugget + each structure's (sill, rangeMajor, rangeMinor, rangeVert)
// via Levenberg-Marquardt, jointly against EVERY usable direction in
// `experimental` simultaneously -- the multi-direction pattern from
// autoFitAnisotropic, extended to 3 range magnitudes instead of 2 (and with
// angleDeg/ang2/ang3 held FIXED at each structure's
// fixedAngleDeg/fixedAng2/fixedAng3, never fit -- see FitStructureSpec3D's
// doc comment). Each residual uses VariogramModel::evaluate(dx,dy,dz),
// with (dx,dy,dz) derived from each lag's own direction's
// (directionDeg,dipDeg) and meanDistance, weighted by pairCount, exactly
// mirroring autoFitAnisotropic's residual construction. ModelType::Power
// structures are fit exactly as autoFitUnivariate/autoFitAnisotropic fit
// them (sill + bounded exponent only, no rangeMinor/rangeVert parameters),
// matching evaluate(dx,dy,dz)'s own Power fallback to isotropic.
//
// countUsableDirections (declared above, from autoFitAnisotropic) is reused
// unchanged here -- its "at least one usable lag bin" logic is purely about
// pairCount/meanDistance filtering, dimension-agnostic, so no separate "3D"
// variant is needed.
//
// Throws std::invalid_argument if params.structures is empty; if any
// direction in `experimental` does not have dipDeg set (every direction
// used by a 3D fit must itself be 3D -- checked directly by this function,
// not merely inherited from computeExperimentalVariogram's own validation,
// since a caller could hand-construct an ExperimentalVariogram bypassing
// that); if fewer than kMinDirectionsForFit3D usable directions exist; or
// if fewer usable lags (summed across all directions) exist than free
// parameters (1 + sum of 2-per-Power-structure or 4-per-other-structure).
AutoFitResult autoFit3D(const vw::ExperimentalVariogram& experimental,
                         const AutoFitParams3D& params);

} // namespace vw::model
