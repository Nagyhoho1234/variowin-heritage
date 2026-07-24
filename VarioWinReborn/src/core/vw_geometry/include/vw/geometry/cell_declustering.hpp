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

// 3D generalization of cellWeightsForSize above -- identical per-cell-size
// weighting logic (declus.f's algorithm), extended with a Z axis (zmin/zmax,
// cellSizeZ, and a 3-way (icx,icy,icz) cell key). Every point in `points`
// MUST have z set -- only called by declusterCell below when
// dataset.is3D() is true, which guarantees this.
std::vector<double> cellWeightsForSize3D(const std::vector<DataPoint>& points,
                                          double cellSizeX, double cellSizeY, double cellSizeZ,
                                          int numOffsets);

struct CellDeclusterParams {
    int numCellSizes = 10;   // GSLIB's "ncell": grid has numCellSizes+1 candidate sizes
    double minCellSize = 1.0;
    double maxCellSize = 10.0;
    int numOffsets = 4;
    double anisotropyY = 1.0; // ycs = anisotropyY * cellSizeX
    bool minimize = true;     // true: pick cell size minimizing declustered mean
    // zcs = anisotropyZ * cellSizeX, mirroring anisotropyY above. Only
    // consulted when declusterCell's input dataset is 3D (Dataset::is3D());
    // ignored for a 2D dataset.
    double anisotropyZ = 1.0;
};

struct CellDeclusterResult {
    std::vector<double> weights;    // final weights, rescaled to sum to N
    double bestCellSize = 0.0;
    double declusteredMean = 0.0;
    std::vector<std::pair<double, double>> curve; // (cellSize, declusteredMean) per candidate
};

// Dispatches to cellWeightsForSize3D (3D) or cellWeightsForSize (2D,
// UNCHANGED) based on dataset.is3D() -- see cell_declustering.cpp for the
// single dispatch point.
CellDeclusterResult declusterCell(const Dataset& dataset, int variableIndex,
                                   const CellDeclusterParams& params);

} // namespace vw::geometry
