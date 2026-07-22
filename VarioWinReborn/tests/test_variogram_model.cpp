// VarioWinReborn/tests/test_variogram_model.cpp
#include <QtTest>
#include <cmath>
#include "vw/types/variogram_model.hpp"

using vw::gslibModelCode;
using vw::ModelType;
using vw::NestedStructure;
using vw::VariogramModel;

class TestVariogramModel : public QObject {
    Q_OBJECT
private slots:
    void gslibCodesMatchGslibConvention() {
        QCOMPARE(gslibModelCode(ModelType::Spherical), 1);
        QCOMPARE(gslibModelCode(ModelType::Exponential), 2);
        QCOMPARE(gslibModelCode(ModelType::Gaussian), 3);
        QCOMPARE(gslibModelCode(ModelType::Power), 4);
    }

    void gslibCodeThrowsForNugget() {
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, gslibModelCode(ModelType::Nugget));
    }

    void evaluateIsZeroAtLagZero() {
        VariogramModel m;
        m.setNugget(2.0);
        m.addStructure(NestedStructure{ModelType::Spherical, 10.0, 100.0, 100.0, 0.0});
        QCOMPARE(m.evaluate(0.0), 0.0);
    }

    void evaluateSphericalMatchesHandComputedValue() {
        VariogramModel m;
        m.setNugget(2.0);
        m.addStructure(NestedStructure{ModelType::Spherical, 10.0, 100.0, 100.0, 0.0});
        // h=50: 1.5*(0.5) - 0.5*(0.5)^3 = 0.6875 -> 6.875 sill contribution + 2.0 nugget
        QVERIFY(qAbs(m.evaluate(50.0) - 8.875) < 1e-9);
        // h=150 (beyond range): full sill (10.0) + nugget
        QVERIFY(qAbs(m.evaluate(150.0) - 12.0) < 1e-9);
    }

    void evaluateExponentialMatchesGslibConvention() {
        // GSLIB convention: cova = c*exp(-3h/a), so gamma(h) = c*(1 - exp(-3h/a))
        VariogramModel m;
        m.addStructure(NestedStructure{ModelType::Exponential, 5.0, 60.0, 60.0, 0.0});
        QVERIFY(qAbs(m.evaluate(20.0) - 3.1606027941) < 1e-6);
    }

    void evaluateGaussianMatchesGslibConvention() {
        // GSLIB convention: cova = c*exp(-3*(h/a)^2)
        VariogramModel m;
        m.addStructure(NestedStructure{ModelType::Gaussian, 8.0, 40.0, 40.0, 0.0});
        QVERIFY(qAbs(m.evaluate(20.0) - 4.2210676) < 1e-6);
    }

    void evaluatePowerUsesRangeMajorAsExponent() {
        VariogramModel m;
        m.addStructure(NestedStructure{ModelType::Power, 1.5, 1.2, 1.2, 0.0});
        QVERIFY(qAbs(m.evaluate(10.0) - 23.7733979) < 1e-3);
    }

    void evaluateSumsMultipleStructures() {
        VariogramModel m;
        m.setNugget(1.0);
        m.addStructure(NestedStructure{ModelType::Spherical, 10.0, 100.0, 100.0, 0.0});
        m.addStructure(NestedStructure{ModelType::Spherical, 5.0, 100.0, 100.0, 0.0});
        QVERIFY(qAbs(m.evaluate(150.0) - (1.0 + 10.0 + 5.0)) < 1e-9);
    }
};

QTEST_APPLESS_MAIN(TestVariogramModel)
#include "test_variogram_model.moc"
