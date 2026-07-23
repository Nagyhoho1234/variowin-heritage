// VarioWinReborn/tests/test_data_transform.cpp
#include <QtTest>

#include <cmath>

#include "vw/transform/data_transform.hpp"

class TestDataTransform : public QObject {
    Q_OBJECT
private slots:
    void logTransformIsExactForExpConstructedInputs() {
        // ln(e^k) = k exactly (up to floating precision) for any k -- a
        // self-consistent construction that needs no memorized constants.
        const std::vector<double> values = {1.0, std::exp(1.0), std::exp(2.0), std::exp(3.0)};
        const auto result = vw::transform::applyLogTransform(values, 0.0);
        QCOMPARE(result.size(), std::size_t(4));
        QVERIFY(std::abs(result[0] - 0.0) < 1e-9);
        QVERIFY(std::abs(result[1] - 1.0) < 1e-9);
        QVERIFY(std::abs(result[2] - 2.0) < 1e-9);
        QVERIFY(std::abs(result[3] - 3.0) < 1e-9);
    }

    void logTransformAppliesShiftBeforeTakingLog() {
        // (-4 + 5) = 1 -> ln(1) = 0. ((e^2 - 5) + 5) = e^2 -> ln(e^2) = 2.
        const std::vector<double> values = {-4.0, std::exp(2.0) - 5.0};
        const auto result = vw::transform::applyLogTransform(values, 5.0);
        QVERIFY(std::abs(result[0] - 0.0) < 1e-9);
        QVERIFY(std::abs(result[1] - 2.0) < 1e-9);
    }

    void logTransformThrowsOnNonPositiveShiftedValue() {
        const std::vector<double> values = {1.0, -5.0, 3.0};
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument,
                                  vw::transform::applyLogTransform(values, 0.0));
    }

    void logTransformThrowsOnExactZeroShiftedValue() {
        // value + shift == 0 is the boundary: ln(0) is undefined, must throw,
        // not silently produce -infinity.
        const std::vector<double> values = {0.0};
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument,
                                  vw::transform::applyLogTransform(values, 0.0));
    }

    void inverseNormalCdfIsZeroAtExactlyOneHalf() {
        // Exact mathematical identity, not an approximation artifact: the
        // standard normal's median is 0, and Acklam's formula's central
        // branch multiplies its whole numerator by (p - 0.5), which is
        // exactly 0 at p == 0.5.
        QVERIFY(std::abs(vw::transform::inverseNormalCdf(0.5) - 0.0) < 1e-12);
    }

    void inverseNormalCdfMatchesWellKnownQuantiles() {
        // Widely-tabulated standard normal quantiles (every intro stats
        // reference), checked with a deliberately generous tolerance so this
        // targets real implementation bugs (sign errors, wrong branch, wrong
        // formula) rather than approximation noise.
        QVERIFY(std::abs(vw::transform::inverseNormalCdf(0.9) - 1.2816) < 0.01);
        QVERIFY(std::abs(vw::transform::inverseNormalCdf(0.1) - (-1.2816)) < 0.01);
        QVERIFY(std::abs(vw::transform::inverseNormalCdf(0.75) - 0.6745) < 0.01);
        QVERIFY(std::abs(vw::transform::inverseNormalCdf(0.25) - (-0.6745)) < 0.01);
    }

    void normalScoreTransformOfSymmetricFiveInputsIsAntisymmetricAroundMedian() {
        // Unweighted n=5, distinct values -> plotting positions are exactly
        // (0.1, 0.3, 0.5, 0.7, 0.9), symmetric about p=0.5. The median must
        // transform to exactly 0, and the pairs must be exact negatives of
        // each other (up to the approximation's own symmetry) -- an
        // invariant of Phi^-1's symmetry, independent of memorized digits.
        const std::vector<double> values = {10.0, 20.0, 30.0, 40.0, 50.0};
        const std::vector<double> weights(5, 1.0);
        const auto result = vw::transform::applyNormalScoreTransform(values, weights);

        QCOMPARE(result.size(), std::size_t(5));
        QVERIFY(std::abs(result[2]) < 1e-9); // median (value 30) -> z == 0

        QVERIFY(std::abs(result[0] + result[4]) < 1e-6); // p=0.1 vs p=0.9
        QVERIFY(std::abs(result[1] + result[3]) < 1e-6); // p=0.3 vs p=0.7

        // Strictly increasing in input order.
        QVERIFY(result[0] < result[1]);
        QVERIFY(result[1] < result[2]);
        QVERIFY(result[2] < result[3]);
        QVERIFY(result[3] < result[4]);

        // Sanity magnitude check against the well-known z_0.90 quantile.
        QVERIFY(std::abs(result[4] - 1.2816) < 0.01);
    }

    void normalScoreTransformGivesTiedValuesIdenticalOutputAndAveragesTheirRank() {
        // Unweighted n=5, values = [10, 20, 20, 30, 40] (index 1 and 2 tied).
        // Hand-derived plotting positions:
        //   {10}: p=(0+0.5)/5=0.1        -> z ~ -1.2816
        //   {20,20}: p=(1+1.0)/5=0.4     -> z ~ -0.2533 (shared by both)
        //   {30}: p=(3+0.5)/5=0.7        -> z ~ 0.5244
        //   {40}: p=(4+0.5)/5=0.9        -> z ~ 1.2816
        const std::vector<double> values = {10.0, 20.0, 20.0, 30.0, 40.0};
        const std::vector<double> weights(5, 1.0);
        std::vector<vw::transform::NormalScoreLookupEntry> lookup;
        const auto result = vw::transform::applyNormalScoreTransform(values, weights, &lookup);

        QCOMPARE(result[1], result[2]); // exact equality: same computed z written to both
        QVERIFY(std::abs(result[0] - (-1.2816)) < 0.01);
        QVERIFY(std::abs(result[1] - (-0.2533)) < 0.01);
        QVERIFY(std::abs(result[3] - 0.5244) < 0.01);
        QVERIFY(std::abs(result[4] - 1.2816) < 0.01);

        QCOMPARE(lookup.size(), std::size_t(4)); // 4 unique values: 10, 20, 30, 40
        QCOMPARE(lookup[1].originalValue, 20.0);
        QCOMPARE(lookup[1].transformedValue, result[1]);
    }

    void normalScoreTransformIsInvariantToOverallWeightScale() {
        // Only the RATIO of weights should matter, not their absolute scale
        // -- {1,1,2} and {10,10,20} describe the same relative weighting.
        const std::vector<double> values = {1.0, 2.0, 3.0};
        const auto a = vw::transform::applyNormalScoreTransform(values, {1.0, 1.0, 2.0});
        const auto b = vw::transform::applyNormalScoreTransform(values, {10.0, 10.0, 20.0});
        for (std::size_t i = 0; i < 3; ++i) {
            QVERIFY(std::abs(a[i] - b[i]) < 1e-9);
        }
    }

    void normalScoreTransformGivingMoreWeightToLargerValuesLowersSmallerValuesRank() {
        // Giving the largest point double weight pulls the cumulative-
        // probability mass upward, which must LOWER the plotting position
        // (and therefore the transformed value) of every point below it --
        // this is precisely the declustering-bias-correction property the
        // design doc's "Declustering interaction" section describes, checked
        // here as a monotonic comparative property (needs no memorized
        // quantile digits, only that inverseNormalCdf is monotonic, which is
        // true of any correct CDF inverse).
        const std::vector<double> values = {1.0, 2.0, 3.0};
        const auto unweighted = vw::transform::applyNormalScoreTransform(values, {1.0, 1.0, 1.0});
        const auto weighted = vw::transform::applyNormalScoreTransform(values, {1.0, 1.0, 2.0});
        QVERIFY(weighted[0] < unweighted[0]);
        // The doubled-weight point itself lands on the well-known z_0.75
        // quantile: p = (2 + 1.0) / 4 = 0.75.
        QVERIFY(std::abs(weighted[2] - 0.6745) < 0.01);
    }

    void normalScoreTransformOfEmptyInputReturnsEmptyOutput() {
        std::vector<vw::transform::NormalScoreLookupEntry> lookup;
        const auto result = vw::transform::applyNormalScoreTransform({}, {}, &lookup);
        QVERIFY(result.empty());
        QVERIFY(lookup.empty());
    }

    void normalScoreTransformThrowsOnMismatchedWeightsSize() {
        // weights.size() != values.size() must throw rather than
        // out-of-bounds-index into weights[] during the tie-scan.
        const std::vector<double> values = {10.0, 20.0, 30.0};
        const std::vector<double> weights = {1.0, 1.0};
        QVERIFY_THROWS_EXCEPTION(
            std::invalid_argument, vw::transform::applyNormalScoreTransform(values, weights));
    }

    void normalScoreTransformThrowsOnNonPositiveWeight() {
        // A zero weight must throw rather than silently driving the Hazen
        // plotting position out of the open interval (0,1) and propagating
        // NaN/Inf out of inverseNormalCdf. The zero is placed FIRST on
        // purpose: pre-guard, the smallest-value group would get
        // p = (0 + 0.5*0)/totalWeight = 0.0 exactly, and inverseNormalCdf(0.0)
        // evaluates sqrt(-2*log(0)) = +inf -> a non-finite result. (A zero in
        // an interior position would instead land on a still-valid p, so it
        // would not have demonstrated the pre-guard failure this test targets.)
        const std::vector<double> values = {10.0, 20.0, 30.0};
        const std::vector<double> weights = {0.0, 1.0, 1.0};
        QVERIFY_THROWS_EXCEPTION(
            std::invalid_argument, vw::transform::applyNormalScoreTransform(values, weights));
    }
};

QTEST_MAIN(TestDataTransform)
#include "test_data_transform.moc"
