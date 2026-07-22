// VarioWinReborn/src/io/legacy/include/vw/io/legacy/surfer_grd.hpp
#pragma once

#include <string>

#include "vw/types/grid2d.hpp"

namespace vw::io {

// Reads a Surfer DSAA ASCII grid file. Throws std::runtime_error on a missing
// file, a header not starting with "DSAA", or a row with the wrong value
// count. The zlo/zhi header line is parsed for validity only; Grid2D doesn't
// store a separate z-range, so those two numbers aren't otherwise used.
vw::Grid2D readSurferGrd(const std::string& path);

// Writes a Surfer DSAA ASCII grid file. zlo/zhi are recomputed from the grid's
// actual non-blank values (Grid2D::blankValue() cells are excluded from that
// min/max, matching Surfer's own convention for blanked cells).
void writeSurferGrd(const std::string& path, const vw::Grid2D& grid);

} // namespace vw::io
