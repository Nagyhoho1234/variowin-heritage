// VarioWinReborn/tests/test_gdal_raster_io.cpp
#include <QtTest>
#include <QTemporaryDir>

#include "vw/io/gdal/raster_io.hpp"

using vw::Grid2D;
using vw::io::gdal::readGeoTiff;
using vw::io::gdal::writeGeoTiff;

class TestGdalRasterIO : public QObject {
    Q_OBJECT
private slots:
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
        const QString path = dir.filePath("test.tif");

        writeGeoTiff(path.toStdString(), grid);
        auto readBack = readGeoTiff(path.toStdString());

        QCOMPARE(readBack.nx(), std::size_t(3));
        QCOMPARE(readBack.ny(), std::size_t(2));
        QVERIFY(qAbs(readBack.xmin() - 100.0) < 1e-6);
        QVERIFY(qAbs(readBack.ymin() - 200.0) < 1e-6);
        QVERIFY(qAbs(readBack.xsize() - 5.0) < 1e-6);
        QVERIFY(qAbs(readBack.ysize() - 10.0) < 1e-6);
        QVERIFY(qAbs(readBack.at(2, 0) - 3.5) < 1e-5);
        QVERIFY(qAbs(readBack.at(0, 1) - 4.5) < 1e-5);
        QVERIFY(qAbs(readBack.at(1, 1) - Grid2D::blankValue()) < 1e30);
    }

    void throwsOnMissingFile() {
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, readGeoTiff("fixtures/DOES_NOT_EXIST.tif"));
    }
};

QTEST_APPLESS_MAIN(TestGdalRasterIO)
#include "test_gdal_raster_io.moc"
