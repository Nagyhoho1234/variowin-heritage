// VarioWinReborn/tests/test_cross_validation.cpp
#include <QtTest>

#include <cmath>
#include <stdexcept>
#include <vector>

#include "vw/model/cross_validation.hpp"
#include "vw/model/ordinary_kriging.hpp"
#include "vw/types/dataset.hpp"
#include "vw/types/variogram_model.hpp"

using vw::DataPoint;
using vw::Dataset;
using vw::ModelType;
using vw::NestedStructure;
using vw::VariogramModel;
using vw::model::leaveOneOutCrossValidate;
using vw::model::ordinaryKrigingEstimate;

class TestCrossValidation : public QObject {
    Q_OBJECT
private slots:
    void uniformFieldProducesNearZeroErrorsEverywhere() {
        VariogramModel model;
        model.addStructure(NestedStructure{ModelType::Spherical, 2.0, 20.0, 20.0, 0.0});

        std::vector<DataPoint> points;
        points.push_back(DataPoint{0.0, 0.0, {5.0}, 1.0});
        points.push_back(DataPoint{10.0, 0.0, {5.0}, 1.0});
        points.push_back(DataPoint{0.0, 10.0, {5.0}, 1.0});
        points.push_back(DataPoint{10.0, 10.0, {5.0}, 1.0});
        Dataset dataset({"value"}, points);

        const auto result = leaveOneOutCrossValidate(dataset, 0, model);

        QCOMPARE(result.summary.pointCount, 4);
        QCOMPARE(result.summary.successCount, 4);
        QVERIFY(qAbs(result.summary.meanError) < 1e-8);
        QVERIFY(qAbs(result.summary.meanSquaredError) < 1e-8);
        for (const auto& p : result.points) {
            QVERIFY(p.ok);
            QVERIFY(qAbs(p.error) < 1e-8);
        }
    }

    void wrapperMatchesADirectOrdinaryKrigingCallForOnePoint() {
        // Proves leaveOneOutCrossValidate is exactly repeated application of
        // ordinaryKrigingEstimate against "every other point" -- not a separate,
        // undocumented algorithm.
        VariogramModel model;
        model.addStructure(NestedStructure{ModelType::Exponential, 3.0, 15.0, 15.0, 0.0});

        std::vector<DataPoint> points;
        points.push_back(DataPoint{0.0, 0.0, {8.0}, 1.0});   // target under test: index 0
        points.push_back(DataPoint{4.0, 0.0, {10.0}, 1.0});
        points.push_back(DataPoint{0.0, 9.0, {14.0}, 1.0});
        points.push_back(DataPoint{-6.0, -2.0, {6.0}, 1.0});
        Dataset dataset({"value"}, points);

        std::vector<DataPoint> neighborsOfFirst = {points[1], points[2], points[3]};
        const auto direct = ordinaryKrigingEstimate(neighborsOfFirst, 0, 0.0, 0.0, model);

        const auto result = leaveOneOutCrossValidate(dataset, 0, model);

        QVERIFY(result.points[0].ok);
        QVERIFY(qAbs(result.points[0].estimate - direct.estimate) < 1e-9);
        QVERIFY(qAbs(result.points[0].krigingVariance - direct.variance) < 1e-9);
        QVERIFY(qAbs(result.points[0].error - (direct.estimate - 8.0)) < 1e-9);
    }

    void duplicateLocationCausesSingularSystemsForOtherPointsButNotItself() {
        VariogramModel model;
        model.addStructure(NestedStructure{ModelType::Spherical, 2.0, 20.0, 20.0, 0.0});

        std::vector<DataPoint> points;
        points.push_back(DataPoint{0.0, 0.0, {5.0}, 1.0});  // P0
        points.push_back(DataPoint{0.0, 0.0, {9.0}, 1.0});  // P1, exact duplicate of P0's location
        points.push_back(DataPoint{10.0, 0.0, {7.0}, 1.0}); // P2
        points.push_back(DataPoint{0.0, 10.0, {3.0}, 1.0}); // P3
        Dataset dataset({"value"}, points);

        const auto result = leaveOneOutCrossValidate(dataset, 0, model);

        QCOMPARE(result.summary.pointCount, 4);
        // Removing P0 (or P1) leaves the OTHER duplicate as a single, ordinary
        // neighbor among P2/P3 -- no duplicate PAIR remains among the neighbors,
        // so those two solves succeed. Removing P2 (or P3) leaves BOTH P0 and P1
        // in the neighbor set simultaneously -- an exact-duplicate-location pair,
        // which is singular (same failure mode as
        // test_ordinary_kriging.cpp's throwsOnSingularSystemFromDuplicateNeighborLocations,
        // exercised here through the LOOCV wrapper's per-point catch-and-skip).
        QVERIFY(result.points[0].ok);
        QVERIFY(result.points[1].ok);
        QVERIFY(!result.points[2].ok);
        QVERIFY(!result.points[3].ok);
        QCOMPARE(result.summary.successCount, 2);
    }

    void throwsWhenDatasetHasFewerThanTwoPoints() {
        VariogramModel model;
        model.addStructure(NestedStructure{ModelType::Spherical, 1.0, 10.0, 10.0, 0.0});

        std::vector<DataPoint> points;
        points.push_back(DataPoint{0.0, 0.0, {1.0}, 1.0});
        Dataset dataset({"value"}, points);

        bool threw = false;
        try {
            leaveOneOutCrossValidate(dataset, 0, model);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        QVERIFY(threw);
    }
};

QTEST_MAIN(TestCrossValidation)
#include "test_cross_validation.moc"
