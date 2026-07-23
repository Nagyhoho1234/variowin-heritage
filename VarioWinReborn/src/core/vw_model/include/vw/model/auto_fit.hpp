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

} // namespace vw::model
