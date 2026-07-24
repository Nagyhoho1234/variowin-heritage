// VarioWinReborn/src/core/vw_variogram/src/experimental_variogram.cpp
#include "vw/variogram/experimental_variogram.hpp"

#include <cmath>
#include <stdexcept>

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

// 3D counterpart of computeExperimentalVariogram's 2D loop below -- same
// tolerance-cone/binning/tail-head/madogram logic, extended with a z
// coordinate: the unit search vector is built from (directionDeg, dipDeg)
// instead of directionDeg alone, and lag distance is
// sqrt(dx^2+dy^2+dz^2) instead of sqrt(dx^2+dy^2). Deliberately a SEPARATE
// function rather than a modification of the existing 2D loop, so the 2D
// path stays byte-for-byte unchanged (this plan's Global Constraints).
// Every point in dataset.points() MUST have z set -- only called when
// dataset.is3D() is true (checked by the dispatcher below), and every
// direction MUST have dipDeg set (checked by the same dispatcher).
vw::ExperimentalVariogram computeExperimentalVariogram3D(const Dataset& dataset,
                                                           int variableIndex,
                                                           const ComputeParams& params) {
    const double lagTolerance =
        (params.lagTolerance > 0.0) ? params.lagTolerance : (0.5 * params.lagSpacing);
    const auto& points = dataset.points();
    const std::size_t n = points.size();
    const auto vi = static_cast<std::size_t>(variableIndex);

    vw::ExperimentalVariogram result;

    for (const auto& dir : params.directions) {
        // Unit search vector: dip=0 reduces exactly to the 2D (ux,uy)
        // vector below (uz=0, cos(dip)=1), the required 2D-reduction
        // property. dip=90 (straight up/down) collapses ux=uy=0
        // regardless of azimuth, since cos(90)=0.
        const vw::UnitVector3 u = vw::unitVectorFromAzimuthDip(dir.directionDeg, dir.dipDeg.value());
        const double ux = u.x;
        const double uy = u.y;
        const double uz = u.z;
        const double cosTolerance = std::cos(dir.angleToleranceDeg * kPi / 180.0);

        std::vector<double> sumH(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumWSq(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumW(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<std::size_t> count(static_cast<std::size_t>(params.numLags), 0);

        std::vector<double> sumTail(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumTailSq(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumHead(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumHeadSq(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumAbsDiff(static_cast<std::size_t>(params.numLags), 0.0);

        for (std::size_t i = 0; i < n; ++i) {
            for (std::size_t j = i + 1; j < n; ++j) {
                const double dx = points[j].x - points[i].x;
                const double dy = points[j].y - points[i].y;
                const double dz = points[j].z.value() - points[i].z.value();
                const double h = std::sqrt(dx * dx + dy * dy + dz * dz);

                if (h > 0.0) {
                    const double cosTheta = (dx * ux + dy * uy + dz * uz) / h;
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
                const double pairWeight = wi * wj;

                double zTail = points[i].values[vi];
                double zHead = points[j].values[vi];
                if (h > 0.0) {
                    const double alongDirection = dx * ux + dy * uy + dz * uz;
                    if (alongDirection < 0.0) {
                        std::swap(zTail, zHead);
                    }
                }

                const double diff = points[i].values[vi] - points[j].values[vi];
                const std::size_t ubin = static_cast<std::size_t>(bin);

                sumH[ubin] += h;
                sumWSq[ubin] += pairWeight * diff * diff;
                sumW[ubin] += pairWeight;
                count[ubin] += 1;

                sumTail[ubin] += pairWeight * zTail;
                sumTailSq[ubin] += pairWeight * zTail * zTail;
                sumHead[ubin] += pairWeight * zHead;
                sumHeadSq[ubin] += pairWeight * zHead * zHead;
                sumAbsDiff[ubin] += pairWeight * std::abs(zHead - zTail);
            }
        }

        vw::DirectionalVariogram directional;
        directional.directionDeg = dir.directionDeg;
        directional.dipDeg = dir.dipDeg;
        for (int k = 0; k < params.numLags; ++k) {
            const auto uk = static_cast<std::size_t>(k);
            vw::VariogramLagBin lag;
            lag.pairCount = count[uk];
            lag.meanDistance = (count[uk] > 0) ? (sumH[uk] / count[uk]) : 0.0;
            lag.variogramValue = (sumW[uk] > 0.0) ? (sumWSq[uk] / (2.0 * sumW[uk])) : 0.0;

            if (sumW[uk] > 0.0) {
                lag.meanTail = sumTail[uk] / sumW[uk];
                lag.meanHead = sumHead[uk] / sumW[uk];
                lag.varTail = (sumTailSq[uk] / sumW[uk]) - (lag.meanTail * lag.meanTail);
                lag.varHead = (sumHeadSq[uk] / sumW[uk]) - (lag.meanHead * lag.meanHead);
                lag.madogramValue = sumAbsDiff[uk] / (2.0 * sumW[uk]);

                const double avgVar = (lag.varTail + lag.varHead) / 2.0;
                const double meanDiff = lag.meanTail - lag.meanHead;
                lag.covarianceValue = avgVar + (meanDiff * meanDiff) / 2.0 - lag.variogramValue;

                const double denom = std::sqrt(lag.varTail * lag.varHead);
                if (denom > 0.0) {
                    lag.correlogramValue = lag.covarianceValue / denom;
                    lag.stdVariogramValue = lag.variogramValue / denom;
                }
            }

            directional.lags.push_back(lag);
        }
        result.addDirection(directional);
    }

    return result;
}

} // namespace

vw::ExperimentalVariogram computeExperimentalVariogram(const Dataset& dataset,
                                                         int variableIndex,
                                                         const ComputeParams& params) {
    // Hoisted out of the loop below: is3D() is a pure query over an unchanging
    // dataset, so it need only be evaluated once rather than once per direction.
    const bool datasetIs3D = dataset.is3D();
    for (const auto& dir : params.directions) {
        if (datasetIs3D != dir.dipDeg.has_value()) {
            throw std::invalid_argument(
                "computeExperimentalVariogram: a 3D dataset requires every direction to have "
                "dipDeg set, and a 2D dataset requires none of them to -- mixing 2D and 3D "
                "directions against one dataset is ambiguous (which vertical slice?) and not "
                "allowed");
        }
    }

    if (datasetIs3D) {
        return computeExperimentalVariogram3D(dataset, variableIndex, params);
    }

    // --- Everything below this point is the pre-existing 2D path, BYTE-FOR-
    // BYTE UNCHANGED from before this plan. ---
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

        // New accumulators for tail("-h")/head("+h") stats and madogram:
        std::vector<double> sumTail(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumTailSq(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumHead(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumHeadSq(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumAbsDiff(static_cast<std::size_t>(params.numLags), 0.0);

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
                const double pairWeight = wi * wj;

                // Canonicalize tail/head by direction: head is the point
                // reached by moving along +direction from tail. For h==0 the
                // direction is undefined; keep i as tail arbitrarily (doesn't
                // affect the symmetric derived formulas -- see plan header).
                double zTail = points[i].values[vi];
                double zHead = points[j].values[vi];
                if (h > 0.0) {
                    const double alongDirection = dx * ux + dy * uy;
                    if (alongDirection < 0.0) {
                        std::swap(zTail, zHead);
                    }
                }

                const double diff = points[i].values[vi] - points[j].values[vi];
                const std::size_t ubin = static_cast<std::size_t>(bin);

                sumH[ubin] += h;
                sumWSq[ubin] += pairWeight * diff * diff;
                sumW[ubin] += pairWeight;
                count[ubin] += 1;

                sumTail[ubin] += pairWeight * zTail;
                sumTailSq[ubin] += pairWeight * zTail * zTail;
                sumHead[ubin] += pairWeight * zHead;
                sumHeadSq[ubin] += pairWeight * zHead * zHead;
                sumAbsDiff[ubin] += pairWeight * std::abs(zHead - zTail);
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

            if (sumW[uk] > 0.0) {
                lag.meanTail = sumTail[uk] / sumW[uk];
                lag.meanHead = sumHead[uk] / sumW[uk];
                lag.varTail = (sumTailSq[uk] / sumW[uk]) - (lag.meanTail * lag.meanTail);
                lag.varHead = (sumHeadSq[uk] / sumW[uk]) - (lag.meanHead * lag.meanHead);
                lag.madogramValue = sumAbsDiff[uk] / (2.0 * sumW[uk]);

                const double avgVar = (lag.varTail + lag.varHead) / 2.0;
                const double meanDiff = lag.meanTail - lag.meanHead;
                lag.covarianceValue = avgVar + (meanDiff * meanDiff) / 2.0 - lag.variogramValue;

                const double denom = std::sqrt(lag.varTail * lag.varHead);
                if (denom > 0.0) {
                    lag.correlogramValue = lag.covarianceValue / denom;
                    lag.stdVariogramValue = lag.variogramValue / denom;
                }
            }

            directional.lags.push_back(lag);
        }
        result.addDirection(directional);
    }

    return result;
}

} // namespace vw::variogram
