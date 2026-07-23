// VarioWinReborn/tests/test_dataset.cpp
#include <QtTest>
#include "vw/types/dataset.hpp"

using vw::DataPoint;
using vw::Dataset;

class TestDataset : public QObject {
    Q_OBJECT
private slots:
    void constructsWithPoints() {
        std::vector<std::string> names{"gold", "silver"};
        std::vector<DataPoint> pts{
            {0.0, 0.0, {0.77, 31.42}, 1.0},
            {10.0, 5.0, {0.30, 24.50}, 1.0},
        };
        Dataset ds(names, pts);

        QCOMPARE(ds.variableCount(), std::size_t(2));
        QCOMPARE(ds.pointCount(), std::size_t(2));
        QCOMPARE(QString::fromStdString(ds.variableNames()[1]), QString("silver"));
        QCOMPARE(ds.points()[1].x, 10.0);
        QCOMPARE(ds.points()[1].values[0], 0.30);
    }

    void defaultWeightIsOne() {
        Dataset ds({"v"}, {{1.0, 1.0, {5.0}, 1.0}});
        QCOMPARE(ds.points()[0].weight, 1.0);
    }

    void setWeightsOverridesPerPoint() {
        Dataset ds({"v"}, {{0, 0, {1.0}, 1.0}, {1, 1, {2.0}, 1.0}});
        ds.setWeights({0.5, 1.5});
        QCOMPARE(ds.points()[0].weight, 0.5);
        QCOMPARE(ds.points()[1].weight, 1.5);
    }

    void setWeightsThrowsOnSizeMismatch() {
        Dataset ds({"v"}, {{0, 0, {1.0}, 1.0}});
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, ds.setWeights({0.5, 1.5}));
    }

    void is3DFalseByDefault() {
        Dataset ds({"v"}, {{0.0, 0.0, {1.0}, 1.0}});
        QVERIFY(!ds.is3D());
    }

    void is3DFalseForEmptyDataset() {
        Dataset ds;
        QVERIFY(!ds.is3D());
    }

    void is3DTrueWhenEveryPointHasZ() {
        std::vector<DataPoint> pts{
            {0.0, 0.0, {1.0}, 1.0, 5.0},
            {10.0, 5.0, {2.0}, 1.0, -3.0},
        };
        Dataset ds({"v"}, pts);
        QVERIFY(ds.is3D());
        QCOMPARE(ds.points()[0].z.value(), 5.0);
        QCOMPARE(ds.points()[1].z.value(), -3.0);
    }

    void constructorThrowsOnMixedDimensionality() {
        std::vector<DataPoint> pts{
            {0.0, 0.0, {1.0}, 1.0, 5.0}, // has z
            {10.0, 5.0, {2.0}, 1.0},     // no z
        };
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, Dataset({"v"}, pts));
    }

    void is3DThrowsWhenPointsMutatedIntoMixedDimensionalityAfterConstruction() {
        // Construct a valid, uniformly-3D dataset, then use the mutable
        // points() accessor to break homogeneity by clearing z on ONLY the
        // first point. The old .front()-only is3D() check would have been
        // fooled by this into wrongly reporting `false` (since it only ever
        // looked at points()[0], which is now the one point that changed).
        // The fixed O(n)-scanning is3D() must instead detect the broken
        // invariant and throw, rather than return a stale/wrong answer.
        std::vector<DataPoint> pts{
            {0.0, 0.0, {1.0}, 1.0, 5.0},
            {10.0, 5.0, {2.0}, 1.0, -3.0},
            {20.0, 1.0, {3.0}, 1.0, 7.0},
        };
        Dataset ds({"v"}, pts);
        QVERIFY(ds.is3D());

        ds.points()[0].z.reset(); // sabotage homogeneity via mutable accessor
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, ds.is3D());
    }

    void constructorThrowsOnMixedDimensionalityRegardlessOfOrder() {
        // Same as above but with the 2D point FIRST -- proves the check
        // isn't accidentally only comparing against the first point in a way
        // that only catches one ordering.
        std::vector<DataPoint> pts{
            {0.0, 0.0, {1.0}, 1.0},     // no z
            {10.0, 5.0, {2.0}, 1.0, 5.0}, // has z
        };
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, Dataset({"v"}, pts));
    }
};

QTEST_APPLESS_MAIN(TestDataset)
#include "test_dataset.moc"
