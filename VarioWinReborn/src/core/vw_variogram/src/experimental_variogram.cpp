// VarioWinReborn/src/core/vw_variogram/src/experimental_variogram.cpp
#include "vw/variogram/experimental_variogram.hpp"

#include <cmath>

namespace vw::variogram {

namespace {

constexpr double kPi = 3.14159265358979323846;

int findLagBin(double h, double lagSpacing, double lagTolerance, int numLags) {
    for (int k = 0; k < numLags; ++k) {
        const double nominal = k * lagSpacing;
        const double lo = (k == 0) ? 0.0 : (nominal - lagTolerance);
        const double hi = nominal + lagTolerance;
        if (h >= lo && h <= hi) {
            return k;
        }
    }
    return -1;
}

} // namespace

vw::ExperimentalVariogram computeExperimentalVariogram(const Dataset& dataset,
                                                         int variableIndex,
                                                         const ComputeParams& params) {
    const double lagTolerance =
        (params.lagTolerance > 0.0) ? params.lagTolerance : (0.5 * params.lagSpacing);
    const auto& points = dataset.points();
    const std::size_t n = points.size();
    const auto vi = static_cast<std::size_t>(variableIndex);

    vw::ExperimentalVariogram result;

    for (const auto& dir : params.directions) {
        const double dirRad = dir.directionDeg * kPi / 180.0;
        const double ux = std::cos(dirRad);
        const double uy = std::sin(dirRad);
        const double cosTolerance = std::cos(dir.angleToleranceDeg * kPi / 180.0);

        std::vector<double> sumH(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumWSq(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumW(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<std::size_t> count(static_cast<std::size_t>(params.numLags), 0);

        for (std::size_t i = 0; i < n; ++i) {
            for (std::size_t j = i + 1; j < n; ++j) {
                const double dx = points[j].x - points[i].x;
                const double dy = points[j].y - points[i].y;
                const double h = std::sqrt(dx * dx + dy * dy);

                if (h > 0.0) {
                    const double cosTheta = (dx * ux + dy * uy) / h;
                    if (std::abs(cosTheta) < cosTolerance) {
                        continue;
                    }
                }

                const int bin = findLagBin(h, params.lagSpacing, lagTolerance, params.numLags);
                if (bin < 0) {
                    continue;
                }

                const double wi = points[i].weight;
                const double wj = points[j].weight;
                const double diff = points[i].values[vi] - points[j].values[vi];
                const double pairWeight = wi * wj;

                sumH[static_cast<std::size_t>(bin)] += h;
                sumWSq[static_cast<std::size_t>(bin)] += pairWeight * diff * diff;
                sumW[static_cast<std::size_t>(bin)] += pairWeight;
                count[static_cast<std::size_t>(bin)] += 1;
            }
        }

        vw::DirectionalVariogram directional;
        directional.directionDeg = dir.directionDeg;
        for (int k = 0; k < params.numLags; ++k) {
            const auto uk = static_cast<std::size_t>(k);
            vw::VariogramLagBin lag;
            lag.pairCount = count[uk];
            lag.meanDistance = (count[uk] > 0) ? (sumH[uk] / count[uk]) : 0.0;
            lag.variogramValue = (sumW[uk] > 0.0) ? (sumWSq[uk] / (2.0 * sumW[uk])) : 0.0;
            directional.lags.push_back(lag);
        }
        result.addDirection(directional);
    }

    return result;
}

} // namespace vw::variogram
