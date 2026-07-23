// VarioWinReborn/src/core/vw_model/src/ordinary_kriging.cpp
#include "vw/model/ordinary_kriging.hpp"

#include <cmath>
#include <stdexcept>
#include <utility>

namespace vw::model {

namespace {

// Gaussian elimination with partial pivoting for a small dense symmetric
// system A*x=b. A fresh copy of the same algorithm privately used in
// auto_fit.cpp (that copy is anonymous-namespace-local to that translation
// unit and not declared in auto_fit.hpp, so it cannot be reused directly
// here without changing auto_fit.cpp's module boundary -- see the design
// doc's "reusable solver?" investigation for why a fresh copy was chosen
// instead). A is passed by value (modified in place); throws on a
// near-singular pivot.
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
        if (maxAbs < 1e-12) {
            throw std::runtime_error(
                "ordinaryKrigingEstimate: singular kriging system (duplicate/coincident "
                "neighbor locations?)");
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

KrigingResult ordinaryKrigingEstimate(const std::vector<vw::DataPoint>& neighbors,
                                       int variableIndex, double targetX, double targetY,
                                       const vw::VariogramModel& model) {
    if (neighbors.empty()) {
        throw std::invalid_argument("ordinaryKrigingEstimate: neighbors must not be empty");
    }

    const std::size_t n = neighbors.size();
    const std::size_t systemSize = n + 1; // + 1 Lagrange multiplier row/column

    std::vector<std::vector<double>> gamma(systemSize, std::vector<double>(systemSize, 0.0));
    std::vector<double> rhs(systemSize, 0.0);

    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = 0; j < n; ++j) {
            gamma[i][j] = model.evaluate(neighbors[i].x - neighbors[j].x,
                                          neighbors[i].y - neighbors[j].y);
        }
        gamma[i][n] = 1.0;
        gamma[n][i] = 1.0;
        rhs[i] = model.evaluate(neighbors[i].x - targetX, neighbors[i].y - targetY);
    }
    gamma[n][n] = 0.0;
    rhs[n] = 1.0;

    const std::vector<double> solution = solveLinearSystem(gamma, rhs);

    KrigingResult result;
    for (std::size_t i = 0; i < n; ++i) {
        const double weight = solution[i];
        result.estimate +=
            weight * neighbors[i].values.at(static_cast<std::size_t>(variableIndex));
        result.variance += weight * rhs[i];
    }
    result.variance += solution[n]; // + Lagrange multiplier (mu)
    return result;
}

} // namespace vw::model
