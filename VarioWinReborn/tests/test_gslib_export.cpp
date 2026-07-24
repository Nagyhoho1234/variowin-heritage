// VarioWinReborn/tests/test_gslib_export.cpp
#include <QtTest>
#include "vw/io/gslib/variogram_export.hpp"
#include "vw/types/variogram_model.hpp"

using vw::ModelType;
using vw::NestedStructure;
using vw::VariogramModel;
using vw::io::gslib::formatVariogramModel;

class TestGslibExport : public QObject {
    Q_OBJECT
private slots:
    void formatsSingleSphericalStructure() {
        VariogramModel m;
        m.setNugget(0.2);
        m.addStructure(NestedStructure{ModelType::Spherical, 0.8, 10.0, 10.0, 0.0});

        auto text = QString::fromStdString(formatVariogramModel(m));

        QVERIFY(text.contains("1    0.2"));   // nst, nugget
        QVERIFY(text.contains("1    0.8"));   // it=1 (spherical), cc=0.8
        QVERIFY(text.contains("10.0  10.0")); // a_hmax, a_hmin (isotropic: equal)
    }

    void directionZeroEastConvertsToGslibAzimuth90() {
        // Math 0deg (East) -> GSLIB compass azimuth: 90 - 0 = 90.
        VariogramModel m;
        m.addStructure(NestedStructure{ModelType::Spherical, 1.0, 5.0, 5.0, 0.0});
        auto text = QString::fromStdString(formatVariogramModel(m));
        QVERIFY(text.contains(" 90.0")); // ang1 = 90.0
    }

    void directionThirtyConvertsToGslibAzimuthSixty() {
        // Math 30deg -> GSLIB compass azimuth: 90 - 30 = 60. ang2/ang3 are always
        // 0.0, so a distinctive non-zero ang1 is required to actually pin down
        // which value is ang1 rather than coincidentally matching ang2/ang3.
        VariogramModel m;
        m.addStructure(NestedStructure{ModelType::Spherical, 1.0, 5.0, 5.0, 30.0});
        auto text = QString::fromStdString(formatVariogramModel(m));
        QVERIFY(text.contains("60.0   0.0   0.0"));
    }

    void powerModelUsesCode4() {
        VariogramModel m;
        m.addStructure(NestedStructure{ModelType::Power, 1.5, 1.2, 1.2, 0.0});
        auto text = QString::fromStdString(formatVariogramModel(m));
        QVERIFY(text.contains("4    1.5"));
    }

    void multipleStructuresEachGetOwnLinePair() {
        VariogramModel m;
        m.setNugget(0.1);
        m.addStructure(NestedStructure{ModelType::Spherical, 0.5, 10.0, 10.0, 0.0});
        m.addStructure(NestedStructure{ModelType::Exponential, 0.4, 50.0, 50.0, 0.0});
        auto text = QString::fromStdString(formatVariogramModel(m));
        QCOMPARE(text.count("\n"), 5); // nst/nugget line + 2*(it/cc line + aa line) - 1 trailing
    }

    void populatesRealAng2Ang3AndAVertFrom3DFields() {
        VariogramModel m;
        NestedStructure s{ModelType::Spherical, 1.0, 100.0, 50.0, 0.0};
        s.rangeVert = 25.0;
        s.ang2 = 15.0;
        s.ang3 = 45.0;
        m.addStructure(s);

        auto text = QString::fromStdString(formatVariogramModel(m));
        // Math 0deg (East) -> GSLIB ang1 = 90-0 = 90.
        QVERIFY(text.contains("90.0   15.0   45.0")); // ang1, ang2, ang3
        QVERIFY(text.contains("100.0  50.0  25.0"));  // a_hmax, a_hmin, a_vert
    }

    void defaultConstructedStructureStillExportsIsotropicVerticalAndZeroAngles() {
        // Regression guard: a 3D-oblivious caller's structure (built the
        // old, pre-3D way) must still export EXACTLY as before -- ang2=0.0,
        // ang3=0.0, a_vert=a_hmax -- now sourced from the real fields
        // (which default to exactly those values) rather than hardcoded
        // literals.
        VariogramModel m;
        m.addStructure(NestedStructure{ModelType::Spherical, 1.0, 5.0, 5.0, 30.0});
        auto text = QString::fromStdString(formatVariogramModel(m));
        QVERIFY(text.contains("60.0   0.0   0.0"));
        QVERIFY(text.contains("5.0  5.0  5.0"));
    }
};

QTEST_APPLESS_MAIN(TestGslibExport)
#include "test_gslib_export.moc"
