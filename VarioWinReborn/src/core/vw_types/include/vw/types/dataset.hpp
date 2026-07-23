// VarioWinReborn/src/core/vw_types/include/vw/types/dataset.hpp
#pragma once

#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace vw {

struct DataPoint {
    double x = 0.0;
    double y = 0.0;
    std::vector<double> values;
    double weight = 1.0;
    // Unset (default) means this point is 2D (existing behavior). Placed
    // LAST (not alongside x/y) so every pre-3D 4-argument positional
    // aggregate construction ({x, y, values, weight}) across the existing
    // codebase and test suite keeps compiling and behaving identically --
    // inserting it earlier would silently misassign existing callers'
    // values to the wrong field. A Dataset's points must be homogeneous:
    // either every point has z set, or none of them do (see Dataset's
    // constructor and is3D() below).
    std::optional<double> z = std::nullopt;
};

class Dataset {
public:
    Dataset() = default;
    // Throws std::invalid_argument if `points` mixes points with and
    // without z set -- a Dataset is either entirely 2D or entirely 3D,
    // never a mix (per the design spec: "not silently truncated to 2D or
    // silently promoted to 3D with a fabricated Z").
    Dataset(std::vector<std::string> variableNames, std::vector<DataPoint> points);

    const std::vector<std::string>& variableNames() const { return variableNames_; }
    const std::vector<DataPoint>& points() const { return points_; }
    std::vector<DataPoint>& points() { return points_; }

    std::size_t variableCount() const { return variableNames_.size(); }
    std::size_t pointCount() const { return points_.size(); }

    // True only when this dataset is non-empty and every point has z set.
    // False for an empty dataset (there is no point to be 3D). Performs a
    // full O(n) homogeneity scan on every call -- it does NOT merely trust
    // the constructor's invariant, because the mutable points() accessor
    // below lets callers break that invariant after construction. If a
    // broken (mixed 2D/3D) invariant is detected, throws
    // std::invalid_argument, matching the constructor's own convention for
    // reporting mixed-dimensionality data rather than silently returning a
    // stale/majority answer.
    bool is3D() const;

    // Throws std::invalid_argument if weights.size() != pointCount().
    void setWeights(const std::vector<double>& weights);

private:
    std::vector<std::string> variableNames_;
    std::vector<DataPoint> points_;
};

} // namespace vw
