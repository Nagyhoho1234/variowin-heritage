// VarioWinReborn/tests/smoke_test.cpp
#include <QtTest>

class SmokeTest : public QObject {
    Q_OBJECT
private slots:
    void buildSucceeded() {
        QVERIFY(true);
    }
};

QTEST_APPLESS_MAIN(SmokeTest)
#include "smoke_test.moc"
