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
};

QTEST_APPLESS_MAIN(TestDataset)
#include "test_dataset.moc"
