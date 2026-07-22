// VarioWinReborn/src/core/vw_types/src/variogram_model.cpp
#include "vw/types/variogram_model.hpp"

#include <cmath>
#include <stdexcept>

namespace vw {

int gslibModelCode(ModelType type) {
    switch (type) {
        case ModelType::Spherical:   return 1;
        case ModelType::Exponential: return 2;
        case ModelType::Gaussian:    return 3;
        case ModelType::Power:       return 4;
        case ModelType::Nugget:
            throw std::invalid_argument(
                "gslibModelCode: nugget has no GSLIB structure code; "
                "use VariogramModel::nugget() instead");
    }
    throw std::invalid_argument("gslibModelCode: unrecognized ModelType");
}

namespace {

double evaluateStructure(const NestedStructure& s, double h) {
    if (h <= 0.0) {
        return 0.0;
    }
    switch (s.type) {
        case ModelType::Spherical: {
            if (h >= s.rangeMajor) {
                return s.sill;
            }
            const double hr = h / s.rangeMajor;
            return s.sill * (1.5 * hr - 0.5 * hr * hr * hr);
        }
        case ModelType::Exponential:
            return s.sill * (1.0 - std::exp(-3.0 * h / s.rangeMajor));
        case ModelType::Gaussian: {
            const double hr = h / s.rangeMajor;
            return s.sill * (1.0 - std::exp(-3.0 * hr * hr));
        }
        case ModelType::Power:
            return s.sill * std::pow(h, s.rangeMajor);
        case ModelType::Nugget:
            return 0.0;
    }
    return 0.0;
}

} // namespace

void VariogramModel::addStructure(NestedStructure structure) {
    structures_.push_back(structure);
}

double VariogramModel::evaluate(double lag) const {
    if (lag <= 0.0) {
        return 0.0;
    }
    double total = nugget_;
    for (const auto& s : structures_) {
        total += evaluateStructure(s, lag);
    }
    return total;
}

} // namespace vw
