// VarioWinReborn/tests/test_variogram_computation.cpp
#include <QtTest>
#include <cmath>
#include <fstream>
#include <sstream>

#include "vw/io/legacy/geoeas_reader.hpp"
#include "vw/types/dataset.hpp"
#include "vw/variogram/experimental_variogram.hpp"

using vw::DataPoint;
using vw::Dataset;
using vw::io::readGeoEas;
using vw::variogram::ComputeParams;
using vw::variogram::computeExperimentalVariogram;
using vw::variogram::DirectionalParams;

namespace {

// Builds a Dataset from PCA.DAT using EOVX (col 1), EEOVY (col 2) as coordinates
// and X1 (col 3) as the single variable. This column-selection glue is test-only
// scaffolding; the real GUI-driven column picker belongs to the Tab 1 plan.
Dataset loadPcaAsX1Dataset() {
    auto table = readGeoEas("fixtures/PCA.DAT");
    std::vector<DataPoint> points;
    points.reserve(table.rows.size());
    for (const auto& row : table.rows) {
        points.push_back(DataPoint{row[1], row[2], {row[3]}, 1.0});
    }
    return Dataset({"X1"}, points);
}

}

class TestVariogramComputation : public QObject {
    Q_OBJECT
private slots:
    void matchesX1VarPairCountsAtDirectionZero() {
        auto ds = loadPcaAsX1Dataset();

        ComputeParams params;
        params.lagSpacing = 8400.0;
        params.numLags = 11;
        params.directions = {DirectionalParams{0.0, 22.5}};

        auto result = computeExperimentalVariogram(ds, 0, params);

        QCOMPARE(result.directions().size(), std::size_t(1));
        const auto& lags = result.directions()[0].lags;
        QCOMPARE(lags.size(), std::size_t(11));

        // From X1.VAR, Direction: 0 (NPairs column). Exact match is the strong
        // signal this binning is correct; a small consistent offset across all
        // bins points at lagSpacing needing recalibration (see Step 7), not a
        // logic bug. lagSpacing=8400.0 was found by scanning nearby values
        // until all 11 bins matched exactly; the same value also produces an
        // exact match for Direction 90 (see matchesX1VarPairCountsAtDirection90
        // below), so no per-direction tuning was needed.
        const std::vector<std::size_t> expectedPairCounts = {
            29, 256, 400, 530, 615, 574, 599, 475, 270, 162, 77};
        for (std::size_t k = 0; k < expectedPairCounts.size(); ++k) {
            QCOMPARE(lags[k].pairCount, expectedPairCounts[k]);
        }
    }

    void matchesX1VarPairCountsAtDirection90() {
        auto ds = loadPcaAsX1Dataset();

        ComputeParams params;
        params.lagSpacing = 8400.0;
        params.numLags = 11;
        params.directions = {DirectionalParams{90.0, 22.5}};

        auto result = computeExperimentalVariogram(ds, 0, params);

        QCOMPARE(result.directions().size(), std::size_t(1));
        const auto& lags = result.directions()[0].lags;
        QCOMPARE(lags.size(), std::size_t(11));

        // From X1.VAR, Direction: 90 (NPairs column). Same lagSpacing=8400.0
        // as Direction 0 (calibrated by scanning +/-100 around 8400 in steps
        // of 5; 8400.0 was the only value in range giving an exact match for
        // this direction too).
        const std::vector<std::size_t> expectedPairCounts = {
            51, 295, 466, 639, 691, 781, 789, 760, 737, 612, 468};
        for (std::size_t k = 0; k < expectedPairCounts.size(); ++k) {
            QCOMPARE(lags[k].pairCount, expectedPairCounts[k]);
        }
    }

    void matchesX1VarVariogramValuesWithinTolerance() {
        auto ds = loadPcaAsX1Dataset();

        ComputeParams params;
        params.lagSpacing = 8400.0;
        params.numLags = 11;
        params.directions = {DirectionalParams{0.0, 22.5}};

        auto result = computeExperimentalVariogram(ds, 0, params);
        const auto& lags = result.directions()[0].lags;

        // From X1.VAR, Direction: 0 (Variogram column). Pair counts match
        // exactly (previous test) and calibration is complete, so this locks
        // in near-exact reproduction: 0.1% relative tolerance. Actual observed
        // deviation is ~1e-6 relative (attributable only to the fixture file's
        // 6-significant-figure printed rounding), so 0.1% leaves ~1000x margin
        // while still catching any real regression in the computation.
        const std::vector<double> expectedVariogram = {
            8077.02, 11451.6, 9292.25, 9249.86, 13380.7,
            17577.3, 16259.6, 15989.8, 22922.9, 23253.9, 17502.6};
        for (std::size_t k = 0; k < expectedVariogram.size(); ++k) {
            const double tolerance = 0.001 * std::abs(expectedVariogram[k]);
            QVERIFY(qAbs(lags[k].variogramValue - expectedVariogram[k]) < tolerance);
        }
    }

    void matchesX1VarVariogramValuesWithinToleranceAtDirection90() {
        auto ds = loadPcaAsX1Dataset();

        ComputeParams params;
        params.lagSpacing = 8400.0;
        params.numLags = 11;
        params.directions = {DirectionalParams{90.0, 22.5}};

        auto result = computeExperimentalVariogram(ds, 0, params);
        const auto& lags = result.directions()[0].lags;

        // From X1.VAR, Direction: 90 (Variogram column). Same 0.1% relative
        // tolerance rationale as the Direction 0 check above.
        const std::vector<double> expectedVariogram = {
            7156.72, 8874.57, 10294.0, 11850.4, 11216.2,
            13371.7, 13058.8, 13492.3, 14126.5, 13964.2, 13821.2};
        for (std::size_t k = 0; k < expectedVariogram.size(); ++k) {
            const double tolerance = 0.001 * std::abs(expectedVariogram[k]);
            QVERIFY(qAbs(lags[k].variogramValue - expectedVariogram[k]) < tolerance);
        }
    }

    void perpendicularDirectionsGiveDifferentResults() {
        auto ds = loadPcaAsX1Dataset();

        ComputeParams params;
        params.lagSpacing = 8400.0;
        params.numLags = 3;
        params.directions = {
            DirectionalParams{0.0, 22.5},
            DirectionalParams{90.0, 22.5},
        };

        auto result = computeExperimentalVariogram(ds, 0, params);
        QCOMPARE(result.directions().size(), std::size_t(2));
        QVERIFY(result.directions()[0].lags[1].pairCount !=
                result.directions()[1].lags[1].pairCount);
    }

    void zeroDistancePointsFallInLagZero() {
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {0.0, 0.0, {3.0}, 1.0}, // coincident with the point above
            {100.0, 0.0, {5.0}, 1.0},
        });
        ComputeParams params;
        params.lagSpacing = 50.0;
        params.numLags = 3;
        params.directions = {DirectionalParams{0.0, 22.5}};

        auto result = computeExperimentalVariogram(ds, 0, params);
        QCOMPARE(result.directions()[0].lags[0].pairCount, std::size_t(1));
        QVERIFY(qAbs(result.directions()[0].lags[0].variogramValue - 2.0) < 1e-9); // (3-1)^2/2
    }

    void matchesX1VarDerivedMeasuresAtDirectionZero() {
        auto ds = loadPcaAsX1Dataset();

        ComputeParams params;
        params.lagSpacing = 8400.0;
        params.numLags = 2;
        params.directions = {DirectionalParams{0.0, 22.5}};

        auto result = computeExperimentalVariogram(ds, 0, params);
        const auto& lags = result.directions()[0].lags;

        // Lag 0. Tolerances are relative to the derivation's own rounding
        // (see Task 2's Global Constraints note on tail/head labeling) plus
        // the printed 6-sig-fig precision of X1.VAR itself.
        QVERIFY(qAbs(lags[0].covarianceValue - 3607.99) < 1.0);
        QVERIFY(qAbs(lags[0].correlogramValue - 0.332006) < 0.001);
        QVERIFY(qAbs(lags[0].stdVariogramValue - 0.743245) < 0.001);

        // Lag 1, independent confirmation of the same three formulas.
        QVERIFY(qAbs(lags[1].covarianceValue - 3477.61) < 1.0);
        QVERIFY(qAbs(lags[1].correlogramValue - 0.236943) < 0.001);
        QVERIFY(qAbs(lags[1].stdVariogramValue - 0.780240) < 0.001);
    }

    void matchesX1VarMadogramAtDirectionZero() {
        auto ds = loadPcaAsX1Dataset();

        ComputeParams params;
        params.lagSpacing = 8400.0;
        params.numLags = 2;
        params.directions = {DirectionalParams{0.0, 22.5}};

        auto result = computeExperimentalVariogram(ds, 0, params);
        const auto& lags = result.directions()[0].lags;

        // Madogram's exact formula wasn't independently confirmed by hand the
        // way covariance/correlogram/std-variogram were (see plan header) --
        // this is the acceptance test for it. If this fails, see Step 6's
        // calibration note before assuming the surrounding code is wrong.
        QVERIFY(qAbs(lags[0].madogramValue - 55.3928) < 1.0);
        QVERIFY(qAbs(lags[1].madogramValue - 54.8157) < 1.0);
    }

    void covarianceIsZeroWhenNoPairsInBin() {
        // Uses std::isnan -- needs <cmath> included in this test file (add it
        // near the top alongside the other includes if not already present).
        Dataset ds({"v"}, {{0.0, 0.0, {1.0}, 1.0}});
        ComputeParams params;
        params.lagSpacing = 10.0;
        params.numLags = 2;
        params.directions = {DirectionalParams{0.0, 22.5}};

        auto result = computeExperimentalVariogram(ds, 0, params);
        // Single point -> zero pairs in every bin. Must not divide by zero /
        // produce NaN.
        QCOMPARE(result.directions()[0].lags[0].pairCount, std::size_t(0));
        QVERIFY(!std::isnan(result.directions()[0].lags[0].covarianceValue));
        QVERIFY(!std::isnan(result.directions()[0].lags[0].correlogramValue));
    }
};

QTEST_APPLESS_MAIN(TestVariogramComputation)
#include "test_variogram_computation.moc"
