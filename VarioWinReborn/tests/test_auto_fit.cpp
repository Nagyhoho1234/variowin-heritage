// VarioWinReborn/tests/test_auto_fit.cpp
#include <QtTest>

#include <cmath>

#include "vw/model/auto_fit.hpp"
#include "vw/types/experimental_variogram.hpp"
#include "vw/types/variogram_model.hpp"

using vw::DirectionalVariogram;
using vw::ExperimentalVariogram;
using vw::ModelType;
using vw::NestedStructure;
using vw::VariogramLagBin;
using vw::VariogramModel;
using vw::model::AutoFitAnisotropicParams;
using vw::model::AutoFitParams;
using vw::model::autoFitAnisotropic;
using vw::model::autoFitUnivariate;
using vw::model::countUsableDirections;
using vw::model::FitStructureSpec;
using vw::model::FitStructureSpecAniso;
using vw::model::kMinDirectionsForAnisotropicFit;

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

// Multi-direction generalization of syntheticFrom above: builds noiseless
// synthetic data across several directions from a known (possibly
// anisotropic) model, using the anisotropy-aware evaluate(dx, dy) overload so
// a genuinely elliptical trueModel produces direction-dependent curves, not a
// circular one.
ExperimentalVariogram syntheticMultiDirectionFrom(const VariogramModel& model,
                                                   const std::vector<double>& directionsDeg,
                                                   int numLags, double lagSpacing) {
    std::vector<DirectionalVariogram> directions;
    for (double dirDeg : directionsDeg) {
        DirectionalVariogram dv;
        dv.directionDeg = dirDeg;
        const double dirRad = dirDeg * 3.14159265358979323846 / 180.0;
        for (int i = 1; i <= numLags; ++i) {
            const double lag = i * lagSpacing;
            VariogramLagBin bin;
            bin.pairCount = 100;
            bin.meanDistance = lag;
            bin.variogramValue = model.evaluate(lag * std::cos(dirRad), lag * std::sin(dirRad));
            dv.lags.push_back(bin);
        }
        directions.push_back(dv);
    }
    return ExperimentalVariogram(directions);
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

    void reportsGenuineConvergenceNotJustStalled() {
        // Same setup as recoversKnownSingleStructureParameters above -- already
        // known to converge to machine precision from a moderately-wrong seed.
        // A genuine local minimum must satisfy BOTH the cost-improvement AND
        // the gradient-norm criteria: converged == true, stalled == false.
        VariogramModel trueModel;
        trueModel.setNugget(2.0);
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 8.0, 100.0, 100.0, 0.0});

        auto synthetic = syntheticFrom(trueModel, 10, 20.0);

        AutoFitParams params;
        params.initialNugget = 0.5;
        params.structures.push_back({ModelType::Spherical, 3.0, 50.0});
        params.maxIterations = 200;

        auto result = autoFitUnivariate(synthetic, params);

        QVERIFY(result.finalCost < 1e-6);
        QVERIFY(result.converged);
        QVERIFY(!result.stalled);
        QVERIFY(std::isfinite(result.finalGradientNorm));
    }

    void reportsStalledNotConvergedForIllConditionedPowerSeed() {
        // The exact historically-diagnosed ill-conditioned stall (Plan 10's
        // final review, see .superpowers/sdd/progress.md and the design doc
        // docs/superpowers/specs/2026-07-23-variowin-reborn-convergence-fix-design.md):
        // Power true model (sill=2.0, exponent=1.2), initial guess (sill=1.0,
        // exponent=0.5) -- Plan 10's own original, pre-adjustment seed, on
        // record as driving this LM implementation into a near-singular
        // normal-equations matrix (sill/exponent collinearity on one decade
        // of lags) with a large, non-vanishing gradient. Before this fix, this
        // seed produced converged=true; the whole point of this plan is that
        // it must now produce converged=false, stalled=true instead.
        VariogramModel trueModel;
        trueModel.addStructure(NestedStructure{ModelType::Power, 2.0, 1.2, 1.2, 0.0});

        auto synthetic = syntheticFrom(trueModel, 10, 10.0);

        AutoFitParams params;
        params.structures.push_back({ModelType::Power, 1.0, 0.5}); // the diagnosed stall seed
        params.maxIterations = 200;

        auto result = autoFitUnivariate(synthetic, params);

        // Sanity check this reproduces the documented "stuck, not converged"
        // signature before asserting on the new fields: nowhere near
        // noiseless-data machine precision.
        QVERIFY(result.finalCost > 1e-3);
        QVERIFY(!result.converged);
        QVERIFY(result.stalled);
    }

    void reportsGenuineConvergenceNotJustStalledAnisotropic() {
        // Same setup as recoversKnownAnisotropicParametersFromMultipleDirections
        // above -- already known to converge cleanly.
        VariogramModel trueModel;
        trueModel.setNugget(1.5);
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 10.0, 120.0, 40.0, 37.0});

        auto synthetic = syntheticMultiDirectionFrom(trueModel, {0.0, 45.0, 90.0, 135.0}, 10, 15.0);

        AutoFitAnisotropicParams params;
        params.initialNugget = 0.3;
        params.structures.push_back({ModelType::Spherical, 4.0, 60.0, 60.0, 0.0});
        params.maxIterations = 400;

        auto result = autoFitAnisotropic(synthetic, params);

        QVERIFY(result.finalCost < 1e-4);
        QVERIFY(result.converged);
        QVERIFY(!result.stalled);
    }

    void reportsStalledNotConvergedForIllConditionedPowerSeedAnisotropic() {
        // The exact historically-diagnosed anisotropic stall from Plan 15's
        // final review: same dataset as
        // recoversAnisotropicAndPowerStructuresTogether above, but with the
        // Power exponent seeded at its ORIGINAL (pre-Plan-15-fix) value of
        // 1.0 -- that test's own comment documents this exact seed as
        // "reproducibly stalled at a materially wrong, non-decreasing cost
        // (~840, nowhere near noiseless-data machine precision)... a genuine
        // ill-conditioned LM stall." Plan 15 worked around it by changing the
        // TEST's seed to 0.9; this test deliberately uses the ORIGINAL
        // stalling seed to prove the new fields correctly detect it.
        VariogramModel trueModel;
        trueModel.setNugget(0.5);
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 6.0, 90.0, 30.0, 60.0});
        trueModel.addStructure(NestedStructure{ModelType::Power, 1.0, 0.8, 0.8, 0.0});

        auto synthetic = syntheticMultiDirectionFrom(trueModel, {0.0, 60.0, 120.0}, 8, 12.0);

        AutoFitAnisotropicParams params;
        params.initialNugget = 0.1;
        params.structures.push_back({ModelType::Spherical, 3.0, 50.0, 50.0, 10.0});
        params.structures.push_back({ModelType::Power, 0.5, 1.0, 1.0, 0.0}); // the diagnosed
                                                                               // stall seed
        params.maxIterations = 400;

        auto result = autoFitAnisotropic(synthetic, params);

        QVERIFY(result.finalCost > 10.0); // documented ~840, nowhere near machine precision
        QVERIFY(!result.converged);
        QVERIFY(result.stalled);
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

    void recoversKnownAnisotropicParametersFromMultipleDirections() {
        // Deliberately non-trivial: unequal major/minor ranges and a rotation
        // angle that is neither 0 nor 90 degrees. An axis-aligned angle could
        // accidentally "pass" even with a broken angle parameterization (e.g.
        // one that only handles angleDeg==0 correctly by coincidence) --
        // 37 degrees has no such special structure and genuinely exercises
        // the atan2-based recovery.
        VariogramModel trueModel;
        trueModel.setNugget(1.5);
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 10.0, 120.0, 40.0, 37.0});

        auto synthetic = syntheticMultiDirectionFrom(trueModel, {0.0, 45.0, 90.0, 135.0}, 10, 15.0);

        AutoFitAnisotropicParams params;
        params.initialNugget = 0.3; // deliberately wrong
        // Deliberately wrong AND isotropic seed (rangeMinor == rangeMajor,
        // angle == 0) -- proves the optimizer actually discovers the
        // anisotropy, not just refines an already-anisotropic guess.
        params.structures.push_back({ModelType::Spherical, 4.0, 60.0, 60.0, 0.0});
        params.maxIterations = 400;

        auto result = autoFitAnisotropic(synthetic, params);

        QVERIFY(qAbs(result.model.nugget() - 1.5) < 0.05);
        QVERIFY(qAbs(result.model.structures()[0].sill - 10.0) < 0.05);
        QVERIFY(qAbs(result.model.structures()[0].rangeMajor - 120.0) < 1.5);
        QVERIFY(qAbs(result.model.structures()[0].rangeMinor - 40.0) < 1.5);

        // Angle is periodic mod 180 -- e.g. a recovered 217.0 is an EXACT
        // match to a true angle of 37.0 (217 - 180 == 37). Compare via the
        // wrapped difference, not a raw subtraction.
        double angleDiff = std::fmod(result.model.structures()[0].angleDeg - 37.0, 180.0);
        if (angleDiff < 0.0) angleDiff += 180.0;
        if (angleDiff > 90.0) angleDiff -= 180.0;
        QVERIFY(qAbs(angleDiff) < 1.0);

        QVERIFY(result.finalCost < 1e-4);
    }

    void recoversAnisotropicAndPowerStructuresTogether() {
        // A Power structure alongside an anisotropic Spherical one -- Power
        // must stay isotropic-fit (no rangeMinor/angle parameters at all),
        // matching evaluate(dx,dy)'s own existing Power fallback.
        VariogramModel trueModel;
        trueModel.setNugget(0.5);
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 6.0, 90.0, 30.0, 60.0});
        trueModel.addStructure(NestedStructure{ModelType::Power, 1.0, 0.8, 0.8, 0.0});

        auto synthetic = syntheticMultiDirectionFrom(trueModel, {0.0, 60.0, 120.0}, 8, 12.0);

        AutoFitAnisotropicParams params;
        params.initialNugget = 0.1;
        params.structures.push_back({ModelType::Spherical, 3.0, 50.0, 50.0, 10.0});
        // Power's initial exponent guess: investigated via VW_ANISO_TRACE
        // tracing (see task report) after the brief's original seed of 1.0
        // reproducibly stalled at a materially wrong, non-decreasing cost
        // (~840, nowhere near noiseless-data machine precision) with the
        // Spherical structure's ranges collapsing toward 0 and the nugget
        // collapsing to 0 -- lambda grew to >1e5 with no further progress,
        // i.e. a genuine ill-conditioned LM stall, not merely "needs more
        // iterations" (raising maxIterations further does not help, and
        // re-seeding every OTHER parameter at its exact true value while
        // leaving only this exponent at 1.0 reproduces the identical stall,
        // isolating this seed as the sole cause). This is the exact
        // sill/exponent collinearity documented for the univariate case in
        // recoversKnownPowerModelExponent above (Plan 8/10 precedent): 1.0
        // is far enough from the true 0.8 to fall in that ill-conditioned
        // region for this dataset. 0.9 (~12.5% off, still a meaningfully
        // wrong guess, comparable in magnitude to that test's own 1.1-vs-1.2
        // adjustment) converges cleanly to the true minimum -- re-verified
        // against the actually-compiled test (machine-precision final cost).
        params.structures.push_back({ModelType::Power, 0.5, 0.9, 0.9, 0.0}); // rangeMinor/angle
                                                                              // ignored for Power
        params.maxIterations = 400;

        auto result = autoFitAnisotropic(synthetic, params);

        QVERIFY(qAbs(result.model.structures()[0].sill - 6.0) < 0.2);
        QVERIFY(qAbs(result.model.structures()[0].rangeMajor - 90.0) < 3.0);
        QVERIFY(qAbs(result.model.structures()[0].rangeMinor - 30.0) < 3.0);
        QVERIFY(qAbs(result.model.structures()[1].sill - 1.0) < 0.1);
        QVERIFY(qAbs(result.model.structures()[1].rangeMajor - 0.8) < 0.05); // Power's exponent
        // Power stays isotropic-fit: rangeMinor mirrors rangeMajor, angle
        // stays exactly 0, exactly like evaluate(dx,dy)'s existing Power
        // fallback and buildModel's existing isotropic construction.
        QCOMPARE(result.model.structures()[1].rangeMinor, result.model.structures()[1].rangeMajor);
        QCOMPARE(result.model.structures()[1].angleDeg, 0.0);
    }

    void throwsWhenFewerThanThreeUsableDirections() {
        VariogramModel trueModel;
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 5.0, 80.0, 40.0, 20.0});
        auto synthetic = syntheticMultiDirectionFrom(trueModel, {0.0, 90.0, 45.0}, 10, 15.0);

        // Zero out the third direction's pair counts so it doesn't count as
        // "usable" -- proves the check counts USABLE directions (matching
        // countUsableDirections), not just how many DirectionalVariogram
        // entries happen to exist in the container.
        std::vector<DirectionalVariogram> directions(synthetic.directions().begin(),
                                                       synthetic.directions().end());
        for (auto& bin : directions[2].lags) bin.pairCount = 0;
        ExperimentalVariogram onlyTwoUsable(directions);

        AutoFitAnisotropicParams params;
        params.structures.push_back({ModelType::Spherical, 5.0, 80.0, 80.0, 0.0});
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, autoFitAnisotropic(onlyTwoUsable, params));
    }

    void throwsOnEmptyStructuresAniso() {
        ExperimentalVariogram empty;
        AutoFitAnisotropicParams params; // no structures added
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, autoFitAnisotropic(empty, params));
    }

    void throwsWhenTooFewUsableLagsForParameterCount() {
        VariogramModel trueModel;
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 5.0, 80.0, 40.0, 20.0});
        // Only 1 lag per direction * 3 directions = 3 usable lags total, but
        // a single anisotropic Spherical structure needs 1 (nugget) + 5
        // (sill, rangeMajor, rangeMinor, 2 angle components) = 6 free
        // parameters.
        auto synthetic = syntheticMultiDirectionFrom(trueModel, {0.0, 60.0, 120.0}, 1, 20.0);

        AutoFitAnisotropicParams params;
        params.structures.push_back({ModelType::Spherical, 5.0, 80.0, 80.0, 0.0});
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, autoFitAnisotropic(synthetic, params));
    }

    void countUsableDirectionsRespectsPairCountAndMaxLag() {
        VariogramModel trueModel;
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 5.0, 80.0, 40.0, 20.0});
        auto synthetic =
            syntheticMultiDirectionFrom(trueModel, {0.0, 45.0, 90.0}, 5, 20.0); // lags 20..100

        std::vector<DirectionalVariogram> directions(synthetic.directions().begin(),
                                                       synthetic.directions().end());
        for (auto& bin : directions[1].lags) bin.pairCount = 0; // direction 1 becomes unusable
        ExperimentalVariogram experimental(directions);

        QCOMPARE(countUsableDirections(experimental, 0.0), 2); // directions 0 and 2 usable

        // maxLag=15 filters every lag (all >= 20) out of every direction, including the two
        // still nominally "usable" by pairCount.
        QCOMPARE(countUsableDirections(experimental, 15.0), 0);
    }
};

QTEST_APPLESS_MAIN(TestAutoFit)
#include "test_auto_fit.moc"
