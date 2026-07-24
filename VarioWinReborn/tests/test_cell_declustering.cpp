// VarioWinReborn/tests/test_cell_declustering.cpp
#include <QtTest>
#include "vw/geometry/cell_declustering.hpp"
#include "vw/types/dataset.hpp"

using vw::Dataset;
using vw::geometry::cellWeightsForSize;
using vw::geometry::cellWeightsForSize3D;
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

    // Degenerate cell-size parameters: every candidate cellSizeX in the search
    // loop is <= 0 (minCellSize=maxCellSize=0.0), so the loop's `continue`
    // fires every iteration and bestWeights is never populated. declusterCell
    // must detect this and return the pre-initialized fallback (weights all
    // 1.0) rather than indexing into the empty bestWeights vector.
    void declusterCellHandlesDegenerateCellSizesWithoutCrashing() {
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {0.0, 1.0, {1.0}, 1.0},
            {5.0, 5.0, {1.0}, 1.0},
            {5.0, 6.0, {1.0}, 1.0},
        });

        CellDeclusterParams params;
        params.numCellSizes = 1;
        params.minCellSize = 0.0;
        params.maxCellSize = 0.0;
        params.numOffsets = 1;
        params.anisotropyY = 1.0;
        params.minimize = true;

        auto result = declusterCell(ds, 0, params);

        QCOMPARE(result.weights.size(), std::size_t(4));
        for (double w : result.weights) {
            QVERIFY(qAbs(w - 1.0) < 1e-9);
        }
    }

    // Hand-traced multi-offset (numOffsets=2) example against declus.f's
    // deterministic offset formula:
    //   xo1 = xmin - 0.01,  xfac = min(cellSizeX/numOffsets, 0.5*(xmax-xmin))
    //   xo(kp) = xo1 - (kp-1)*xfac,  for kp = 1..numOffsets
    // (same formula for y, using ymin/ymax/cellSizeY).
    //
    // Points: A(0,0), B(4,0), C(8,0). cellSizeX=cellSizeY=6.0, numOffsets=2.
    // All points share y=0, so ymax-ymin=0 and yfac collapses to a value near
    // zero (4.5e-10) -> the y-offset never changes any point's y-cell index;
    // only the x-offset matters here.
    //
    // xmin=0, xmax=8 -> xo1 = -0.01
    // xfac = min(6/2, 0.5*8) = min(3, 4) = 3
    //   kp=1: xo = -0.01 - 0*3 = -0.01
    //   kp=2: xo = -0.01 - 1*3 = -3.01
    //
    // Offset 1 (xo=-0.01): icx = floor((x - xo) / 6)
    //   A: floor(0.01/6)  = floor(0.00167) = 0
    //   B: floor(4.01/6)  = floor(0.668)   = 0
    //   C: floor(8.01/6)  = floor(1.335)   = 1
    //   -> A,B share cell 0 (count 2); C alone in cell 1 (count 1).
    //   sumInvCount = 1/2 + 1/2 + 1 = 2, normalizer = 1/2.
    //   contribution: wt(A) += (1/2)*(1/2) = 1/4
    //                 wt(B) += (1/2)*(1/2) = 1/4
    //                 wt(C) += (1/1)*(1/2) = 1/2
    //
    // Offset 2 (xo=-3.01): icx = floor((x - xo) / 6)
    //   A: floor(3.01/6)  = floor(0.5017)  = 0
    //   B: floor(7.01/6)  = floor(1.168)   = 1
    //   C: floor(11.01/6) = floor(1.835)   = 1
    //   -> A alone in cell 0 (count 1); B,C share cell 1 (count 2).
    //   sumInvCount = 1 + 1/2 + 1/2 = 2, normalizer = 1/2.
    //   contribution: wt(A) += (1/1)*(1/2) = 1/2
    //                 wt(B) += (1/2)*(1/2) = 1/4
    //                 wt(C) += (1/2)*(1/2) = 1/4
    //
    // The two offsets genuinely disagree on cell membership (A+B together at
    // offset 1, B+C together at offset 2), so this exercises real averaging,
    // not a degenerate case that numOffsets=1 could also produce.
    //
    // Summed over both offsets (cellWeightsForSize returns the unnormalized
    // sum across offsets, per its header comment):
    //   wt(A) = 1/4 + 1/2 = 3/4
    //   wt(B) = 1/4 + 1/4 = 1/2
    //   wt(C) = 1/2 + 1/4 = 3/4
    void cellWeightsForSizeMatchesHandTracedTwoOffsetExample() {
        std::vector<vw::DataPoint> points = {
            {0.0, 0.0, {1.0}, 1.0},
            {4.0, 0.0, {1.0}, 1.0},
            {8.0, 0.0, {1.0}, 1.0},
        };

        auto weights = cellWeightsForSize(points, 6.0, 6.0, 2);

        QCOMPARE(weights.size(), std::size_t(3));
        QVERIFY(qAbs(weights[0] - 0.75) < 1e-9);
        QVERIFY(qAbs(weights[1] - 0.5) < 1e-9);
        QVERIFY(qAbs(weights[2] - 0.75) < 1e-9);
    }

    // Hand-traced 3D example, numOffsets=1 for simplicity. Points A(0,0,0),
    // B(0,1,0) share an XY cell under cellSize=3 (same as the flagship 2D
    // test above); C(0,0,10) shares that SAME XY position with A but has
    // z=10, which cellSizeZ=3 must split into a DIFFERENT cell from A/B
    // (icz differs: floor(10/3)=3 vs floor(0/3)=0) -- proving the Z axis
    // genuinely participates rather than being silently ignored.
    //
    // xo1=xmin-0.01=-0.01, yo1=ymin-0.01=-0.01, zo1=zmin-0.01=-0.01.
    // icx for all three points: x=0 -> floor((0+0.01)/3)=0.
    // icy: A,B -> floor((0+0.01)/3)=0, floor((1+0.01)/3)=0. C -> y=0 -> 0.
    // icz: A,B -> z=0 -> floor((0+0.01)/3)=0. C -> z=10 -> floor((10+0.01)/3)=3.
    // -> A,B share cell (0,0,0) (count 2); C alone in cell (0,0,3) (count 1).
    // sumInvCount = 1/2+1/2+1 = 2, normalizer = 1/2.
    // wt(A)=wt(B) = (1/2)*(1/2) = 1/4. wt(C) = (1/1)*(1/2) = 1/2.
    void cellWeightsForSize3DMatchesHandTracedExample() {
        std::vector<vw::DataPoint> points = {
            {0.0, 0.0, {1.0}, 1.0, 0.0},
            {0.0, 1.0, {1.0}, 1.0, 0.0},
            {0.0, 0.0, {1.0}, 1.0, 10.0},
        };

        auto weights = cellWeightsForSize3D(points, 3.0, 3.0, 3.0, 1);

        QCOMPARE(weights.size(), std::size_t(3));
        QVERIFY(qAbs(weights[0] - 0.25) < 1e-9);
        QVERIFY(qAbs(weights[1] - 0.25) < 1e-9);
        QVERIFY(qAbs(weights[2] - 0.5) < 1e-9);
    }

    void declusterCellHandles3DDatasetAndNormalizesToSumN() {
        Dataset ds({"v"}, {
            {0.0, 0.0, {10.0}, 1.0, 0.0},
            {0.0, 1.0, {20.0}, 1.0, 0.0},
            {0.0, 0.0, {30.0}, 1.0, 10.0},
        });
        QVERIFY(ds.is3D());

        CellDeclusterParams params;
        params.numCellSizes = 1;
        params.minCellSize = 3.0;
        params.maxCellSize = 3.0;
        params.numOffsets = 1;
        params.anisotropyY = 1.0;
        params.anisotropyZ = 1.0;
        params.minimize = true;

        auto result = declusterCell(ds, 0, params);

        QCOMPARE(result.weights.size(), std::size_t(3));
        double sum = 0.0;
        for (double w : result.weights) sum += w;
        QVERIFY(qAbs(sum - 3.0) < 1e-9);
        // Un-normalized 0.25,0.25,0.5 (sum=1.0) rescaled by facto=3/1=3:
        QVERIFY(qAbs(result.weights[0] - 0.75) < 1e-9);
        QVERIFY(qAbs(result.weights[1] - 0.75) < 1e-9);
        QVERIFY(qAbs(result.weights[2] - 1.5) < 1e-9);
    }

    void declusterCellStill2DPathUnchangedForA2DDataset() {
        // Regression guard: a 2D dataset run through the SAME declusterCell
        // entry point must still dispatch to the untouched
        // cellWeightsForSize (not cellWeightsForSize3D) and reproduce this
        // codebase's original flagship 2D result exactly.
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {0.0, 1.0, {1.0}, 1.0},
            {5.0, 5.0, {1.0}, 1.0},
            {5.0, 6.0, {1.0}, 1.0},
        });
        QVERIFY(!ds.is3D());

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
        QVERIFY(qAbs(result.weights[0] - (2.0 / 3.0)) < 1e-9);
        QVERIFY(qAbs(result.weights[2] - (4.0 / 3.0)) < 1e-9);
    }
};

QTEST_APPLESS_MAIN(TestCellDeclustering)
#include "test_cell_declustering.moc"
