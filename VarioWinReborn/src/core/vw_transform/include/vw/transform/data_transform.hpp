// VarioWinReborn/src/core/vw_transform/include/vw/transform/data_transform.hpp
#pragma once

#include <cstddef>
#include <vector>

namespace vw::transform {

enum class TransformKind { None, Log, NormalScore };

// One (originalValue, transformedValue) sample of the forward normal-score
// mapping, sorted by originalValue ascending, with duplicate originalValues
// collapsed to a single entry (tied points all receive the same transformed
// value under the average-rank convention -- see applyNormalScoreTransform).
// Stored to enable a possible future back-transform (linear interpolation
// between entries); nothing in this codebase consumes it yet -- see the
// design doc's "Forward-only, no back-transform bookkeeping needed today".
struct NormalScoreLookupEntry {
    double originalValue = 0.0;
    double transformedValue = 0.0;
};

// Returns ln(value + shift) for every value, same order/size as `values`.
// Throws std::invalid_argument (naming the offending point's index/value) if
// value + shift <= 0 for ANY point -- never silently clamps or skips a
// point, and never mutates/returns a partial result on failure.
std::vector<double> applyLogTransform(const std::vector<double>& values, double shift);

// Rank-based transform to a standard normal distribution, honoring
// per-point weights (weights.size() must equal values.size(); pass all 1.0
// for an unweighted/undeclustered dataset -- the formula below then reduces
// exactly to the standard unweighted (rank - 0.5)/n Hazen plotting
// position). Throws std::invalid_argument if weights.size() != values.size(),
// or if any weight is <= 0 (a non-positive weight would otherwise drive the
// Hazen plotting position to 0, 1, or 0/0, silently propagating NaN/Inf
// through inverseNormalCdf).
//
// Algorithm (matches GSLIB's nscore.f convention):
//   1. Sort points by value ascending.
//   2. Each point's plotting position is
//        p_i = (cumWeightThroughPointI - 0.5 * w_i) / totalWeight
//      the weighted generalization of the classic Hazen (rank-0.5)/n
//      formula.
//   3. Points with EXACTLY equal values are tied: the whole tied group
//      shares one plotting position, at the midpoint of its combined weight
//      mass (equivalently, the average of each member's individual p_i) --
//      the standard "average rank" tie-breaking convention. Every member of
//      a tied group therefore receives an identical transformed value.
//   4. transformedValue_i = inverseNormalCdf(p_i).
//
// Returns the per-point transformed values (same order/size as `values`).
// If lookupTableOut is non-null, it is cleared and filled with the sorted,
// de-duplicated (originalValue, transformedValue) forward mapping (one
// entry per unique original value).
std::vector<double> applyNormalScoreTransform(
    const std::vector<double>& values, const std::vector<double>& weights,
    std::vector<NormalScoreLookupEntry>* lookupTableOut = nullptr);

// Standard normal inverse CDF (probit function), via Acklam's public-domain
// rational approximation (error well under 1e-7 across the full (0,1)
// domain -- more than sufficient for a geostatistical transform, and avoids
// pulling in a statistics library for one function). p must be strictly
// inside (0,1); every caller in this file constructs p to satisfy that by
// construction (a nonempty, positively-weighted applyNormalScoreTransform
// call always produces p in the open interval).
double inverseNormalCdf(double p);

} // namespace vw::transform
