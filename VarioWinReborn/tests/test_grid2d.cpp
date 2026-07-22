// VarioWinReborn/tests/test_grid2d.cpp
#include <QtTest>
#include "vw/types/grid2d.hpp"

using vw::Grid2D;

class TestGrid2D : public QObject {
    Q_OBJECT
private slots:
    void constructsWithDimensions() {
        Grid2D g(3, 2, -80000.0, -80000.0, 10000.0, 10000.0);
        QCOMPARE(g.nx(), std::size_t(3));
        QCOMPARE(g.ny(), std::size_t(2));
        QCOMPARE(g.xmin(), -80000.0);
        QCOMPARE(g.ysize(), 10000.0);
    }

    void setAndGetRoundTrips() {
        Grid2D g(3, 2, 0.0, 0.0, 1.0, 1.0);
        g.set(2, 1, 42.5);
        QCOMPARE(g.at(2, 1), 42.5);
    }

    void defaultsToBlankValue() {
        Grid2D g(2, 2, 0.0, 0.0, 1.0, 1.0);
        QCOMPARE(g.at(0, 0), Grid2D::blankValue());
    }

    void atThrowsOutOfRange() {
        Grid2D g(2, 2, 0.0, 0.0, 1.0, 1.0);
        QVERIFY_THROWS_EXCEPTION(std::out_of_range, g.at(5, 0));
    }
};

QTEST_APPLESS_MAIN(TestGrid2D)
#include "test_grid2d.moc"
