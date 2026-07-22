// VarioWinReborn/tests/test_gdal_smoke.cpp
#include <QtTest>
#include <gdal_version.h>
#include <gdal.h>

class TestGdalSmoke : public QObject {
    Q_OBJECT
private slots:
    void gdalVersionIsNonEmpty() {
        const char* version = GDALVersionInfo("RELEASE_NAME");
        QVERIFY(version != nullptr);
        QVERIFY(QString(version).length() > 0);
    }
};

QTEST_APPLESS_MAIN(TestGdalSmoke)
#include "test_gdal_smoke.moc"
