// VarioWinReborn/src/core/vw_model/src/auto_fit.cpp
#include "vw/model/auto_fit.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

namespace vw::model {

namespace {

// theta -> VariogramModel via a square reparameterization (physical = raw^2)
// so nugget/sill/range stay non-negative without a constrained optimizer --
// EXCEPT a Power structure's "range" slot, which is actually its exponent
// (valid only in (0,2), per NestedStructure's documented reuse of that field
// for Power) and gets a bounded logistic transform instead: an unbounded
// square would let the optimizer walk the exponent arbitrarily high (a
// range-scale initial guess like 100 makes evaluate() compute h^100 and
// overflow to infinity immediately -- exactly the bug this fixes).
// theta layout: [nugget_raw, sill1_raw, range1_raw, sill2_raw, range2_raw, ...]
vw::VariogramModel buildModel(const std::vector<double>& theta,
                               const std::vector<vw::ModelType>& types) {
    vw::VariogramModel model;
    model.setNugget(theta[0] * theta[0]);
    for (std::size_t s = 0; s < types.size(); ++s) {
        const double sill = theta[1 + 2 * s] * theta[1 + 2 * s];
        double range;
        if (types[s] == vw::ModelType::Power) {
            range = 2.0 / (1.0 + std::exp(-theta[2 + 2 * s])); // raw in (-inf,inf) -> (0,2)
        } else {
            range = theta[2 + 2 * s] * theta[2 + 2 * s];
        }
        vw::NestedStructure structure;
        structure.type = types[s];
        structure.sill = sill;
        structure.rangeMajor = range;
        structure.rangeMinor = range;
        structure.angleDeg = 0.0;
        model.addStructure(structure);
    }
    return model;
}

struct FitLag {
    double lag;
    double value;
    double weight;
};

std::vector<double> computeResiduals(const std::vector<double>& theta,
                                      const std::vector<vw::ModelType>& types,
                                      const std::vector<FitLag>& lags) {
    const auto model = buildModel(theta, types);
    std::vector<double> residuals(lags.size());
    for (std::size_t i = 0; i < lags.size(); ++i) {
        const double modelValue = model.evaluate(lags[i].lag);
        residuals[i] = std::sqrt(lags[i].weight) * (modelValue - lags[i].value);
    }
    return residuals;
}

double costFromResiduals(const std::vector<double>& residuals) {
    double sum = 0.0;
    for (double r : residuals) sum += r * r;
    return 0.5 * sum;
}

// Gauss-Newton gradient (J^T*r) L2 norm must shrink by at least this factor,
// relative to its own value at the FIRST iteration's initial guess, before a
// tiny-cost-improvement stop counts as genuine convergence rather than an
// ill-conditioned stall. See the design doc's "Gradient-norm criterion"
// section (docs/superpowers/specs/2026-07-23-variowin-reborn-convergence-fix-design.md)
// for the full threshold justification: why relative-to-initial (not an
// absolute or cost-relative bound, both scale-dependent in ways that don't
// hold across this app's widely varying variogram-value magnitudes), and why
// 1e-6 (comfortably inside the gap between a genuine fit's typical
// multi-order-of-magnitude gradient collapse and a stall's near-zero
// reduction, without being so tight that ordinary numerical-Jacobian noise
// could spuriously trip it on a real, non-noiseless fit).
constexpr double kGradientRelativeTolerance = 1e-6;
// Absolute floor added to the relative bound above so a pathologically tiny
// initial gradient (e.g. an already-excellent starting guess) can't make the
// relative test unreachable by ordinary floating-point noise -- same reason
// the existing cost-improvement check already adds its own "+ 1e-12" floor.
constexpr double kGradientAbsoluteFloor = 1e-10;

double gradientL2Norm(const std::vector<double>& gradient) {
    double sumSquares = 0.0;
    for (double component : gradient) sumSquares += component * component;
    return std::sqrt(sumSquares);
}

// Central-difference numerical Jacobian: J[i][j] = d(residual_i)/d(theta_j).
std::vector<std::vector<double>> computeJacobian(const std::vector<double>& theta,
                                                   const std::vector<vw::ModelType>& types,
                                                   const std::vector<FitLag>& lags) {
    const std::size_t m = lags.size();
    const std::size_t n = theta.size();
    std::vector<std::vector<double>> J(m, std::vector<double>(n, 0.0));

    for (std::size_t j = 0; j < n; ++j) {
        const double h = std::max(1e-6, 1e-6 * std::abs(theta[j]));
        std::vector<double> thetaPlus = theta;
        std::vector<double> thetaMinus = theta;
        thetaPlus[j] += h;
        thetaMinus[j] -= h;

        const auto rPlus = computeResiduals(thetaPlus, types, lags);
        const auto rMinus = computeResiduals(thetaMinus, types, lags);

        for (std::size_t i = 0; i < m; ++i) {
            J[i][j] = (rPlus[i] - rMinus[i]) / (2.0 * h);
        }
    }
    return J;
}

// Gaussian elimination with partial pivoting for a small dense system A*x=b.
// A is passed by value (modified in place); throws on a near-singular pivot.
std::vector<double> solveLinearSystem(std::vector<std::vector<double>> A,
                                       std::vector<double> b) {
    const std::size_t n = b.size();
    for (std::size_t col = 0; col < n; ++col) {
        std::size_t pivotRow = col;
        double maxAbs = std::abs(A[col][col]);
        for (std::size_t row = col + 1; row < n; ++row) {
            if (std::abs(A[row][col]) > maxAbs) {
                maxAbs = std::abs(A[row][col]);
                pivotRow = row;
            }
        }
        if (maxAbs < 1e-15) {
            throw std::runtime_error("autoFitUnivariate: singular system encountered");
        }
        std::swap(A[col], A[pivotRow]);
        std::swap(b[col], b[pivotRow]);

        for (std::size_t row = col + 1; row < n; ++row) {
            const double factor = A[row][col] / A[col][col];
            for (std::size_t k = col; k < n; ++k) {
                A[row][k] -= factor * A[col][k];
            }
            b[row] -= factor * b[col];
        }
    }

    std::vector<double> x(n, 0.0);
    for (std::size_t i = n; i-- > 0;) {
        double sum = b[i];
        for (std::size_t k = i + 1; k < n; ++k) {
            sum -= A[i][k] * x[k];
        }
        x[i] = sum / A[i][i];
    }
    return x;
}

struct FitLagAniso {
    double dx;
    double dy;
    double value;
    double weight;
};

std::size_t numParamsForAniso(const std::vector<vw::ModelType>& types) {
    std::size_t n = 1; // nugget
    for (const auto type : types) {
        n += (type == vw::ModelType::Power) ? 2 : 5;
    }
    return n;
}

// theta -> anisotropic VariogramModel. Layout per structure: Power gets
// [sill_raw, exponent_raw] (2 slots, same square/logistic reparameterization
// as buildModel above). Every other type gets [sill_raw, rangeMajor_raw,
// rangeMinor_raw, angle_a, angle_b] (5 slots) -- angle_a/angle_b are
// cos(2*angleDeg)/sin(2*angleDeg), unconstrained, recovered via atan2/2 (see
// auto_fit.hpp's autoFitAnisotropic doc comment for why).
vw::VariogramModel buildModelAniso(const std::vector<double>& theta,
                                    const std::vector<vw::ModelType>& types) {
    vw::VariogramModel model;
    model.setNugget(theta[0] * theta[0]);

    std::size_t idx = 1;
    for (const auto type : types) {
        vw::NestedStructure structure;
        structure.type = type;
        if (type == vw::ModelType::Power) {
            structure.sill = theta[idx] * theta[idx];
            const double exponent = 2.0 / (1.0 + std::exp(-theta[idx + 1]));
            structure.rangeMajor = exponent;
            structure.rangeMinor = exponent;
            structure.angleDeg = 0.0;
            idx += 2;
        } else {
            structure.sill = theta[idx] * theta[idx];
            double rangeMajor = theta[idx + 1] * theta[idx + 1];
            double rangeMinor = theta[idx + 2] * theta[idx + 2];
            const double a = theta[idx + 3];
            const double b = theta[idx + 4];
            double angleRad = 0.5 * std::atan2(b, a);
            double angleDeg = angleRad * 180.0 / 3.14159265358979323846;
            if (angleDeg < 0.0) angleDeg += 180.0;
            // Canonicalize so the returned rangeMajor is always the LARGER of
            // the two raw range parameters. evaluateStructureAnisotropic's
            // reducedH formula (vw::VariogramModel::evaluate(dx,dy), Plan 11)
            // is EXACTLY invariant under the joint transform (rangeMajor,
            // rangeMinor, angleDeg) -> (rangeMinor, rangeMajor, angleDeg+90
            // mod 180): both tuples describe the identical physical ellipse
            // and produce identical evaluate(dx,dy) output for every (dx,
            // dy) (verified algebraically and numerically to double
            // precision -- see task report). The raw LM parameters (theta[
            // idx+1], theta[idx+2]) have no inherent preference for which
            // one becomes "major", so depending on the seed and numerical
            // trajectory the optimizer can converge into either of the two
            // physically-identical labelings. Left uncanonicalized, this
            // makes the returned NestedStructure's rangeMajor/rangeMinor/
            // angleDeg non-deterministic relative to the conventional "major
            // = longer axis" meaning of the field names (and of this
            // function's own doc comment: "angleDeg is the direction of the
            // structure's MAJOR axis") -- purely a relabeling with zero
            // effect on fit quality, since evaluate(dx,dy) is identical
            // either way.
            if (rangeMinor > rangeMajor) {
                std::swap(rangeMajor, rangeMinor);
                angleDeg += 90.0;
                if (angleDeg >= 180.0) angleDeg -= 180.0;
            }
            structure.rangeMajor = rangeMajor;
            structure.rangeMinor = rangeMinor;
            structure.angleDeg = angleDeg;
            idx += 5;
        }
        model.addStructure(structure);
    }
    return model;
}

std::vector<double> computeResidualsAniso(const std::vector<double>& theta,
                                           const std::vector<vw::ModelType>& types,
                                           const std::vector<FitLagAniso>& lags) {
    const auto model = buildModelAniso(theta, types);
    std::vector<double> residuals(lags.size());
    for (std::size_t i = 0; i < lags.size(); ++i) {
        const double modelValue = model.evaluate(lags[i].dx, lags[i].dy);
        residuals[i] = std::sqrt(lags[i].weight) * (modelValue - lags[i].value);
    }
    return residuals;
}

std::vector<std::vector<double>> computeJacobianAniso(const std::vector<double>& theta,
                                                        const std::vector<vw::ModelType>& types,
                                                        const std::vector<FitLagAniso>& lags) {
    const std::size_t m = lags.size();
    const std::size_t n = theta.size();
    std::vector<std::vector<double>> J(m, std::vector<double>(n, 0.0));

    for (std::size_t j = 0; j < n; ++j) {
        const double h = std::max(1e-6, 1e-6 * std::abs(theta[j]));
        std::vector<double> thetaPlus = theta;
        std::vector<double> thetaMinus = theta;
        thetaPlus[j] += h;
        thetaMinus[j] -= h;

        const auto rPlus = computeResidualsAniso(thetaPlus, types, lags);
        const auto rMinus = computeResidualsAniso(thetaMinus, types, lags);

        for (std::size_t i = 0; i < m; ++i) {
            J[i][j] = (rPlus[i] - rMinus[i]) / (2.0 * h);
        }
    }
    return J;
}

struct FitLag3D {
    double dx;
    double dy;
    double dz;
    double value;
    double weight;
};

std::size_t numParamsFor3D(const std::vector<vw::model::FitStructureSpec3D>& specs) {
    std::size_t n = 1; // nugget
    for (const auto& spec : specs) {
        n += (spec.type == vw::ModelType::Power) ? 2 : 4;
    }
    return n;
}

// theta -> 3D VariogramModel. Layout per structure: Power gets
// [sill_raw, exponent_raw] (2 slots, same square/logistic reparameterization
// as buildModel/buildModelAniso above). Every other type gets
// [sill_raw, rangeMajor_raw, rangeMinor_raw, rangeVert_raw] (4 slots) --
// NO angle slots, since angleDeg/ang2/ang3 are FIXED inputs taken directly
// from each spec (fixedAngleDeg/fixedAng2/fixedAng3), not fit.
vw::VariogramModel buildModel3D(const std::vector<double>& theta,
                                 const std::vector<vw::model::FitStructureSpec3D>& specs) {
    vw::VariogramModel model;
    model.setNugget(theta[0] * theta[0]);

    std::size_t idx = 1;
    for (const auto& spec : specs) {
        vw::NestedStructure structure;
        structure.type = spec.type;
        structure.angleDeg = spec.fixedAngleDeg;
        structure.ang2 = spec.fixedAng2;
        structure.ang3 = spec.fixedAng3;
        if (spec.type == vw::ModelType::Power) {
            structure.sill = theta[idx] * theta[idx];
            const double exponent = 2.0 / (1.0 + std::exp(-theta[idx + 1]));
            structure.rangeMajor = exponent;
            structure.rangeMinor = exponent;
            structure.rangeVert = exponent;
            idx += 2;
        } else {
            structure.sill = theta[idx] * theta[idx];
            structure.rangeMajor = theta[idx + 1] * theta[idx + 1];
            structure.rangeMinor = theta[idx + 2] * theta[idx + 2];
            structure.rangeVert = theta[idx + 3] * theta[idx + 3];
            idx += 4;
        }
        model.addStructure(structure);
    }
    return model;
}

std::vector<double> computeResiduals3D(const std::vector<double>& theta,
                                        const std::vector<vw::model::FitStructureSpec3D>& specs,
                                        const std::vector<FitLag3D>& lags) {
    const auto model = buildModel3D(theta, specs);
    std::vector<double> residuals(lags.size());
    for (std::size_t i = 0; i < lags.size(); ++i) {
        const double modelValue = model.evaluate(lags[i].dx, lags[i].dy, lags[i].dz);
        residuals[i] = std::sqrt(lags[i].weight) * (modelValue - lags[i].value);
    }
    return residuals;
}

std::vector<std::vector<double>> computeJacobian3D(
    const std::vector<double>& theta, const std::vector<vw::model::FitStructureSpec3D>& specs,
    const std::vector<FitLag3D>& lags) {
    const std::size_t m = lags.size();
    const std::size_t n = theta.size();
    std::vector<std::vector<double>> J(m, std::vector<double>(n, 0.0));

    for (std::size_t j = 0; j < n; ++j) {
        const double h = std::max(1e-6, 1e-6 * std::abs(theta[j]));
        std::vector<double> thetaPlus = theta;
        std::vector<double> thetaMinus = theta;
        thetaPlus[j] += h;
        thetaMinus[j] -= h;

        const auto rPlus = computeResiduals3D(thetaPlus, specs, lags);
        const auto rMinus = computeResiduals3D(thetaMinus, specs, lags);

        for (std::size_t i = 0; i < m; ++i) {
            J[i][j] = (rPlus[i] - rMinus[i]) / (2.0 * h);
        }
    }
    return J;
}

} // namespace

AutoFitResult autoFitUnivariate(const vw::DirectionalVariogram& experimental,
                                 const AutoFitParams& params) {
    if (params.structures.empty()) {
        throw std::invalid_argument("autoFitUnivariate: at least one structure is required");
    }

    std::vector<FitLag> lags;
    for (const auto& bin : experimental.lags) {
        if (bin.pairCount == 0) continue;
        if (params.maxLag > 0.0 && bin.meanDistance > params.maxLag) continue;
        lags.push_back({bin.meanDistance, bin.variogramValue,
                         static_cast<double>(bin.pairCount)});
    }

    const std::size_t numParams = 1 + 2 * params.structures.size();
    if (lags.size() < numParams) {
        throw std::invalid_argument(
            "autoFitUnivariate: not enough usable experimental lags for the requested "
            "number of parameters");
    }

    std::vector<vw::ModelType> types;
    std::vector<double> theta(numParams);
    theta[0] = std::sqrt(std::max(1e-6, params.initialNugget));
    for (std::size_t s = 0; s < params.structures.size(); ++s) {
        types.push_back(params.structures[s].type);
        theta[1 + 2 * s] = std::sqrt(std::max(1e-6, params.structures[s].initialSill));
        if (params.structures[s].type == vw::ModelType::Power) {
            // Inverse of the logistic transform above: given a desired
            // initial exponent e0 in (0,2), raw0 = ln(e0/(2-e0)). Clamp e0
            // away from the open interval's boundary first so a caller's
            // out-of-range guess (like the buggy 100.0 default this fix is
            // for) can't produce a log(0) or negative-argument NaN.
            const double e0 = std::clamp(params.structures[s].initialRange, 0.01, 1.99);
            theta[2 + 2 * s] = std::log(e0 / (2.0 - e0));
        } else {
            theta[2 + 2 * s] = std::sqrt(std::max(1e-6, params.structures[s].initialRange));
        }
    }

    auto residuals = computeResiduals(theta, types, lags);
    double cost = costFromResiduals(residuals);

    double lambda = 1e-3;
    const double nu = 2.0;
    bool converged = false;
    bool stalled = false;
    double initialGradientNorm = 0.0;
    double finalGradientNorm = 0.0;
    int iter = 0;

    for (; iter < params.maxIterations; ++iter) {
        auto J = computeJacobian(theta, types, lags);

        const std::size_t n = numParams;
        std::vector<std::vector<double>> JtJ(n, std::vector<double>(n, 0.0));
        std::vector<double> Jtr(n, 0.0);
        for (std::size_t i = 0; i < lags.size(); ++i) {
            for (std::size_t a = 0; a < n; ++a) {
                Jtr[a] += J[i][a] * residuals[i];
                for (std::size_t b = 0; b < n; ++b) {
                    JtJ[a][b] += J[i][a] * J[i][b];
                }
            }
        }

        // Gauss-Newton gradient at the CURRENT theta (before this iteration's
        // step is tried) -- already computed above for the normal equations,
        // reused here at zero extra cost. Valid proxy for "gradient at the
        // point where convergence is declared" even though it technically
        // predates the step: the ONLY place this value is consulted below is
        // inside the tiny-cost-improvement branch, where theta barely moves
        // by construction, so the pre-step and post-step gradients are
        // co-located to the same precision the step itself is negligible.
        const double gradientNorm = gradientL2Norm(Jtr);
        if (iter == 0) {
            initialGradientNorm = gradientNorm;
        }
        finalGradientNorm = gradientNorm;

        bool stepAccepted = false;
        for (int attempt = 0; attempt < 30 && !stepAccepted; ++attempt) {
            std::vector<std::vector<double>> A = JtJ;
            for (std::size_t d = 0; d < n; ++d) {
                A[d][d] += lambda * std::max(JtJ[d][d], 1e-12);
            }
            std::vector<double> negJtr(n);
            for (std::size_t a = 0; a < n; ++a) negJtr[a] = -Jtr[a];

            std::vector<double> delta;
            try {
                delta = solveLinearSystem(A, negJtr);
            } catch (const std::runtime_error&) {
                lambda *= nu;
                continue;
            }

            std::vector<double> newTheta(n);
            for (std::size_t a = 0; a < n; ++a) newTheta[a] = theta[a] + delta[a];

            auto newResiduals = computeResiduals(newTheta, types, lags);
            const double newCost = costFromResiduals(newResiduals);

            if (newCost < cost) {
                theta = newTheta;
                residuals = newResiduals;
                const double improvement = cost - newCost;
                cost = newCost;
                lambda = std::max(lambda / nu, 1e-12);
                stepAccepted = true;
                if (improvement < 1e-12 * (cost + 1e-12)) {
                    const bool gradientVanished =
                        gradientNorm < kGradientRelativeTolerance * initialGradientNorm +
                                           kGradientAbsoluteFloor;
                    if (gradientVanished) {
                        converged = true;
                    } else {
                        stalled = true;
                    }
                }
            } else {
                lambda *= nu;
            }
        }

        if (!stepAccepted || converged || stalled) {
            break;
        }
    }

    AutoFitResult result;
    result.model = buildModel(theta, types);
    result.finalCost = cost;
    result.finalGradientNorm = finalGradientNorm;
    result.iterations = iter;
    result.converged = converged;
    result.stalled = stalled;
    return result;
}

int countUsableDirections(const vw::ExperimentalVariogram& experimental, double maxLag) {
    int count = 0;
    for (const auto& direction : experimental.directions()) {
        bool usable = false;
        for (const auto& bin : direction.lags) {
            if (bin.pairCount == 0) continue;
            if (maxLag > 0.0 && bin.meanDistance > maxLag) continue;
            usable = true;
            break;
        }
        if (usable) ++count;
    }
    return count;
}

AutoFitResult autoFitAnisotropic(const vw::ExperimentalVariogram& experimental,
                                  const AutoFitAnisotropicParams& params) {
    if (params.structures.empty()) {
        throw std::invalid_argument("autoFitAnisotropic: at least one structure is required");
    }

    const int usableDirections = countUsableDirections(experimental, params.maxLag);
    if (usableDirections < kMinDirectionsForAnisotropicFit) {
        throw std::invalid_argument(
            "autoFitAnisotropic: at least " + std::to_string(kMinDirectionsForAnisotropicFit) +
            " directions with usable lags are required to constrain a 2D anisotropy ellipse "
            "(found " + std::to_string(usableDirections) + ")");
    }

    std::vector<FitLagAniso> lags;
    for (const auto& direction : experimental.directions()) {
        const double dirRad = direction.directionDeg * 3.14159265358979323846 / 180.0;
        const double cosDir = std::cos(dirRad);
        const double sinDir = std::sin(dirRad);
        for (const auto& bin : direction.lags) {
            if (bin.pairCount == 0) continue;
            if (params.maxLag > 0.0 && bin.meanDistance > params.maxLag) continue;
            lags.push_back({bin.meanDistance * cosDir, bin.meanDistance * sinDir,
                             bin.variogramValue, static_cast<double>(bin.pairCount)});
        }
    }

    std::vector<vw::ModelType> types;
    for (const auto& spec : params.structures) types.push_back(spec.type);
    const std::size_t numParams = numParamsForAniso(types);

    if (lags.size() < numParams) {
        throw std::invalid_argument(
            "autoFitAnisotropic: not enough usable experimental lags (across all directions) "
            "for the requested number of parameters");
    }

    std::vector<double> theta(numParams);
    theta[0] = std::sqrt(std::max(1e-6, params.initialNugget));
    std::size_t idx = 1;
    for (const auto& spec : params.structures) {
        theta[idx] = std::sqrt(std::max(1e-6, spec.initialSill));
        if (spec.type == vw::ModelType::Power) {
            const double e0 = std::clamp(spec.initialRangeMajor, 0.01, 1.99);
            theta[idx + 1] = std::log(e0 / (2.0 - e0));
            idx += 2;
        } else {
            theta[idx + 1] = std::sqrt(std::max(1e-6, spec.initialRangeMajor));
            theta[idx + 2] = std::sqrt(std::max(1e-6, spec.initialRangeMinor));
            const double angleRad0 = spec.initialAngleDeg * 3.14159265358979323846 / 180.0;
            theta[idx + 3] = std::cos(2.0 * angleRad0);
            theta[idx + 4] = std::sin(2.0 * angleRad0);
            idx += 5;
        }
    }

    auto residuals = computeResidualsAniso(theta, types, lags);
    double cost = costFromResiduals(residuals);

    double lambda = 1e-3;
    const double nu = 2.0;
    bool converged = false;
    bool stalled = false;
    double initialGradientNorm = 0.0;
    double finalGradientNorm = 0.0;
    int iter = 0;

    for (; iter < params.maxIterations; ++iter) {
        auto J = computeJacobianAniso(theta, types, lags);

        const std::size_t n = numParams;
        std::vector<std::vector<double>> JtJ(n, std::vector<double>(n, 0.0));
        std::vector<double> Jtr(n, 0.0);
        for (std::size_t i = 0; i < lags.size(); ++i) {
            for (std::size_t a = 0; a < n; ++a) {
                Jtr[a] += J[i][a] * residuals[i];
                for (std::size_t b = 0; b < n; ++b) {
                    JtJ[a][b] += J[i][a] * J[i][b];
                }
            }
        }

        const double gradientNorm = gradientL2Norm(Jtr);
        if (iter == 0) {
            initialGradientNorm = gradientNorm;
        }
        finalGradientNorm = gradientNorm;

        bool stepAccepted = false;
        for (int attempt = 0; attempt < 30 && !stepAccepted; ++attempt) {
            std::vector<std::vector<double>> A = JtJ;
            for (std::size_t d = 0; d < n; ++d) {
                A[d][d] += lambda * std::max(JtJ[d][d], 1e-12);
            }
            std::vector<double> negJtr(n);
            for (std::size_t a = 0; a < n; ++a) negJtr[a] = -Jtr[a];

            std::vector<double> delta;
            try {
                delta = solveLinearSystem(A, negJtr);
            } catch (const std::runtime_error&) {
                lambda *= nu;
                continue;
            }

            std::vector<double> newTheta(n);
            for (std::size_t a = 0; a < n; ++a) newTheta[a] = theta[a] + delta[a];

            auto newResiduals = computeResidualsAniso(newTheta, types, lags);
            const double newCost = costFromResiduals(newResiduals);

            if (newCost < cost) {
                theta = newTheta;
                residuals = newResiduals;
                const double improvement = cost - newCost;
                cost = newCost;
                lambda = std::max(lambda / nu, 1e-12);
                stepAccepted = true;
                if (improvement < 1e-12 * (cost + 1e-12)) {
                    const bool gradientVanished =
                        gradientNorm < kGradientRelativeTolerance * initialGradientNorm +
                                           kGradientAbsoluteFloor;
                    if (gradientVanished) {
                        converged = true;
                    } else {
                        stalled = true;
                    }
                }
            } else {
                lambda *= nu;
            }
        }

        if (!stepAccepted || converged || stalled) {
            break;
        }
    }

    AutoFitResult result;
    result.model = buildModelAniso(theta, types);
    result.finalCost = cost;
    result.finalGradientNorm = finalGradientNorm;
    result.iterations = iter;
    result.converged = converged;
    result.stalled = stalled;
    return result;
}

AutoFitResult autoFit3D(const vw::ExperimentalVariogram& experimental,
                         const AutoFitParams3D& params) {
    if (params.structures.empty()) {
        throw std::invalid_argument("autoFit3D: at least one structure is required");
    }

    for (const auto& direction : experimental.directions()) {
        if (!direction.dipDeg.has_value()) {
            throw std::invalid_argument(
                "autoFit3D: every direction in experimental must have dipDeg set (found a "
                "2D-only direction) -- a fixed-angle 3D fit requires genuinely 3D experimental "
                "data");
        }
    }

    const int usableDirections = countUsableDirections(experimental, params.maxLag);
    if (usableDirections < kMinDirectionsForFit3D) {
        throw std::invalid_argument(
            "autoFit3D: at least " + std::to_string(kMinDirectionsForFit3D) +
            " directions with usable lags are required to jointly constrain 3 independent "
            "range magnitudes (found " + std::to_string(usableDirections) + ")");
    }

    std::vector<FitLag3D> lags;
    for (const auto& direction : experimental.directions()) {
        const double dirRad = direction.directionDeg * 3.14159265358979323846 / 180.0;
        const double dipRad = direction.dipDeg.value() * 3.14159265358979323846 / 180.0;
        const double ux = std::cos(dipRad) * std::cos(dirRad);
        const double uy = std::cos(dipRad) * std::sin(dirRad);
        const double uz = std::sin(dipRad);
        for (const auto& bin : direction.lags) {
            if (bin.pairCount == 0) continue;
            if (params.maxLag > 0.0 && bin.meanDistance > params.maxLag) continue;
            lags.push_back({bin.meanDistance * ux, bin.meanDistance * uy, bin.meanDistance * uz,
                             bin.variogramValue, static_cast<double>(bin.pairCount)});
        }
    }

    const std::size_t numParams = numParamsFor3D(params.structures);
    if (lags.size() < numParams) {
        throw std::invalid_argument(
            "autoFit3D: not enough usable experimental lags (across all directions) for the "
            "requested number of parameters");
    }

    std::vector<double> theta(numParams);
    theta[0] = std::sqrt(std::max(1e-6, params.initialNugget));
    std::size_t idx = 1;
    for (const auto& spec : params.structures) {
        theta[idx] = std::sqrt(std::max(1e-6, spec.initialSill));
        if (spec.type == vw::ModelType::Power) {
            const double e0 = std::clamp(spec.initialRangeMajor, 0.01, 1.99);
            theta[idx + 1] = std::log(e0 / (2.0 - e0));
            idx += 2;
        } else {
            theta[idx + 1] = std::sqrt(std::max(1e-6, spec.initialRangeMajor));
            theta[idx + 2] = std::sqrt(std::max(1e-6, spec.initialRangeMinor));
            theta[idx + 3] = std::sqrt(std::max(1e-6, spec.initialRangeVert));
            idx += 4;
        }
    }

    auto residuals = computeResiduals3D(theta, params.structures, lags);
    double cost = costFromResiduals(residuals);

    double lambda = 1e-3;
    const double nu = 2.0;
    bool converged = false;
    bool stalled = false;
    double initialGradientNorm = 0.0;
    double finalGradientNorm = 0.0;
    int iter = 0;

    for (; iter < params.maxIterations; ++iter) {
        auto J = computeJacobian3D(theta, params.structures, lags);

        const std::size_t n = numParams;
        std::vector<std::vector<double>> JtJ(n, std::vector<double>(n, 0.0));
        std::vector<double> Jtr(n, 0.0);
        for (std::size_t i = 0; i < lags.size(); ++i) {
            for (std::size_t a = 0; a < n; ++a) {
                Jtr[a] += J[i][a] * residuals[i];
                for (std::size_t b = 0; b < n; ++b) {
                    JtJ[a][b] += J[i][a] * J[i][b];
                }
            }
        }

        const double gradientNorm = gradientL2Norm(Jtr);
        if (iter == 0) {
            initialGradientNorm = gradientNorm;
        }
        finalGradientNorm = gradientNorm;

        bool stepAccepted = false;
        for (int attempt = 0; attempt < 30 && !stepAccepted; ++attempt) {
            std::vector<std::vector<double>> A = JtJ;
            for (std::size_t d = 0; d < n; ++d) {
                A[d][d] += lambda * std::max(JtJ[d][d], 1e-12);
            }
            std::vector<double> negJtr(n);
            for (std::size_t a = 0; a < n; ++a) negJtr[a] = -Jtr[a];

            std::vector<double> delta;
            try {
                delta = solveLinearSystem(A, negJtr);
            } catch (const std::runtime_error&) {
                lambda *= nu;
                continue;
            }

            std::vector<double> newTheta(n);
            for (std::size_t a = 0; a < n; ++a) newTheta[a] = theta[a] + delta[a];

            auto newResiduals = computeResiduals3D(newTheta, params.structures, lags);
            const double newCost = costFromResiduals(newResiduals);

            if (newCost < cost) {
                theta = newTheta;
                residuals = newResiduals;
                const double improvement = cost - newCost;
                cost = newCost;
                lambda = std::max(lambda / nu, 1e-12);
                stepAccepted = true;
                if (improvement < 1e-12 * (cost + 1e-12)) {
                    const bool gradientVanished =
                        gradientNorm < kGradientRelativeTolerance * initialGradientNorm +
                                           kGradientAbsoluteFloor;
                    if (gradientVanished) {
                        converged = true;
                    } else {
                        stalled = true;
                    }
                }
            } else {
                lambda *= nu;
            }
        }

        if (!stepAccepted || converged || stalled) {
            break;
        }
    }

    AutoFitResult result;
    result.model = buildModel3D(theta, params.structures);
    result.finalCost = cost;
    result.finalGradientNorm = finalGradientNorm;
    result.iterations = iter;
    result.converged = converged;
    result.stalled = stalled;
    return result;
}

} // namespace vw::model
