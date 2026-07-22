// VarioWinReborn/tests/test_auto_fit.cpp
#include <QtTest>

#include "vw/model/auto_fit.hpp"
#include "vw/types/experimental_variogram.hpp"
#include "vw/types/variogram_model.hpp"

using vw::DirectionalVariogram;
using vw::ModelType;
using vw::NestedStructure;
using vw::VariogramLagBin;
using vw::VariogramModel;
using vw::model::AutoFitParams;
using vw::model::autoFitUnivariate;
using vw::model::FitStructureSpec;

namespace {

// Builds noiseless experimental variogram data exactly from a known model --
// the standard way to validate a nonlinear least-squares fit: there is no
// "correct answer" ground truth for an optimizer the way there is for, say,
// a variogram binning formula, so the test instead confirms the optimizer
// can recover parameters it's given no excuse to miss.
DirectionalVariogram syntheticFrom(const VariogramModel& model, int numLags, double lagSpacing) {
    DirectionalVariogram dv;
    dv.directionDeg = 0.0;
    for (int i = 1; i <= numLags; ++i) {
        const double lag = i * lagSpacing;
        VariogramLagBin bin;
        bin.pairCount = 100;
        bin.meanDistance = lag;
        bin.variogramValue = model.evaluate(lag);
        dv.lags.push_back(bin);
    }
    return dv;
}

}

class TestAutoFit : public QObject {
    Q_OBJECT
private slots:
    void recoversKnownSingleStructureParameters() {
        VariogramModel trueModel;
        trueModel.setNugget(2.0);
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 8.0, 100.0, 100.0, 0.0});

        auto synthetic = syntheticFrom(trueModel, 10, 20.0);

        AutoFitParams params;
        params.initialNugget = 0.5; // deliberately wrong
        params.structures.push_back({ModelType::Spherical, 3.0, 50.0}); // deliberately wrong
        params.maxIterations = 200;

        auto result = autoFitUnivariate(synthetic, params);

        QVERIFY(qAbs(result.model.nugget() - 2.0) < 0.01);
        QVERIFY(qAbs(result.model.structures()[0].sill - 8.0) < 0.01);
        QVERIFY(qAbs(result.model.structures()[0].rangeMajor - 100.0) < 0.5);
        QVERIFY(result.finalCost < 1e-6);
    }

    void recoversKnownTwoStructureParameters() {
        VariogramModel trueModel;
        trueModel.setNugget(1.0);
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 5.0, 40.0, 40.0, 0.0});
        trueModel.addStructure(NestedStructure{ModelType::Exponential, 6.0, 150.0, 150.0, 0.0});

        auto synthetic = syntheticFrom(trueModel, 15, 15.0);

        AutoFitParams params;
        params.initialNugget = 0.2;
        params.structures.push_back({ModelType::Spherical, 2.0, 20.0});
        params.structures.push_back({ModelType::Exponential, 3.0, 80.0});
        params.maxIterations = 300;

        auto result = autoFitUnivariate(synthetic, params);

        QVERIFY(qAbs(result.model.nugget() - 1.0) < 0.05);
        QVERIFY(qAbs(result.model.structures()[0].sill - 5.0) < 0.05);
        QVERIFY(qAbs(result.model.structures()[0].rangeMajor - 40.0) < 1.0);
        QVERIFY(qAbs(result.model.structures()[1].sill - 6.0) < 0.05);
        QVERIFY(qAbs(result.model.structures()[1].rangeMajor - 150.0) < 3.0);
    }

    void respectsMaxLagFilter() {
        VariogramModel trueModel;
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 5.0, 50.0, 50.0, 0.0});
        auto synthetic = syntheticFrom(trueModel, 10, 20.0); // lags 20..200

        AutoFitParams params;
        params.structures.push_back({ModelType::Spherical, 5.0, 50.0}); // exact initial guess
        params.maxLag = 30.0; // only lag=20 qualifies -- too few lags for 2 params (nugget+sill+range)
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, autoFitUnivariate(synthetic, params));
    }

    void throwsOnEmptyStructures() {
        DirectionalVariogram dv;
        AutoFitParams params; // no structures added
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, autoFitUnivariate(dv, params));
    }
};

QTEST_APPLESS_MAIN(TestAutoFit)
#include "test_auto_fit.moc"
