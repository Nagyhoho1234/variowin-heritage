#include <QtTest>
#include <QTemporaryDir>

#include <fstream>

#include "vw/io/legacy/surfer_grd.hpp"

using vw::Grid2D;
using vw::io::readSurferGrd;
using vw::io::writeSurferGrd;

class TestSurferGrd : public QObject {
    Q_OBJECT
private slots:
    void readsModelGrdDimensionsAndExtent() {
        auto grid = readSurferGrd("fixtures/MODEL.GRD");
        QCOMPARE(grid.nx(), std::size_t(17));
        QCOMPARE(grid.ny(), std::size_t(17));
        QVERIFY(qAbs(grid.xmin() - (-80000.0)) < 1e-6);
        QVERIFY(qAbs(grid.ymin() - (-80000.0)) < 1e-6);
        QVERIFY(qAbs(grid.xsize() - 10000.0) < 1e-6);
        QVERIFY(qAbs(grid.ysize() - 10000.0) < 1e-6);
    }

    void readsModelGrdKnownValues() {
        auto grid = readSurferGrd("fixtures/MODEL.GRD");
        QVERIFY(qAbs(grid.at(0, 0) - 1.02) < 1e-5);
        QVERIFY(qAbs(grid.at(1, 0) - 1.01995) < 1e-5);
        QVERIFY(qAbs(grid.at(8, 0) - 0.943685) < 1e-5); // center of row 1, minimum
        QVERIFY(qAbs(grid.at(2, 1) - 0.989743) < 1e-5);
    }

    void throwsOnBadHeader() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("bad.grd");
        {
            std::ofstream out(path.toStdString());
            out << "NOTDSAA\n2 2\n0 1\n0 1\n0 1\n1 1\n1 1\n";
        }
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, readSurferGrd(path.toStdString()));
    }

    void writeThenReadRoundTrips() {
        Grid2D grid(3, 2, 100.0, 200.0, 5.0, 10.0);
        grid.set(0, 0, 1.5);
        grid.set(1, 0, 2.5);
        grid.set(2, 0, 3.5);
        grid.set(0, 1, 4.5);
        grid.set(1, 1, Grid2D::blankValue());
        grid.set(2, 1, 6.5);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("roundtrip.grd");

        writeSurferGrd(path.toStdString(), grid);
        auto readBack = readSurferGrd(path.toStdString());

        QCOMPARE(readBack.nx(), std::size_t(3));
        QCOMPARE(readBack.ny(), std::size_t(2));
        QVERIFY(qAbs(readBack.xmin() - 100.0) < 1e-6);
        QVERIFY(qAbs(readBack.ysize() - 10.0) < 1e-6);
        QVERIFY(qAbs(readBack.at(2, 0) - 3.5) < 1e-5);
        QVERIFY(qAbs(readBack.at(1, 1) - Grid2D::blankValue()) < 1e30);
    }
};

QTEST_APPLESS_MAIN(TestSurferGrd)
#include "test_surfer_grd.moc"
