// VarioWinReborn/src/core/vw_geometry/include/vw/geometry/polygon_declustering.hpp
#pragma once

#include <vector>

#include "vw/types/dataset.hpp"

namespace vw::geometry {

// Polygonal (Voronoi/Thiessen) declustering: each point's weight is
// proportional to the area of its Voronoi cell, clipped to the convex hull
// of all points, normalized so weights sum to dataset.pointCount().
// Throws std::runtime_error for fewer than 3 points or a degenerate Voronoi
// diagram (e.g. exact duplicate coordinates — not currently handled).
std::vector<double> declusterPolygon(const Dataset& dataset);

} // namespace vw::geometry
