// VarioWinReborn/src/core/vw_geometry/src/cell_declustering.cpp
#include "vw/geometry/cell_declustering.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <tuple>

namespace vw::geometry {

std::vector<double> cellWeightsForSize(const std::vector<DataPoint>& points,
                                        double cellSizeX, double cellSizeY,
                                        int numOffsets) {
    const std::size_t n = points.size();
    std::vector<double> weights(n, 0.0);
    if (n == 0 || cellSizeX <= 0.0 || cellSizeY <= 0.0 || numOffsets <= 0) {
        return weights;
    }

    double xmin = std::numeric_limits<double>::max();
    double ymin = std::numeric_limits<double>::max();
    double xmax = std::numeric_limits<double>::lowest();
    double ymax = std::numeric_limits<double>::lowest();
    for (const auto& p : points) {
        xmin = std::min(xmin, p.x);
        ymin = std::min(ymin, p.y);
        xmax = std::max(xmax, p.x);
        ymax = std::max(ymax, p.y);
    }

    const double xo1 = xmin - 0.01;
    const double yo1 = ymin - 0.01;
    const double xfac = std::min(cellSizeX / numOffsets,
                                  0.5 * std::max(xmax - xmin, 1e-9));
    const double yfac = std::min(cellSizeY / numOffsets,
                                  0.5 * std::max(ymax - ymin, 1e-9));

    for (int kp = 1; kp <= numOffsets; ++kp) {
        const double xo = xo1 - (kp - 1) * xfac;
        const double yo = yo1 - (kp - 1) * yfac;

        std::vector<long long> cellOf(n);
        std::map<long long, int> countInCell;
        for (std::size_t i = 0; i < n; ++i) {
            const long long icx = static_cast<long long>((points[i].x - xo) / cellSizeX);
            const long long icy = static_cast<long long>((points[i].y - yo) / cellSizeY);
            // Pack (icx, icy) into one key; offset by a large constant so
            // negative indices (shouldn't occur given xo1 < xmin) stay ordered.
            const long long key = (icx << 32) ^ (icy & 0xffffffffLL);
            cellOf[i] = key;
            countInCell[key] += 1;
        }

        double sumInvCount = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            sumInvCount += 1.0 / countInCell[cellOf[i]];
        }
        const double normalizer = 1.0 / sumInvCount;

        for (std::size_t i = 0; i < n; ++i) {
            weights[i] += (1.0 / countInCell[cellOf[i]]) * normalizer;
        }
    }

    return weights;
}

std::vector<double> cellWeightsForSize3D(const std::vector<DataPoint>& points,
                                          double cellSizeX, double cellSizeY, double cellSizeZ,
                                          int numOffsets) {
    const std::size_t n = points.size();
    std::vector<double> weights(n, 0.0);
    if (n == 0 || cellSizeX <= 0.0 || cellSizeY <= 0.0 || cellSizeZ <= 0.0 || numOffsets <= 0) {
        return weights;
    }

    double xmin = std::numeric_limits<double>::max();
    double ymin = std::numeric_limits<double>::max();
    double zmin = std::numeric_limits<double>::max();
    double xmax = std::numeric_limits<double>::lowest();
    double ymax = std::numeric_limits<double>::lowest();
    double zmax = std::numeric_limits<double>::lowest();
    for (const auto& p : points) {
        xmin = std::min(xmin, p.x);
        ymin = std::min(ymin, p.y);
        zmin = std::min(zmin, p.z.value());
        xmax = std::max(xmax, p.x);
        ymax = std::max(ymax, p.y);
        zmax = std::max(zmax, p.z.value());
    }

    const double xo1 = xmin - 0.01;
    const double yo1 = ymin - 0.01;
    const double zo1 = zmin - 0.01;
    const double xfac = std::min(cellSizeX / numOffsets,
                                  0.5 * std::max(xmax - xmin, 1e-9));
    const double yfac = std::min(cellSizeY / numOffsets,
                                  0.5 * std::max(ymax - ymin, 1e-9));
    const double zfac = std::min(cellSizeZ / numOffsets,
                                  0.5 * std::max(zmax - zmin, 1e-9));

    for (int kp = 1; kp <= numOffsets; ++kp) {
        const double xo = xo1 - (kp - 1) * xfac;
        const double yo = yo1 - (kp - 1) * yfac;
        const double zo = zo1 - (kp - 1) * zfac;

        std::vector<std::tuple<long long, long long, long long>> cellOf(n);
        std::map<std::tuple<long long, long long, long long>, int> countInCell;
        for (std::size_t i = 0; i < n; ++i) {
            const long long icx = static_cast<long long>((points[i].x - xo) / cellSizeX);
            const long long icy = static_cast<long long>((points[i].y - yo) / cellSizeY);
            const long long icz = static_cast<long long>((points[i].z.value() - zo) / cellSizeZ);
            const auto key = std::make_tuple(icx, icy, icz);
            cellOf[i] = key;
            countInCell[key] += 1;
        }

        double sumInvCount = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            sumInvCount += 1.0 / countInCell[cellOf[i]];
        }
        const double normalizer = 1.0 / sumInvCount;

        for (std::size_t i = 0; i < n; ++i) {
            weights[i] += (1.0 / countInCell[cellOf[i]]) * normalizer;
        }
    }

    return weights;
}

CellDeclusterResult declusterCell(const Dataset& dataset, int variableIndex,
                                   const CellDeclusterParams& params) {
    const auto& points = dataset.points();
    const std::size_t n = points.size();

    CellDeclusterResult result;
    result.weights.assign(n, 1.0);
    if (n == 0) {
        return result;
    }

    const double xinc = (params.numCellSizes > 0)
        ? (params.maxCellSize - params.minCellSize) / params.numCellSizes
        : 0.0;

    double bestMean = params.minimize ? std::numeric_limits<double>::max()
                                       : std::numeric_limits<double>::lowest();
    std::vector<double> bestWeights;
    double bestSize = params.minCellSize;

    // Hoisted out of the loop below: is3D() is a pure query over an unchanging
    // dataset, so it need only be evaluated once rather than once per candidate cell size.
    const bool datasetIs3D = dataset.is3D();

    double cellSizeX = params.minCellSize - xinc;
    for (int lp = 0; lp <= params.numCellSizes; ++lp) {
        cellSizeX += xinc;
        const double cellSizeY = params.anisotropyY * cellSizeX;
        const double cellSizeZ = params.anisotropyZ * cellSizeX;
        if (cellSizeX <= 0.0) {
            continue;
        }

        // Only dispatch point: everything else in this loop is
        // dimension-agnostic. cellWeightsForSize (the 2D function) is
        // called with EXACTLY the same arguments as before this task, so
        // the 2D path's output is unchanged by construction.
        auto weights = datasetIs3D
            ? cellWeightsForSize3D(points, cellSizeX, cellSizeY, cellSizeZ, params.numOffsets)
            : cellWeightsForSize(points, cellSizeX, cellSizeY, params.numOffsets);

        double sumW = 0.0, sumWV = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            sumW += weights[i];
            sumWV += weights[i] * points[i].values[static_cast<std::size_t>(variableIndex)];
        }
        const double mean = (sumW > 0.0) ? (sumWV / sumW) : 0.0;
        result.curve.emplace_back(cellSizeX, mean);

        const bool better = params.minimize ? (mean < bestMean) : (mean > bestMean);
        if (better || params.numCellSizes == 0) {
            bestMean = mean;
            bestWeights = weights;
            bestSize = cellSizeX;
        }
    }

    if (bestWeights.empty()) {
        return result;
    }

    double sumBest = 0.0;
    for (double w : bestWeights) sumBest += w;
    const double facto = (sumBest > 0.0) ? (static_cast<double>(n) / sumBest) : 1.0;

    result.weights.resize(n);
    for (std::size_t i = 0; i < n; ++i) {
        result.weights[i] = bestWeights[i] * facto;
    }
    result.bestCellSize = bestSize;
    result.declusteredMean = bestMean;
    return result;
}

} // namespace vw::geometry
