// VarioWinReborn/tests/test_geos_smoke.cpp
#include <QtTest>
#include <geos_c.h>

class TestGeosSmoke : public QObject {
    Q_OBJECT
private slots:
    void geosVersionIsNonEmpty() {
        const char* version = GEOSversion();
        QVERIFY(version != nullptr);
        QVERIFY(QString(version).length() > 0);
    }
};

QTEST_APPLESS_MAIN(TestGeosSmoke)
#include "test_geos_smoke.moc"
