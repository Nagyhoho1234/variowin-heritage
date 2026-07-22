// VarioWinReborn/tests/test_polygon_declustering.cpp
#include <QtTest>

#include "vw/geometry/polygon_declustering.hpp"
#include "vw/types/dataset.hpp"

using vw::Dataset;
using vw::geometry::declusterPolygon;

class TestPolygonDeclustering : public QObject {
    Q_OBJECT
private slots:
    void squareCornersGetEqualWeights() {
        // Hand-provable: each corner's Voronoi cell (clipped to the square's
        // own convex hull) is exactly one quarter of the square by symmetry.
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {10.0, 0.0, {1.0}, 1.0},
            {0.0, 10.0, {1.0}, 1.0},
            {10.0, 10.0, {1.0}, 1.0},
        });

        auto weights = declusterPolygon(ds);

        QCOMPARE(weights.size(), std::size_t(4));
        for (double w : weights) {
            QVERIFY(qAbs(w - 1.0) < 1e-6); // normalized to sum-to-N=4, equal shares -> 1.0 each
        }
    }

    void isolatedPointGetsMoreWeightThanClusteredPoints() {
        // Three points tightly clustered near the origin, one point far away
        // and isolated. The isolated point's Voronoi cell must be much
        // larger (more of the plane is "closest to" the lone point) than any
        // of the three clustered points' cells.
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {0.1, 0.0, {1.0}, 1.0},
            {0.0, 0.1, {1.0}, 1.0},
            {1000.0, 1000.0, {1.0}, 1.0},
        });

        auto weights = declusterPolygon(ds);

        QVERIFY(weights[3] > weights[0] * 10.0); // isolated point weighted far higher
    }

    void throwsOnFewerThanThreePoints() {
        Dataset ds({"v"}, {{0.0, 0.0, {1.0}, 1.0}, {1.0, 1.0, {1.0}, 1.0}});
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, declusterPolygon(ds));
    }

    void throwsCleanlyOnCollinearPoints() {
        // Collinear points -> zero-area convex hull -> every clipped Voronoi
        // cell has zero area -> sumAreas <= 0.0, which throws mid-try-block
        // *after* the success-path sitePoints cleanup loop has already run.
        // Regression test for a double-free: the catch block used to destroy
        // the same already-destroyed sitePoints a second time. This must
        // throw std::runtime_error cleanly, not crash.
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {1.0, 1.0, {1.0}, 1.0},
            {2.0, 2.0, {1.0}, 1.0},
            {3.0, 3.0, {1.0}, 1.0},
        });

        QVERIFY_THROWS_EXCEPTION(std::runtime_error, declusterPolygon(ds));
    }

    void weightsSumToPointCount() {
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {5.0, 1.0, {1.0}, 1.0},
            {2.0, 8.0, {1.0}, 1.0},
            {9.0, 4.0, {1.0}, 1.0},
            {6.0, 6.0, {1.0}, 1.0},
        });

        auto weights = declusterPolygon(ds);

        double sum = 0.0;
        for (double w : weights) sum += w;
        QVERIFY(qAbs(sum - 5.0) < 1e-6);
    }
};

QTEST_APPLESS_MAIN(TestPolygonDeclustering)
#include "test_polygon_declustering.moc"
