// VarioWinReborn/src/io/gslib/include/vw/io/gslib/variogram_export.hpp
#pragma once

#include <string>

#include "vw/types/variogram_model.hpp"

namespace vw::io::gslib {

// Formats a VariogramModel as GSLIB's variogram parameter block:
//   nst  nugget
//   it   cc   ang1  ang2  ang3
//        a_hmax  a_hmin  a_vert
// repeated per structure. ang1 is converted from this codebase's math
// convention (0=East, CCW+) to GSLIB's compass-azimuth convention (0=North,
// CW+) via gslib_ang1 = fmod(90 - angleDeg + 360, 360). ang2/ang3 (dip/plunge)
// and a_vert are always emitted as 0.0 / rangeMajor — this codebase is 2D-only
// in this plan.
std::string formatVariogramModel(const VariogramModel& model);

} // namespace vw::io::gslib
