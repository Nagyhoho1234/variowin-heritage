// VarioWinReborn/tests/test_variogram_computation.cpp
#include <QtTest>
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
        // logic bug.
        const std::vector<std::size_t> expectedPairCounts = {
            29, 256, 400, 530, 615, 574, 599, 475, 270, 162, 77};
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

        // From X1.VAR, Direction: 0 (Variogram column). 2% relative tolerance:
        // if pair counts match exactly (previous test), values should be exact;
        // this test tolerates the case where lagSpacing calibration (Step 7) is
        // still in progress and pair counts are close-but-not-exact.
        const std::vector<double> expectedVariogram = {
            8077.02, 11451.6, 9292.25, 9249.86, 13380.7,
            17577.3, 16259.6, 15989.8, 22922.9, 23253.9, 17502.6};
        for (std::size_t k = 0; k < expectedVariogram.size(); ++k) {
            const double tolerance = 0.02 * std::abs(expectedVariogram[k]);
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
};

QTEST_APPLESS_MAIN(TestVariogramComputation)
#include "test_variogram_computation.moc"
