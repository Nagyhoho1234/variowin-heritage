// VarioWinReborn/tests/test_grid_rasterize.cpp
#include <QtTest>

#include "vw/types/grid_rasterize.hpp"

using vw::NestedStructure;
using vw::ModelType;
using vw::VariogramModel;
using vw::rasterizeModelToGrid;

class TestGridRasterize : public QObject {
    Q_OBJECT
private slots:
    void producesExpectedDimensionsAndExtent() {
        VariogramModel model;
        auto grid = rasterizeModelToGrid(model, 25.0, 3);

        QCOMPARE(grid.nx(), std::size_t(3));
        QCOMPARE(grid.ny(), std::size_t(3));
        QVERIFY(qAbs(grid.xmin() - (-25.0)) < 1e-9);
        QVERIFY(qAbs(grid.ymin() - (-25.0)) < 1e-9);
        QVERIFY(qAbs(grid.xsize() - 25.0) < 1e-9); // (2*25)/(3-1)
    }

    void centerCellIsZeroAndEdgeCellMatchesHandComputedValue() {
        VariogramModel model;
        model.setNugget(1.0);
        model.addStructure(NestedStructure{ModelType::Spherical, 5.0, 50.0, 50.0, 0.0});

        auto grid = rasterizeModelToGrid(model, 25.0, 3);

        // Center cell (1,1): x=0,y=0 -> distance 0 -> evaluate(0) = 0.
        QVERIFY(qAbs(grid.at(1, 1) - 0.0) < 1e-9);

        // Cell (2,1): x=25,y=0 -> distance 25 -> h/range=0.5 ->
        // gamma = 5*(1.5*0.5 - 0.5*0.5^3) + nugget = 5*0.6875 + 1 = 4.4375
        QVERIFY(qAbs(grid.at(2, 1) - 4.4375) < 1e-9);
    }

    void throwsOnDegenerateGridSize() {
        VariogramModel model;
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, rasterizeModelToGrid(model, 10.0, 1));
    }

    void anisotropicModelProducesNonCircularSurface() {
        // Spherical structure with rangeMajor=100 (East-West, angleDeg=0) and
        // rangeMinor=50 (North-South). Hand-verified (see evaluate(dx,dy)
        // task): at h=100 East -> full sill; at h=50 North -> ALSO full sill
        // (50 == rangeMinor); at h=50 East -> only partway to the sill.
        VariogramModel model;
        model.setNugget(1.0);
        model.addStructure(NestedStructure{ModelType::Spherical, 8.0, 100.0, 50.0, 0.0});

        // halfExtent=100, gridSize=5 -> step=50, grid x/y in {-100,-50,0,50,100}.
        auto grid = rasterizeModelToGrid(model, 100.0, 5);

        // Cell straight East at distance 50: ix=3 (x=50), iy=2 (y=0).
        // reducedH = rangeMajor * (50/100) = 50 -> spherical partial sill:
        // 8*(1.5*0.5 - 0.5*0.5^3) + nugget = 8*0.6875 + 1 = 6.5.
        const double east50 = grid.at(3, 2);
        QVERIFY(qAbs(east50 - 6.5) < 1e-9);

        // Cell straight North at distance 50: ix=2 (x=0), iy=3 (y=50).
        // reducedH = rangeMajor * (50/rangeMinor) = 100 -> h >= rangeMajor,
        // so full sill + nugget = 8 + 1 = 9.0.
        const double north50 = grid.at(2, 3);
        QVERIFY(qAbs(north50 - 9.0) < 1e-9);

        // A circular (isotropic) surface would give equal values at equal
        // distance from the origin regardless of direction. These must
        // differ meaningfully, proving the anisotropy is actually applied.
        QVERIFY(north50 - east50 > 1.0);
    }
};

QTEST_APPLESS_MAIN(TestGridRasterize)
#include "test_grid_rasterize.moc"
