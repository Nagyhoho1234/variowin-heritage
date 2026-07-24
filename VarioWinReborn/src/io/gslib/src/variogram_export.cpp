// VarioWinReborn/src/io/gslib/src/variogram_export.cpp
#include "vw/io/gslib/variogram_export.hpp"

#include <cmath>
#include <iomanip>
#include <sstream>

namespace vw::io::gslib {

namespace {

double toGslibAzimuth(double mathAngleDeg) {
    double az = std::fmod(90.0 - mathAngleDeg, 360.0);
    if (az < 0.0) {
        az += 360.0;
    }
    return az;
}

// std::ostringstream's default float formatting drops the trailing ".0" for
// whole numbers (10.0 -> "10"), which breaks the fixed-format GSLIB par-file
// convention every real .par file in this codebase's fixtures follows. Format
// with fixed precision, then trim excess trailing zeros while always keeping
// at least one digit after the decimal point.
std::string formatNumber(double value) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(6) << value;
    std::string s = ss.str();
    const std::size_t dot = s.find('.');
    if (dot != std::string::npos) {
        std::size_t lastNonZero = s.find_last_not_of('0');
        if (lastNonZero == dot) {
            lastNonZero = dot + 1;
        }
        s.erase(lastNonZero + 1);
    }
    return s;
}

} // namespace

std::string formatVariogramModel(const VariogramModel& model) {
    std::ostringstream out;
    out << model.structures().size() << "    " << formatNumber(model.nugget())
        << "                       \\nst, nugget effect\n";

    for (const auto& s : model.structures()) {
        const double ang1 = toGslibAzimuth(s.angleDeg);
        out << gslibModelCode(s.type) << "    " << formatNumber(s.sill) << "  "
            << formatNumber(ang1) << "   " << formatNumber(s.ang2) << "   "
            << formatNumber(s.ang3) << "             \\it,cc,ang1,ang2,ang3\n";
        out << "         " << formatNumber(s.rangeMajor) << "  "
            << formatNumber(s.rangeMinor) << "  " << formatNumber(s.rangeVert)
            << "        \\a_hmax, a_hmin, a_vert\n";
    }

    // Deliberately not trimming the trailing newline: every structure
    // contributes exactly 2 newlines plus 1 for the nst/nugget line, and
    // multipleStructuresEachGetOwnLinePair asserts that count directly.
    return out.str();
}

} // namespace vw::io::gslib
