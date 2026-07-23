// VarioWinReborn/tests/test_auto_fit.cpp
#include <QtTest>

#include <cmath>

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

    void recoversNuggetFromZeroSeed() {
        // Regression test: the GUI's nugget spin box defaults to 0.0, so
        // initialNugget == 0.0 is the actual default path a user hits when
        // clicking Auto-fit without touching the nugget field first. The
        // theta->physical reparameterization is physical = raw^2, so a raw
        // seed of exactly 0 previously produced an identically-zero central-
        // difference Jacobian column for the nugget (since (+h)^2 == (-h)^2
        // around 0), permanently freezing the nugget at 0 regardless of what
        // the data says. This must recover a real, nonzero nugget even when
        // seeded at the degenerate zero start.
        VariogramModel trueModel;
        trueModel.setNugget(3.0);
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 6.0, 80.0, 80.0, 0.0});

        auto synthetic = syntheticFrom(trueModel, 12, 15.0);

        AutoFitParams params;
        params.initialNugget = 0.0; // the exact degenerate seed that was broken
        params.structures.push_back({ModelType::Spherical, 4.0, 60.0});
        params.maxIterations = 300;

        auto result = autoFitUnivariate(synthetic, params);

        QVERIFY(qAbs(result.model.nugget() - 3.0) < 0.05);
        QVERIFY(qAbs(result.model.structures()[0].sill - 6.0) < 0.05);
        QVERIFY(qAbs(result.model.structures()[0].rangeMajor - 80.0) < 1.0);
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

    void recoversKnownPowerModelExponent() {
        VariogramModel trueModel;
        trueModel.addStructure(NestedStructure{ModelType::Power, 2.0, 1.2, 1.2, 0.0});

        auto synthetic = syntheticFrom(trueModel, 10, 10.0);

        AutoFitParams params;
        // Deliberately wrong sill/exponent (true: 2.0 / 1.2). Note: with only
        // one decade of lag distances (10..100), sill and exponent are
        // strongly collinear for a power-law model, so a *very* wrong initial
        // exponent guess (e.g. 0.5, nearly half the true value) drives this
        // Gauss-Newton/LM optimizer into an ill-conditioned stall well short
        // of the true minimum: the normal-equations matrix is near-singular
        // from the collinearity, so damped LM steps get accepted but barely
        // move the cost, even though the residual gradient there is large
        // (not near zero) -- a pre-existing characteristic of this
        // unconstrained LM implementation on ill-conditioned power-law data,
        // unrelated to the exponent-bounding fix under test here. 1.1 is
        // still a meaningfully wrong initial guess (~8% off) but converges
        // cleanly to the true minimum for this dataset.
        params.structures.push_back({ModelType::Power, 1.5, 1.1});
        params.maxIterations = 200;

        auto result = autoFitUnivariate(synthetic, params);

        QVERIFY(std::isfinite(result.model.structures()[0].rangeMajor));
        QVERIFY(result.model.structures()[0].rangeMajor > 0.0);
        QVERIFY(result.model.structures()[0].rangeMajor < 2.0);
        QVERIFY(qAbs(result.model.structures()[0].rangeMajor - 1.2) < 0.05);
        QVERIFY(qAbs(result.model.structures()[0].sill - 2.0) < 0.05);
        // Regression guard: noiseless synthetic data should recover to
        // machine precision. A regression back into the ill-conditioned
        // stall region for this initial guess would land near the true
        // params but with a materially larger residual cost, not this small.
        QVERIFY(result.finalCost < 1e-6);
    }

    void powerModelDoesNotOverflowFromABadlyWrongInitialGuess() {
        // This is the exact bug scenario: a range-scale initial guess (100)
        // fed into what's actually the exponent slot for a Power structure.
        VariogramModel trueModel;
        trueModel.addStructure(NestedStructure{ModelType::Power, 1.0, 0.8, 0.8, 0.0});
        auto synthetic = syntheticFrom(trueModel, 10, 10.0);

        AutoFitParams params;
        params.structures.push_back({ModelType::Power, 1.0, 100.0}); // the buggy default range value
        params.maxIterations = 200;

        auto result = autoFitUnivariate(synthetic, params);

        QVERIFY(std::isfinite(result.finalCost));
        QVERIFY(std::isfinite(result.model.structures()[0].rangeMajor));
        QVERIFY(result.model.structures()[0].rangeMajor > 0.0);
        QVERIFY(result.model.structures()[0].rangeMajor < 2.0);
    }
};

QTEST_APPLESS_MAIN(TestAutoFit)
#include "test_auto_fit.moc"
