// VarioWinReborn/tests/test_gdal_vector_reader.cpp
#include <QtTest>
#include <QDir>
#include <QFile>

#include <ogrsf_frmts.h>

#include "vw/io/gdal/vector_reader.hpp"

using vw::io::gdal::readVectorPoints;

class TestGdalVectorReader : public QObject {
    Q_OBJECT
private slots:
    void readsCsvWithAutoDetectedXYColumns() {
        auto table = readVectorPoints("fixtures/points.csv");

        QCOMPARE(table.points.size(), std::size_t(4));
        QVERIFY(qAbs(table.points[0].x - 0.0) < 1e-9);
        QVERIFY(qAbs(table.points[0].y - 0.0) < 1e-9);
        QVERIFY(qAbs(table.points[1].x - 10.0) < 1e-9);

        // "value" must be the ONLY attribute field -- X/Y must NOT leak
        // through as ordinary attributes alongside the geometry (that would
        // silently break "first attribute = the value column" callers like
        // Project::loadVectorFile). This is the exact bug an external review
        // caught: without KEEP_GEOM_COLUMNS=NO, fieldNames would be
        // [X, Y, value] instead of just [value].
        QCOMPARE(table.fieldNames.size(), std::size_t(1));
        QCOMPARE(QString::fromStdString(table.fieldNames[0]), QString("value"));
        QCOMPARE(table.points[0].attributes.size(), std::size_t(1));
        QCOMPARE(QString::fromStdString(table.points[0].attributes[0].first), QString("value"));
        QVERIFY(qAbs(table.points[0].attributes[0].second - 10.5) < 1e-9);
    }

    void readsGeoPackageWrittenByGdalItself() {
        // No pre-made binary fixture needed: create a tiny real GeoPackage
        // using GDAL's own writer, then confirm readVectorPoints reads it
        // back correctly via the exact same code path CSV/SHP use -- this
        // validates the reader against a real, GDAL-authored GeoPackage
        // file, not just a format our own code both wrote and read.
        GDALAllRegister();
        GDALDriver* driver = GetGDALDriverManager()->GetDriverByName("GPKG");
        QVERIFY(driver != nullptr);

        const QString path = QDir::temp().filePath("vw_test_points.gpkg");
        QFile::remove(path); // GPKG creation fails if the file already exists
        GDALDataset* ds = driver->Create(path.toStdString().c_str(), 0, 0, 0, GDT_Unknown, nullptr);
        QVERIFY(ds != nullptr);

        OGRLayer* layer = ds->CreateLayer("points", nullptr, wkbPoint, nullptr);
        QVERIFY(layer != nullptr);
        OGRFieldDefn valueField("value", OFTReal);
        layer->CreateField(&valueField);

        auto addPoint = [&](double x, double y, double v) {
            OGRFeature* feature = OGRFeature::CreateFeature(layer->GetLayerDefn());
            OGRPoint pt(x, y);
            feature->SetGeometry(&pt);
            feature->SetField("value", v);
            layer->CreateFeature(feature);
            OGRFeature::DestroyFeature(feature);
        };
        addPoint(1.0, 2.0, 42.0);
        addPoint(3.0, 4.0, 43.0);
        GDALClose(ds);

        auto table = readVectorPoints(path.toStdString());
        QCOMPARE(table.points.size(), std::size_t(2));
        QVERIFY(qAbs(table.points[0].x - 1.0) < 1e-9);
        QVERIFY(qAbs(table.points[0].y - 2.0) < 1e-9);

        QFile::remove(path);
    }

    void skipsNonNumericFieldsInGeoPackage() {
        // Same in-test GeoPackage creation pattern as
        // readsGeoPackageWrittenByGdalItself, but with a STRING field listed
        // BEFORE a REAL field -- the exact shape of a real shapefile with a
        // text station-name column as its first attribute. readVectorPoints
        // must skip the string field entirely (not coerce it to 0.0 via
        // GetFieldAsDouble), leaving only the numeric field.
        GDALAllRegister();
        GDALDriver* driver = GetGDALDriverManager()->GetDriverByName("GPKG");
        QVERIFY(driver != nullptr);

        const QString path = QDir::temp().filePath("vw_test_points_mixed_fields.gpkg");
        QFile::remove(path); // GPKG creation fails if the file already exists
        GDALDataset* ds = driver->Create(path.toStdString().c_str(), 0, 0, 0, GDT_Unknown, nullptr);
        QVERIFY(ds != nullptr);

        OGRLayer* layer = ds->CreateLayer("points", nullptr, wkbPoint, nullptr);
        QVERIFY(layer != nullptr);
        OGRFieldDefn nameField("name", OFTString);
        layer->CreateField(&nameField);
        OGRFieldDefn valueField("value", OFTReal);
        layer->CreateField(&valueField);

        auto addPoint = [&](double x, double y, const char* name, double v) {
            OGRFeature* feature = OGRFeature::CreateFeature(layer->GetLayerDefn());
            OGRPoint pt(x, y);
            feature->SetGeometry(&pt);
            feature->SetField("name", name);
            feature->SetField("value", v);
            layer->CreateFeature(feature);
            OGRFeature::DestroyFeature(feature);
        };
        addPoint(1.0, 2.0, "station-a", 42.0);
        addPoint(3.0, 4.0, "station-b", 43.0);
        GDALClose(ds);

        auto table = readVectorPoints(path.toStdString());
        QCOMPARE(table.points.size(), std::size_t(2));

        // "value" must be the ONLY field name -- "name" (string) must be
        // skipped entirely, not coerced to a meaningless 0.0.
        QCOMPARE(table.fieldNames.size(), std::size_t(1));
        QCOMPARE(QString::fromStdString(table.fieldNames[0]), QString("value"));
        QCOMPARE(table.points[0].attributes.size(), std::size_t(1));
        QCOMPARE(QString::fromStdString(table.points[0].attributes[0].first), QString("value"));
        QVERIFY(qAbs(table.points[0].attributes[0].second - 42.0) < 1e-9);

        QFile::remove(path);
    }

    void throwsOnMissingFile() {
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, readVectorPoints("fixtures/DOES_NOT_EXIST.csv"));
    }
};

QTEST_APPLESS_MAIN(TestGdalVectorReader)
#include "test_gdal_vector_reader.moc"
