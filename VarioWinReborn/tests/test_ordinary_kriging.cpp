// VarioWinReborn/tests/test_ordinary_kriging.cpp
#include <QtTest>

#include <cmath>
#include <stdexcept>
#include <vector>

#include "vw/model/ordinary_kriging.hpp"
#include "vw/types/dataset.hpp"
#include "vw/types/variogram_model.hpp"

using vw::DataPoint;
using vw::ModelType;
using vw::NestedStructure;
using vw::VariogramModel;
using vw::model::ordinaryKrigingEstimate;

class TestOrdinaryKriging : public QObject {
    Q_OBJECT
private slots:
    // Hand-computed 3-point example -- see design doc
    // docs/superpowers/specs/2026-07-23-variowin-reborn-loocv-design.md, "Kriging math" section,
    // for the full derivation. Spherical model, sill=1, range=10, nugget=0. Target at (0,0),
    // neighbors at (4,0) value=10 and (9,0) value=20. Distances: h(T,P1)=4, h(T,P2)=9, h(P1,P2)=5.
    // gamma(4)=0.568, gamma(9)=0.9855, gamma(5)=0.6875 (spherical formula, exact). Solving the
    // resulting 3x3 OK system exactly (via fractions) gives lambda1=221/275=0.8036363636...,
    // lambda2=54/275=0.1963636364..., mu=0.433 exactly, giving
    // estimate=lambda1*10+lambda2*20=11.9636363636... and kriging
    // variance=lambda1*0.568+lambda2*0.9855+mu=1.0829818182... .
    void matchesHandComputedThreePointExample() {
        VariogramModel model;
        model.addStructure(NestedStructure{ModelType::Spherical, 1.0, 10.0, 10.0, 0.0});

        std::vector<DataPoint> neighbors;
        neighbors.push_back(DataPoint{4.0, 0.0, {10.0}, 1.0});
        neighbors.push_back(DataPoint{9.0, 0.0, {20.0}, 1.0});

        const auto result = ordinaryKrigingEstimate(neighbors, 0, 0.0, 0.0, model);

        QVERIFY(qAbs(result.estimate - 11.9636363636) < 1e-8);
        QVERIFY(qAbs(result.variance - 1.0829818182) < 1e-8);
    }

    void exactlyInterpolatesACoincidentNeighbor() {
        // Kriging is an exact interpolator: if the sole neighbor sits exactly at
        // the target location, the estimate must equal that neighbor's value
        // exactly, with zero kriging variance.
        VariogramModel model;
        model.addStructure(NestedStructure{ModelType::Spherical, 2.0, 50.0, 50.0, 0.0});

        std::vector<DataPoint> neighbors;
        neighbors.push_back(DataPoint{5.0, 5.0, {42.0}, 1.0});

        const auto result = ordinaryKrigingEstimate(neighbors, 0, 5.0, 5.0, model);

        QVERIFY(qAbs(result.estimate - 42.0) < 1e-9);
        QVERIFY(qAbs(result.variance) < 1e-9);
    }

    void uniformFieldEstimatesTheConstantRegardlessOfModel() {
        // The unbiasedness constraint (weights sum to 1) guarantees this for ANY
        // model/geometry, independent of the specific weights solved -- a strong,
        // model-agnostic sanity check.
        VariogramModel model;
        model.addStructure(NestedStructure{ModelType::Exponential, 3.0, 20.0, 20.0, 0.0});
        model.setNugget(0.5);

        std::vector<DataPoint> neighbors;
        neighbors.push_back(DataPoint{0.0, 0.0, {7.0}, 1.0});
        neighbors.push_back(DataPoint{10.0, 3.0, {7.0}, 1.0});
        neighbors.push_back(DataPoint{-4.0, 8.0, {7.0}, 1.0});

        const auto result = ordinaryKrigingEstimate(neighbors, 0, 2.0, 2.0, model);

        QVERIFY(qAbs(result.estimate - 7.0) < 1e-8);
    }

    void throwsOnEmptyNeighborList() {
        VariogramModel model;
        model.addStructure(NestedStructure{ModelType::Spherical, 1.0, 10.0, 10.0, 0.0});
        std::vector<DataPoint> neighbors;

        bool threw = false;
        try {
            ordinaryKrigingEstimate(neighbors, 0, 0.0, 0.0, model);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        QVERIFY(threw);
    }

    void throwsOnSingularSystemFromDuplicateNeighborLocations() {
        // Two neighbors at the exact same location produce two identical rows in
        // the kriging matrix (same gamma-to-everything, same gamma-to-target) --
        // a rank-deficient, numerically singular system.
        VariogramModel model;
        model.addStructure(NestedStructure{ModelType::Spherical, 1.0, 10.0, 10.0, 0.0});

        std::vector<DataPoint> neighbors;
        neighbors.push_back(DataPoint{3.0, 3.0, {1.0}, 1.0});
        neighbors.push_back(DataPoint{3.0, 3.0, {2.0}, 1.0}); // exact duplicate location

        bool threw = false;
        try {
            ordinaryKrigingEstimate(neighbors, 0, 0.0, 0.0, model);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        QVERIFY(threw);
    }
};

QTEST_MAIN(TestOrdinaryKriging)
#include "test_ordinary_kriging.moc"
