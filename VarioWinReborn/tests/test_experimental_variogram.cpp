// VarioWinReborn/tests/test_experimental_variogram.cpp
#include <QtTest>
#include "vw/types/experimental_variogram.hpp"

using vw::DirectionalVariogram;
using vw::ExperimentalVariogram;
using vw::VariogramLagBin;

class TestExperimentalVariogram : public QObject {
    Q_OBJECT
private slots:
    void startsEmpty() {
        ExperimentalVariogram ev;
        QCOMPARE(ev.directions().size(), std::size_t(0));
    }

    void addDirectionAppends() {
        ExperimentalVariogram ev;
        DirectionalVariogram east;
        east.directionDeg = 0.0;
        east.lags.push_back(VariogramLagBin{29, 3103.32, 8077.02});
        ev.addDirection(east);

        DirectionalVariogram north;
        north.directionDeg = 90.0;
        ev.addDirection(north);

        QCOMPARE(ev.directions().size(), std::size_t(2));
        QCOMPARE(ev.directions()[0].directionDeg, 0.0);
        QCOMPARE(ev.directions()[0].lags[0].pairCount, std::size_t(29));
        QCOMPARE(ev.directions()[1].directionDeg, 90.0);
    }

    void lagBinHasAllFiveMeasureFields() {
        VariogramLagBin bin;
        bin.pairCount = 10;
        bin.meanDistance = 100.0;
        bin.variogramValue = 50.0;
        bin.meanTail = 1.0;
        bin.meanHead = 2.0;
        bin.varTail = 3.0;
        bin.varHead = 4.0;
        bin.stdVariogramValue = 0.5;
        bin.covarianceValue = 10.0;
        bin.correlogramValue = 0.6;
        bin.madogramValue = 5.0;

        QCOMPARE(bin.meanTail, 1.0);
        QCOMPARE(bin.madogramValue, 5.0);
    }

    void directionCanCarryOptionalDipDeg() {
        DirectionalVariogram dv;
        QVERIFY(!dv.dipDeg.has_value()); // unset by default -- 2D direction, existing behavior
        dv.dipDeg = 30.0;
        QVERIFY(dv.dipDeg.has_value());
        QCOMPARE(dv.dipDeg.value(), 30.0);
    }
};

QTEST_APPLESS_MAIN(TestExperimentalVariogram)
#include "test_experimental_variogram.moc"
