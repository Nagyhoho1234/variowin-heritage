// VarioWinReborn/src/core/vw_model/src/auto_fit.cpp
#include "vw/model/auto_fit.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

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
                    converged = true;
                }
            } else {
                lambda *= nu;
            }
        }

        if (!stepAccepted || converged) {
            break;
        }
    }

    AutoFitResult result;
    result.model = buildModel(theta, types);
    result.finalCost = cost;
    result.iterations = iter;
    result.converged = converged;
    return result;
}

} // namespace vw::model
