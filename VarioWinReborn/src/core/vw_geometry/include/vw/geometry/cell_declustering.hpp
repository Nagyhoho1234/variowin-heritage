// VarioWinReborn/src/core/vw_geometry/include/vw/geometry/cell_declustering.hpp
#pragma once

#include <cstddef>
#include <utility>
#include <vector>

#include "vw/types/dataset.hpp"

namespace vw::geometry {

// Returns one unnormalized weight per point in `points`, summed over
// `numOffsets` deterministic origin-offset replicates, for a single cell size
// (cellSizeX by cellSizeY). Direct port of declus.f's per-cell-size inner loop.
std::vector<double> cellWeightsForSize(const std::vector<DataPoint>& points,
                                        double cellSizeX, double cellSizeY,
                                        int numOffsets);

struct CellDeclusterParams {
    int numCellSizes = 10;   // GSLIB's "ncell": grid has numCellSizes+1 candidate sizes
    double minCellSize = 1.0;
    double maxCellSize = 10.0;
    int numOffsets = 4;
    double anisotropyY = 1.0; // ycs = anisotropyY * cellSizeX
    bool minimize = true;     // true: pick cell size minimizing declustered mean
};

struct CellDeclusterResult {
    std::vector<double> weights;    // final weights, rescaled to sum to N
    double bestCellSize = 0.0;
    double declusteredMean = 0.0;
    std::vector<std::pair<double, double>> curve; // (cellSize, declusteredMean) per candidate
};

CellDeclusterResult declusterCell(const Dataset& dataset, int variableIndex,
                                   const CellDeclusterParams& params);

} // namespace vw::geometry
