// VarioWinReborn/tests/test_polygon_declustering.cpp
#include <QtTest>

#include <cmath>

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

    void rightTriangleGetsHandDerivedWeights() {
        // Non-rectangular-hull flagship: a 3-4-5 right triangle, hull = the
        // triangle itself (only 3 points). Hand-derivable via a shortcut that
        // needs no equation-solving: the circumcenter of a right triangle is
        // exactly the midpoint of its hypotenuse. P0=(0,0) is the right-angle
        // vertex, P1=(4,0), P2=(0,3), hypotenuse P1-P2, so
        // O = midpoint(P1,P2) = (2, 1.5).
        //
        // Because P0 is the right-angle vertex, the two bisectors through O
        // bounding its cell are axis-aligned: bisector of P0P1 is the
        // vertical line x=2 (P0P1 lies on the x-axis, midpoint (2,0));
        // bisector of P0P2 is the horizontal line y=1.5 (P0P2 lies on the
        // y-axis, midpoint (0,1.5)). So P0's cell, clipped to the triangle,
        // is exactly the rectangle (0,0)-(2,0)-(2,1.5)-(0,1.5), area = 2 *
        // 1.5 = 3.0 (shoelace-confirmed by hand during design).
        //
        // Clipping the triangle by x>2 gives the sub-triangle
        // (4,0)-(2,0)-(2,1.5) (area = 0.5*2*1.5 = 1.5): this is exactly P1's
        // cell, because the P1/P2 perpendicular bisector -- a line through O
        // with direction (3,4), perpendicular to the hypotenuse -- only
        // touches this sub-triangle at the single vertex O (hand-verified via
        // the line's parametrization) and does not cut through its interior,
        // so the entire sub-triangle is on P1's side.
        //
        // By the symmetric argument (clip by y>1.5), P2's cell is the
        // sub-triangle (0,3)-(0,1.5)-(2,1.5), area = 0.5*2*1.5 = 1.5.
        //
        // Total: 3.0+1.5+1.5 = 6.0, exactly the whole triangle's area
        // (0.5*4*3 = 6.0) -- the three regions partition the hull exactly,
        // with no gap or overlap, a built-in cross-check on the derivation
        // itself.
        //
        // Normalized (weight_i = area_i/sumAreas * n, n=3):
        // P0 -> (3.0/6.0)*3 = 1.5, P1 -> (1.5/6.0)*3 = 0.75,
        // P2 -> (1.5/6.0)*3 = 0.75. Exact rational values.
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0}, // P0, right-angle vertex
            {4.0, 0.0, {1.0}, 1.0}, // P1
            {0.0, 3.0, {1.0}, 1.0}, // P2
        });

        auto weights = declusterPolygon(ds);

        QCOMPARE(weights.size(), std::size_t(3));
        QVERIFY(qAbs(weights[0] - 1.5) < 1e-6);
        QVERIFY(qAbs(weights[1] - 0.75) < 1e-6);
        QVERIFY(qAbs(weights[2] - 0.75) < 1e-6);
    }

    void equilateralTriangleGetsEqualWeights() {
        // Secondary non-rectangular ground truth, a different symmetry class
        // from both the square test (4-fold rotation + reflection) and the
        // right-triangle test above (no symmetry at all, unequal weights):
        // an equilateral triangle has exact 3-fold ROTATIONAL symmetry (120
        // degrees) about its centroid. That rotation maps the 3-site
        // configuration onto itself while cyclically permuting the sites, so
        // the whole Voronoi-diagram-intersect-hull picture (cells, areas) is
        // mapped onto itself too -- the three cell areas MUST be equal.
        // Confirms equal-weight handling isn't coincidentally tied to the
        // square test's 90-degree-angle geometry.
        const double sqrt3 = std::sqrt(3.0);
        Dataset ds({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {10.0, 0.0, {1.0}, 1.0},
            {5.0, 5.0 * sqrt3, {1.0}, 1.0},
        });

        auto weights = declusterPolygon(ds);

        QCOMPARE(weights.size(), std::size_t(3));
        for (double w : weights) {
            QVERIFY(qAbs(w - 1.0) < 1e-6); // normalized to sum-to-N=3, equal thirds -> 1.0 each
        }
    }

    void nonRectangularConfigurationsSatisfyDeclusteringInvariants() {
        // Tertiary, invariant-based defense-in-depth (per the design doc's
        // "next-best rigorous alternative" reasoning): shapes with 5+ points
        // have no cheap analytic shortcut the way a right triangle's
        // circumcenter-at-hypotenuse-midpoint does, so this checks properties
        // that must ALWAYS hold regardless of shape, across two additional
        // non-rectangular configurations, rather than an exact per-point
        // value. Both configurations are genuinely non-rectangular; the
        // second is genuinely concave (more points than the hull has
        // vertices).
        auto checkInvariants = [](const Dataset& ds, std::size_t expectedN) {
            auto weights = declusterPolygon(ds);
            QCOMPARE(weights.size(), expectedN);
            double sum = 0.0;
            for (double w : weights) {
                QVERIFY(w > 0.0); // strict: no exact ties/duplicates in either configuration below
                sum += w;
            }
            QVERIFY(qAbs(sum - static_cast<double>(expectedN)) < 1e-6);
        };

        // Irregular convex pentagon.
        Dataset pentagon({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {4.0, 0.0, {1.0}, 1.0},
            {6.0, 3.0, {1.0}, 1.0},
            {3.0, 6.0, {1.0}, 1.0},
            {-1.0, 4.0, {1.0}, 1.0},
        });
        checkInvariants(pentagon, 5);

        // Concave "L-shaped" point cloud: (2,2) is strictly interior to the
        // convex hull of the other five points (hull is the pentagon
        // (0,0)-(6,0)-(6,2)-(2,10)-(0,10); hand-checked that (2,2) satisfies
        // every one of that pentagon's half-plane inequalities), so this
        // specifically exercises an interior, non-hull-vertex point
        // receiving its own (smaller, but still strictly positive) weight.
        Dataset lShape({"v"}, {
            {0.0, 0.0, {1.0}, 1.0},
            {0.0, 10.0, {1.0}, 1.0},
            {2.0, 10.0, {1.0}, 1.0},
            {2.0, 2.0, {1.0}, 1.0}, // interior point, not a hull vertex
            {6.0, 2.0, {1.0}, 1.0},
            {6.0, 0.0, {1.0}, 1.0},
        });
        checkInvariants(lShape, 6);
    }
};

QTEST_APPLESS_MAIN(TestPolygonDeclustering)
#include "test_polygon_declustering.moc"
