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

    void evaluateDxDyMatchesHandComputedAnisotropicValues() {
        VariogramModel m;
        m.setNugget(1.0);
        m.addStructure(NestedStructure{ModelType::Spherical, 8.0, 100.0, 50.0, 0.0});

        QVERIFY(qAbs(m.evaluate(100.0, 0.0) - 9.0) < 1e-9);
        QVERIFY(qAbs(m.evaluate(0.0, 50.0) - 9.0) < 1e-9);
        QVERIFY(qAbs(m.evaluate(50.0, 0.0) - 6.5) < 1e-9);
        QVERIFY(qAbs(m.evaluate(0.0, 25.0) - 6.5) < 1e-9);
        QVERIFY(qAbs(m.evaluate(0.0, 0.0) - 0.0) < 1e-9);
    }

    void evaluateDxDyRespectsRotationAngle() {
        VariogramModel m;
        m.setNugget(1.0);
        m.addStructure(NestedStructure{ModelType::Spherical, 8.0, 100.0, 50.0, 90.0});

        QVERIFY(qAbs(m.evaluate(0.0, 100.0) - 9.0) < 1e-9);  // North: now the major axis
        QVERIFY(qAbs(m.evaluate(50.0, 0.0) - 9.0) < 1e-9);   // East: now exactly the minor range
        QVERIFY(qAbs(m.evaluate(0.0, 50.0) - 6.5) < 1e-9);   // North, half the major range
    }

    void evaluateDxDyMatchesIsotropicEvaluateWhenRangesEqual() {
        VariogramModel m;
        m.setNugget(0.5);
        m.addStructure(NestedStructure{ModelType::Exponential, 4.0, 60.0, 60.0, 37.0});

        for (double dx : {0.0, 30.0, -20.0, 45.0}) {
            for (double dy : {0.0, 15.0, -35.0, 60.0}) {
                const double h = std::sqrt(dx * dx + dy * dy);
                QVERIFY(qAbs(m.evaluate(dx, dy) - m.evaluate(h)) < 1e-9);
            }
        }
    }

    void evaluateDxDyIgnoresAnisotropyForPowerModel() {
        VariogramModel m;
        m.addStructure(NestedStructure{ModelType::Power, 1.5, 1.2, 999.0, 45.0}); // nonsense rangeMinor/angle

        // Power has no physically-meaningful anisotropy (rangeMajor is the
        // exponent, not a distance) -- falls back to the isotropic formula.
        QVERIFY(qAbs(m.evaluate(10.0, 0.0) - m.evaluate(10.0)) < 1e-9);
        QVERIFY(qAbs(m.evaluate(6.0, 8.0) - m.evaluate(10.0)) < 1e-9); // same |h|=10, different direction
    }
};

QTEST_APPLESS_MAIN(TestVariogramModel)
#include "test_variogram_model.moc"
