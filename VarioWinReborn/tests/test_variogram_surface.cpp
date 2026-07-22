// VarioWinReborn/tests/test_variogram_surface.cpp
#include <QtTest>

#include "vw/variogram/variogram_surface.hpp"
#include "vw/types/dataset.hpp"

using vw::Dataset;
using vw::Grid2D;
using vw::variogram::computeVariogramSurface;
using vw::variogram::SurfaceComputeParams;

class TestVariogramSurface : public QObject {
    Q_OBJECT
private slots:
    void producesExpectedDimensionsAndExtent() {
        Dataset ds({"v"}, {{0.0, 0.0, {1.0}, 1.0}, {10.0, 0.0, {3.0}, 1.0},
                            {0.0, 10.0, {5.0}, 1.0}});
        SurfaceComputeParams params;
        params.halfExtent = 15.0;
        params.gridSize = 3;

        auto grid = computeVariogramSurface(ds, 0, params);

        QCOMPARE(grid.nx(), std::size_t(3));
        QCOMPARE(grid.ny(), std::size_t(3));
        QVERIFY(qAbs(grid.xmin() - (-15.0)) < 1e-9);
        QVERIFY(qAbs(grid.xsize() - 15.0) < 1e-9);
    }

    void matchesHandTracedValues() {
        Dataset ds({"v"}, {{0.0, 0.0, {1.0}, 1.0}, {10.0, 0.0, {3.0}, 1.0},
                            {0.0, 10.0, {5.0}, 1.0}});
        SurfaceComputeParams params;
        params.halfExtent = 15.0;
        params.gridSize = 3;

        auto grid = computeVariogramSurface(ds, 0, params);

        QVERIFY(qAbs(grid.at(2, 1) - 2.0) < 1e-9);
        QVERIFY(qAbs(grid.at(0, 1) - 2.0) < 1e-9);
        QVERIFY(qAbs(grid.at(1, 2) - 8.0) < 1e-9);
        QVERIFY(qAbs(grid.at(1, 0) - 8.0) < 1e-9);
        QVERIFY(qAbs(grid.at(0, 2) - 2.0) < 1e-9);
        QVERIFY(qAbs(grid.at(2, 0) - 2.0) < 1e-9);

        // Zero-pair cells stay blank -- including the center (h=0,0), which
        // this 3-point dataset has no zero-distance pairs to fill.
        QVERIFY(qAbs(grid.at(1, 1) - Grid2D::blankValue()) < 1e30);
        QVERIFY(qAbs(grid.at(0, 0) - Grid2D::blankValue()) < 1e30);
        QVERIFY(qAbs(grid.at(2, 2) - Grid2D::blankValue()) < 1e30);
    }

    void surfaceIsPointSymmetric() {
        // A real dataset with an odd, non-symmetric point layout -- confirms
        // the (dx,dy)/(-dx,-dy) mirroring is applied generally, not just in
        // the 3-point hand-traced case above where it was easy to verify by
        // construction.
        Dataset ds({"v"}, {
            {0.0, 0.0, {2.0}, 1.0}, {7.0, 3.0, {5.0}, 1.0},
            {-4.0, 9.0, {1.0}, 1.0}, {12.0, -6.0, {8.0}, 1.0},
        });
        SurfaceComputeParams params;
        params.halfExtent = 20.0;
        params.gridSize = 5;

        auto grid = computeVariogramSurface(ds, 0, params);

        for (std::size_t iy = 0; iy < grid.ny(); ++iy) {
            for (std::size_t ix = 0; ix < grid.nx(); ++ix) {
                const std::size_t mirrorIx = grid.nx() - 1 - ix;
                const std::size_t mirrorIy = grid.ny() - 1 - iy;
                const double v = grid.at(ix, iy);
                const double mv = grid.at(mirrorIx, mirrorIy);
                const bool bothBlank =
                    (qAbs(v - Grid2D::blankValue()) < 1e30) &&
                    (qAbs(mv - Grid2D::blankValue()) < 1e30);
                QVERIFY(bothBlank || qAbs(v - mv) < 1e-9);
            }
        }
    }

    void surfaceIsPointSymmetricWithEvenGridSize() {
        // Regression test for the even-gridSize point-symmetry bug: with an
        // even gridSize, c = gridSize-1 is odd, so any axis-aligned pair
        // (dx==0 or dy==0, common with real/gridded data) lands exactly on
        // the grid-center tie (s = c/2) for that axis. The old
        // independent-rounding-plus-tie-special-case implementation broke
        // point symmetry at exactly this tie; the mirror-derivation fix
        // must not. The first two points here share an x-coordinate
        // (dx=0), directly exercising that case.
        Dataset ds({"v"}, {
            {0.0, 0.0, {2.0}, 1.0}, {0.0, 6.0, {5.0}, 1.0},
            {8.0, -3.0, {1.0}, 1.0}, {-5.0, 10.0, {8.0}, 1.0},
        });
        SurfaceComputeParams params;
        params.halfExtent = 20.0;
        params.gridSize = 4;

        auto grid = computeVariogramSurface(ds, 0, params);

        for (std::size_t iy = 0; iy < grid.ny(); ++iy) {
            for (std::size_t ix = 0; ix < grid.nx(); ++ix) {
                const std::size_t mirrorIx = grid.nx() - 1 - ix;
                const std::size_t mirrorIy = grid.ny() - 1 - iy;
                const double v = grid.at(ix, iy);
                const double mv = grid.at(mirrorIx, mirrorIy);
                const bool bothBlank =
                    (qAbs(v - Grid2D::blankValue()) < 1e30) &&
                    (qAbs(mv - Grid2D::blankValue()) < 1e30);
                QVERIFY(bothBlank || qAbs(v - mv) < 1e-9);
            }
        }
    }

    void throwsOnDegenerateGridSize() {
        Dataset ds({"v"}, {{0.0, 0.0, {1.0}, 1.0}, {1.0, 1.0, {1.0}, 1.0}});
        SurfaceComputeParams params;
        params.halfExtent = 10.0;
        params.gridSize = 1;
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, computeVariogramSurface(ds, 0, params));
    }
};

QTEST_APPLESS_MAIN(TestVariogramSurface)
#include "test_variogram_surface.moc"
