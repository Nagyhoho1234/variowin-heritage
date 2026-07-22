// VarioWinReborn/tests/test_cell_declustering.cpp
#include <QtTest>
#include "vw/geometry/cell_declustering.hpp"
#include "vw/types/dataset.hpp"

using vw::Dataset;
using vw::geometry::cellWeightsForSize;
using vw::geometry::declusterCell;
using vw::geometry::CellDeclusterParams;

class TestCellDeclustering : public QObject {
    Q_OBJECT
private slots:
    // Hand-traced against declus.f's exact deterministic algorithm:
    // points A(0,0), B(0,1) share one 3x3 cell (2 points); C(5,5), D(5,6) each
    // land in their own cell. With cellSize=3, numOffsets=1:
    //   sumw (offset) = 1/2 + 1/2 + 1/1 + 1/1 = 3 (= number of occupied cells)
    //   wt(A) = wt(B) = (1/2) * (1/3) = 1/6
    //   wt(C) = wt(D) = (1/1) * (1/3) = 1/3
    void cellWeightsForSizeMatchesHandTracedExample() {
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {0.0, 1.0, {1.0}, 1.0},
            {5.0, 5.0, {1.0}, 1.0},
            {5.0, 6.0, {1.0}, 1.0},
        });

        auto weights = cellWeightsForSize(ds.points(), 3.0, 3.0, 1);

        QCOMPARE(weights.size(), std::size_t(4));
        QVERIFY(qAbs(weights[0] - (1.0 / 6.0)) < 1e-9);
        QVERIFY(qAbs(weights[1] - (1.0 / 6.0)) < 1e-9);
        QVERIFY(qAbs(weights[2] - (1.0 / 3.0)) < 1e-9);
        QVERIFY(qAbs(weights[3] - (1.0 / 3.0)) < 1e-9);
    }

    void declusterCellNormalizesWeightsToSumN() {
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {0.0, 1.0, {1.0}, 1.0},
            {5.0, 5.0, {1.0}, 1.0},
            {5.0, 6.0, {1.0}, 1.0},
        });

        CellDeclusterParams params;
        params.numCellSizes = 1;
        params.minCellSize = 3.0;
        params.maxCellSize = 3.0;
        params.numOffsets = 1;
        params.anisotropyY = 1.0;
        params.minimize = true;

        auto result = declusterCell(ds, 0, params);

        QCOMPARE(result.weights.size(), std::size_t(4));
        double sum = 0.0;
        for (double w : result.weights) sum += w;
        QVERIFY(qAbs(sum - 4.0) < 1e-9);
        // Un-normalized 1/6,1/6,1/3,1/3 (sum=1) rescaled by facto=4/1=4:
        QVERIFY(qAbs(result.weights[0] - (2.0 / 3.0)) < 1e-9);
        QVERIFY(qAbs(result.weights[2] - (4.0 / 3.0)) < 1e-9);
    }

    void declusterCellPicksMinimizingCellSize() {
        // Two candidate cell sizes; construct values so the declustered mean is
        // lower at the second candidate, with minimize=true it must be chosen.
        Dataset ds({"v"}, {
            {0.0, 0.0, {10.0}, 1.0},
            {0.0, 1.0, {10.0}, 1.0},
            {5.0, 5.0, {0.0}, 1.0},
            {5.0, 6.0, {0.0}, 1.0},
        });

        CellDeclusterParams params;
        params.numCellSizes = 1;
        params.minCellSize = 3.0;
        params.maxCellSize = 30.0; // second candidate puts all 4 points in 1 cell
        params.numOffsets = 1;
        params.anisotropyY = 1.0;
        params.minimize = true;

        auto result = declusterCell(ds, 0, params);

        // At cellSize=3: A,B share a cell (weight 1/6 each), C,D share a cell
        // (weight 1/3 each) -> weighted mean = (1/6*10+1/6*10+1/3*0+1/3*0)/1 = 3.333
        // At cellSize=30: all 4 in one cell, equal weights -> mean = (10+10+0+0)/4 = 5.0
        // Minimizing picks cellSize=3, so declusteredMean should be ~3.333, not 5.0.
        QVERIFY(qAbs(result.declusteredMean - (10.0 / 3.0)) < 1e-6);
        QCOMPARE(result.curve.size(), std::size_t(2));
    }
};

QTEST_APPLESS_MAIN(TestCellDeclustering)
#include "test_cell_declustering.moc"
