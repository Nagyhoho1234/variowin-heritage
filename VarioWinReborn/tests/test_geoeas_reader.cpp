// VarioWinReborn/tests/test_geoeas_reader.cpp
#include <QtTest>
#include "vw/io/legacy/geoeas_reader.hpp"

using vw::io::readGeoEas;

class TestGeoEasReader : public QObject {
    Q_OBJECT
private slots:
    void readsPcaDatHeaderAndRowCount() {
        auto table = readGeoEas("fixtures/PCA.DAT");
        QCOMPARE(QString::fromStdString(table.title), QString("DATA PCA SCORES SZURT"));
        QCOMPARE(table.variableNames.size(), std::size_t(8));
        QCOMPARE(QString::fromStdString(table.variableNames[0]), QString("ID"));
        QCOMPARE(QString::fromStdString(table.variableNames[2]), QString("EEOVY"));
        QCOMPARE(QString::fromStdString(table.variableNames[3]), QString("X1"));
        QCOMPARE(table.rows.size(), std::size_t(207));
    }

    void readsPcaDatFirstAndLastRowValues() {
        auto table = readGeoEas("fixtures/PCA.DAT");
        const auto& first = table.rows.front();
        const auto& last = table.rows.back();
        QCOMPARE(first.size(), std::size_t(8));
        QVERIFY(qAbs(first[0] - 2284.0) < 1e-9);
        QVERIFY(qAbs(first[1] - 158150.0) < 1e-9);
        QVERIFY(qAbs(first[3] - (-38.101738671607)) < 1e-9);
        QVERIFY(qAbs(last[0] - 4563.0) < 1e-9);
        QVERIFY(qAbs(last[3] - (-22.003409000478)) < 1e-9);
    }

    void readsGossanDatRowCount() {
        auto table = readGeoEas("fixtures/GOSSAN.DAT");
        QCOMPARE(table.variableNames.size(), std::size_t(7));
        QCOMPARE(QString::fromStdString(table.variableNames[0]), QString("sample"));
        QCOMPARE(table.rows.size(), std::size_t(546));
        QVERIFY(qAbs(table.rows.front()[0] - 577.0) < 1e-9);
        QVERIFY(qAbs(table.rows.back()[0] - 93.0) < 1e-9);
    }

    void throwsOnMissingFile() {
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, readGeoEas("fixtures/DOES_NOT_EXIST.DAT"));
    }
};

QTEST_APPLESS_MAIN(TestGeoEasReader)
#include "test_geoeas_reader.moc"
