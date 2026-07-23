// VarioWinReborn/src/core/vw_transform/src/data_transform.cpp
#include "vw/transform/data_transform.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <sstream>
#include <stdexcept>

namespace vw::transform {

std::vector<double> applyLogTransform(const std::vector<double>& values, double shift) {
    std::vector<double> result(values.size());
    for (std::size_t i = 0; i < values.size(); ++i) {
        const double shifted = values[i] + shift;
        if (shifted <= 0.0) {
            std::ostringstream msg;
            msg << "Log transform requires value + shift > 0 for every point; point " << i
                << " has value " << values[i] << " and shift " << shift
                << " (value + shift = " << shifted
                << "). Increase the shift, or use the Normal Score transform instead.";
            throw std::invalid_argument(msg.str());
        }
        result[i] = std::log(shifted);
    }
    return result;
}

double inverseNormalCdf(double p) {
    // Acklam's rational approximation to the standard normal inverse CDF
    // (public domain; Peter J. Acklam's widely-reproduced algorithm/
    // coefficients). Central-region coefficients (a/b) and tail-region
    // coefficients (c/d):
    static const double a[6] = {-3.969683028665376e+01, 2.209460984245205e+02,
                                 -2.759285104469687e+02, 1.383577518672690e+02,
                                 -3.066479806614716e+01, 2.506628277459239e+00};
    static const double b[5] = {-5.447609879822406e+01, 1.615858368580409e+02,
                                 -1.556989798598866e+02, 6.680131188771972e+01,
                                 -1.328068155288572e+01};
    static const double c[6] = {-7.784894002430293e-03, -3.223964580411365e-01,
                                 -2.400758277161838e+00, -2.549732539343734e+00,
                                 4.374664141464968e+00,  2.938163982698783e+00};
    static const double d[4] = {7.784695709041462e-03, 3.224671290700398e-01,
                                 2.445134137142996e+00, 3.754408661907416e+00};

    constexpr double pLow = 0.02425;
    constexpr double pHigh = 1.0 - pLow;

    if (p < pLow) {
        const double q = std::sqrt(-2.0 * std::log(p));
        return (((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5]) /
               ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1.0);
    }
    if (p <= pHigh) {
        const double q = p - 0.5;
        const double r = q * q;
        return (((((a[0] * r + a[1]) * r + a[2]) * r + a[3]) * r + a[4]) * r + a[5]) * q /
               (((((b[0] * r + b[1]) * r + b[2]) * r + b[3]) * r + b[4]) * r + 1.0);
    }
    const double q = std::sqrt(-2.0 * std::log(1.0 - p));
    return -(((((c[0] * q + c[1]) * q + c[2]) * q + c[3]) * q + c[4]) * q + c[5]) /
            ((((d[0] * q + d[1]) * q + d[2]) * q + d[3]) * q + 1.0);
}

std::vector<double> applyNormalScoreTransform(
    const std::vector<double>& values, const std::vector<double>& weights,
    std::vector<NormalScoreLookupEntry>* lookupTableOut) {
    if (weights.size() != values.size()) {
        std::ostringstream msg;
        msg << "Normal score transform requires weights.size() == values.size(); got "
            << values.size() << " value(s) and " << weights.size() << " weight(s).";
        throw std::invalid_argument(msg.str());
    }
    for (std::size_t i = 0; i < weights.size(); ++i) {
        if (weights[i] <= 0.0) {
            std::ostringstream msg;
            msg << "Normal score transform requires every weight to be strictly positive; point "
                << i << " has weight " << weights[i]
                << ". Remove zero/negative-weight points before transforming.";
            throw std::invalid_argument(msg.str());
        }
    }

    const std::size_t n = values.size();
    std::vector<double> transformed(n, 0.0);
    if (lookupTableOut) {
        lookupTableOut->clear();
    }
    if (n == 0) {
        return transformed;
    }

    std::vector<std::size_t> order(n);
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(),
              [&values](std::size_t lhs, std::size_t rhs) { return values[lhs] < values[rhs]; });

    double totalWeight = 0.0;
    for (double w : weights) {
        totalWeight += w;
    }

    std::size_t i = 0;
    double cumWeight = 0.0;
    while (i < n) {
        std::size_t j = i;
        double tieWeight = 0.0;
        // order is sorted by value, so all points tied with order[i] are
        // contiguous starting at i.
        while (j < n && values[order[j]] == values[order[i]]) {
            tieWeight += weights[order[j]];
            ++j;
        }

        const double p = (cumWeight + 0.5 * tieWeight) / totalWeight;
        const double z = inverseNormalCdf(p);
        for (std::size_t k = i; k < j; ++k) {
            transformed[order[k]] = z;
        }
        if (lookupTableOut) {
            lookupTableOut->push_back(NormalScoreLookupEntry{values[order[i]], z});
        }

        cumWeight += tieWeight;
        i = j;
    }

    return transformed;
}

} // namespace vw::transform
