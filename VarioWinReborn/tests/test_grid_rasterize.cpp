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
};

QTEST_APPLESS_MAIN(TestGridRasterize)
#include "test_grid_rasterize.moc"
