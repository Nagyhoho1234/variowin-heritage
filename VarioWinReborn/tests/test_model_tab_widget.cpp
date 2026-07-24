// VarioWinReborn/tests/test_model_tab_widget.cpp
#include <QtTest>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QTableWidget>
#include <QTemporaryDir>
#include <fstream>
#include <sstream>

#include "LineChartWidget.hpp"
#include "ModelTabWidget.hpp"
#include "Project.hpp"
#include "vw/model/auto_fit.hpp"
#include "vw/types/experimental_variogram.hpp"

class TestModelTabWidget : public QObject {
    Q_OBJECT
private slots:
    void addingAStructureUpdatesProjectModel() {
        Project project;
        ModelTabWidget widget(&project);

        widget.findChild<QDoubleSpinBox*>("nuggetSpin")->setValue(0.3);
        widget.addStructure();

        auto* table = widget.findChild<QTableWidget*>("structureTable");
        QVERIFY(table != nullptr);
        QCOMPARE(table->rowCount(), 1);

        QVERIFY(project.hasModel());
        QCOMPARE(project.model()->nugget(), 0.3);
        QCOMPARE(project.model()->structures().size(), std::size_t(1));
    }

    void removingASelectedStructureUpdatesProjectModel() {
        Project project;
        ModelTabWidget widget(&project);
        widget.addStructure();
        widget.addStructure();

        auto* table = widget.findChild<QTableWidget*>("structureTable");
        table->selectRow(0);
        widget.removeSelectedStructure();

        QCOMPARE(table->rowCount(), 1);
        QCOMPARE(project.model()->structures().size(), std::size_t(1));
    }

    void chartShowsExperimentalAndModelSeriesWhenBothPresent() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 300.0;
        vparams.numLags = 5;
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5}};
        QVERIFY(project.computeVariogram(vparams));

        ModelTabWidget widget(&project);
        widget.addStructure();

        auto* chart = widget.findChild<LineChartWidget*>("modelChart");
        QVERIFY(chart != nullptr);
        QCOMPARE(chart->series().size(), 2); // Experimental + Model
    }

    void exportToGslibFileWritesExpectedContent() {
        Project project;
        ModelTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("nuggetSpin")->setValue(0.2);
        widget.addStructure();

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("model.par");

        const bool ok = widget.exportToGslibFile(path);
        QVERIFY(ok);

        std::ifstream in(path.toStdString());
        std::stringstream buffer;
        buffer << in.rdbuf();
        const std::string content = buffer.str();
        QVERIFY(content.find("0.2") != std::string::npos);
    }

    void exportWithoutAnyStructureFails() {
        Project project;
        ModelTabWidget widget(&project);
        QVERIFY(!widget.exportToGslibFile("unused.par"));
    }

    void fitScoreTableShowsOneRowPerDirection() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 300.0;
        vparams.numLags = 5;
        vparams.directions = {
            vw::variogram::DirectionalParams{0.0, 22.5},
            vw::variogram::DirectionalParams{90.0, 22.5},
        };
        QVERIFY(project.computeVariogram(vparams));

        ModelTabWidget widget(&project);
        widget.addStructure();

        auto* fitTable = widget.findChild<QTableWidget*>("fitScoreTable");
        QVERIFY(fitTable != nullptr);
        QCOMPARE(fitTable->rowCount(), 2);
    }

    void perfectFitScoresNearZero() {
        // A model that exactly reproduces a single-lag experimental value
        // should score a fit near zero for that (contrived) case.
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 100000.0; // one giant bin covering everything
        vparams.numLags = 1;
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5}};
        QVERIFY(project.computeVariogram(vparams));

        const double experimental =
            project.variogram()->directions()[0].lags[0].variogramValue;

        ModelTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("nuggetSpin")->setValue(experimental);
        widget.addStructure(); // default structure adds sill on top; zero it out below
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 1))->setValue(0.0001); // ~0 sill

        auto* fitTable = widget.findChild<QTableWidget*>("fitScoreTable");
        const double score = fitTable->item(0, 1)->text().toDouble();
        QVERIFY(score < experimental * 0.01); // much smaller than the raw value scale
    }

    void fitScoreTableRefreshesWhenVariogramRecomputedElsewhere() {
        // Regression test: ModelTabWidget must react to Project::variogramChanged
        // even when nothing on the widget itself is touched afterwards (e.g. the
        // user recomputes the variogram from the Variogram tab, then switches
        // back to the Model tab).
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        vw::variogram::ComputeParams firstParams;
        firstParams.lagSpacing = 300.0;
        firstParams.numLags = 5;
        firstParams.directions = {vw::variogram::DirectionalParams{0.0, 22.5}};
        QVERIFY(project.computeVariogram(firstParams));

        ModelTabWidget widget(&project);
        widget.addStructure();

        auto* fitTable = widget.findChild<QTableWidget*>("fitScoreTable");
        QVERIFY(fitTable != nullptr);
        QCOMPARE(fitTable->rowCount(), 1);

        // Recompute directly on the Project — simulating the Variogram tab's
        // action — with a different number of directions. Nothing is called on
        // `widget` here; the row-count change must be driven solely by
        // Project::variogramChanged.
        vw::variogram::ComputeParams secondParams;
        secondParams.lagSpacing = 300.0;
        secondParams.numLags = 5;
        secondParams.directions = {
            vw::variogram::DirectionalParams{0.0, 22.5},
            vw::variogram::DirectionalParams{45.0, 22.5},
            vw::variogram::DirectionalParams{90.0, 22.5},
        };
        QVERIFY(project.computeVariogram(secondParams));

        QCOMPARE(fitTable->rowCount(), 3);
    }

    void autoFitRequiresVariogramFirst() {
        Project project;
        ModelTabWidget widget(&project);
        widget.addStructure();
        QVERIFY(!widget.runAutoFit());
    }

    void autoFitUpdatesSpinBoxesTowardBetterFit() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 200.0;
        vparams.numLags = 8;
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5}};
        QVERIFY(project.computeVariogram(vparams));

        ModelTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("nuggetSpin")->setValue(0.3);
        widget.addStructure();

        // Deliberately wrong initial sill guess (the untouched default of 1.0
        // happens to already be close to the true GOSSAN.DAT fit for this
        // lag/direction configuration, which made this assertion pass
        // vacuously before -- pin a guess far from the true fit instead, same
        // pattern the auto_fit unit tests use, so this test actually
        // exercises auto-fit's ability to move the sill).
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        auto* sillSpinBefore = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 1));
        sillSpinBefore->setValue(1.5);
        const double sillBefore = sillSpinBefore->value();

        QVERIFY(widget.runAutoFit());

        // Auto-fit should move the sill away from its deliberately-wrong guess.
        auto* sillSpinAfter = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 1));
        QVERIFY(qAbs(sillSpinAfter->value() - sillBefore) > 0.01);
        QVERIFY(project.hasModel());
    }

    void autoFitStatusReportsStalledDistinctlyFromConverged() {
        // Reproduces Plan 8's ORIGINAL diagnosed false-convergence scenario
        // verbatim (see .superpowers/sdd/progress.md, Plan 8's final review):
        // "false convergence when nugget sits at the degenerate floor AND
        // sill guess is badly wrong on large-magnitude real data." nuggetSpin_
        // is left at its GUI default of 0.0 (the degenerate floor -- same
        // default recoversNuggetFromZeroSeed in test_auto_fit.cpp exercises
        // at the core level) together with a badly-wrong, large-magnitude
        // initial sill guess, against the same real GOSSAN.DAT dataset/
        // variogram setup autoFitUpdatesSpinBoxesTowardBetterFit above
        // already uses. Proves the GUI's status message correctly
        // distinguishes a stall from a genuine "converged" report through the
        // real Project/dataset pipeline, not just that the core
        // AutoFitResult field is correct in isolation (Task 1's unit tests
        // already cover that in isolation, via fabricated synthetic lags
        // bypassing Project entirely).
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 200.0;
        vparams.numLags = 8;
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5}};
        QVERIFY(project.computeVariogram(vparams));

        // Deviation from the brief's design-only seed (documented, per the brief's own
        // "investigate before adjusting" instruction -- this codebase's established
        // root-cause-first pattern, matching Plan 10/15's precedent): the brief proposed
        // 1.0e8 as the "badly-wrong, large-magnitude" sill guess, chosen without running
        // the compiled optimizer. Traced against the actual optimizer: 1.0e8 (and, in
        // fact, any seed sill above roughly 5) makes the very first LM trial step so
        // extreme that all 30 trust-region (lambda) backoff attempts are rejected before a
        // single step is ever accepted -- iterations=0, status "stopped", not "stalled".
        // That is a distinct, uninteresting failure mode (initial guess entirely outside
        // the trust region) from the ill-conditioned-stall behavior this test exists to
        // exercise. A sweep of seed sills against this exact GOSSAN.DAT/nugget-floor setup
        // found a wide, robust "stalled" window of roughly [0.5, 4.5] (confirmed at 0.5,
        // 1.0, 1.5, 2.0, 3.0, 3.2, 3.5, 3.8, 4.0, 4.2, 4.5 -- all stalled), bounded below by
        // genuine convergence (<= ~0.3) and above by the same all-attempts-rejected
        // "stopped" behavior (>= ~5.0). 2.0 sits comfortably in the middle of that window
        // with margin on both sides, so it is used as the test seed instead of 1.0e8.
        ModelTabWidget widget(&project);
        // nuggetSpin_ left at its GUI default of 0.0 -- the degenerate floor.
        widget.addStructure();
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 1))
            ->setValue(2.0); // badly-wrong sill guess, verified robust (see above)

        QVERIFY(widget.runAutoFit());

        auto* status = widget.findChild<QLabel*>("statusLabel");
        QVERIFY(status != nullptr);
        QVERIFY(status->text().contains("stalled"));
        QVERIFY(!status->text().contains("converged"));
    }

    void autoFitFallsBackToIsotropicWithFewerThanThreeDirections() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 200.0;
        vparams.numLags = 8;
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5},
                               vw::variogram::DirectionalParams{90.0, 22.5}}; // only 2 directions
        QVERIFY(project.computeVariogram(vparams));

        ModelTabWidget widget(&project);
        widget.addStructure();
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        auto* minorRangeSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 3));
        auto* angleSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 4));
        const double minorRangeBefore = minorRangeSpin->value();
        const double angleBefore = angleSpin->value();

        QVERIFY(widget.runAutoFit());

        // Isotropic fallback path (existing behavior, unchanged): Minor
        // Range/Angle are never touched by autoFitUnivariate.
        QCOMPARE(minorRangeSpin->value(), minorRangeBefore);
        QCOMPARE(angleSpin->value(), angleBefore);
    }

    void autoFitUsesAnisotropicPathWithThreeOrMoreDirections() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 200.0;
        vparams.numLags = 8;
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5},
                               vw::variogram::DirectionalParams{60.0, 22.5},
                               vw::variogram::DirectionalParams{120.0, 22.5}};
        QVERIFY(project.computeVariogram(vparams));

        ModelTabWidget widget(&project);
        widget.addStructure();
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        auto* minorRangeSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 3));
        auto* angleSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 4));
        minorRangeSpin->setValue(50.0); // deliberately different from the default rangeSpin=100.0
        angleSpin->setValue(10.0);      // deliberately non-zero

        QVERIFY(widget.runAutoFit());

        // Anisotropic path ran: at least one of Minor Range/Angle moved away
        // from the deliberately-set pre-fit values.
        QVERIFY(qAbs(minorRangeSpin->value() - 50.0) > 0.01 ||
                qAbs(angleSpin->value() - 10.0) > 0.01);
        QVERIFY(project.hasModel());
    }

    void autoFitForcedIsotropicWhenIsotropicOnlyCheckedDespiteThreeOrMoreDirections() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 200.0;
        vparams.numLags = 8;
        // Same 3 directions as autoFitUsesAnisotropicPathWithThreeOrMoreDirections above --
        // proves the anisotropic path WOULD run here too (enough directions are configured) if
        // not for the checkbox forcing isotropic-only below.
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5},
                               vw::variogram::DirectionalParams{60.0, 22.5},
                               vw::variogram::DirectionalParams{120.0, 22.5}};
        QVERIFY(project.computeVariogram(vparams));

        ModelTabWidget widget(&project);
        widget.addStructure();
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        auto* minorRangeSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 3));
        auto* angleSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 4));
        minorRangeSpin->setValue(50.0); // deliberately different from Sill/Range's fitted value --
                                         // proves the forced-isotropic branch actively overwrites
                                         // it to declare true isotropy, not just happens to agree
        angleSpin->setValue(10.0);      // deliberately non-zero, same reason

        auto* isotropicOnlyCheckBox = widget.findChild<QCheckBox*>("isotropicOnlyCheckBox");
        QVERIFY(isotropicOnlyCheckBox != nullptr);
        QVERIFY(!isotropicOnlyCheckBox->isChecked()); // unchecked by default -- preserves the
                                                       // existing automatic behavior (including
                                                       // both tests above) for every caller that
                                                       // never touches the checkbox
        isotropicOnlyCheckBox->setChecked(true);

        QVERIFY(widget.runAutoFit());

        QVERIFY(project.hasModel());
        const auto& structure = project.model()->structures()[0];
        // The forced-isotropic branch declares TRUE isotropy explicitly: rangeMinor is synced to
        // the freshly fitted rangeMajor and angleDeg is reset to 0 -- proving the checkbox
        // actually suppressed the anisotropic path (which, per the test above using these same 3
        // directions, would otherwise have moved Minor Range/Angle away from an isotropic state),
        // not just that it exists as an inert widget.
        QCOMPARE(structure.rangeMinor, structure.rangeMajor);
        QCOMPARE(structure.angleDeg, 0.0);
        QCOMPARE(minorRangeSpin->value(), structure.rangeMajor);
        QCOMPARE(angleSpin->value(), 0.0);
    }

    void experimentalSeriesSkipsEmptyLagBins() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 300.0;
        vparams.numLags = 50; // same over-large lag count as the Variogram-tab test
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5}};
        QVERIFY(project.computeVariogram(vparams));

        ModelTabWidget widget(&project);
        widget.addStructure();

        auto* chart = widget.findChild<LineChartWidget*>("modelChart");
        QCOMPARE(chart->series().size(), 2); // series[0]=Experimental, series[1]=Model
        QVERIFY(chart->series()[0].points.size() < 50);
    }

    void addingAStructureCreatesAnisotropyColumns() {
        Project project;
        ModelTabWidget widget(&project);
        widget.addStructure();

        auto* table = widget.findChild<QTableWidget*>("structureTable");
        // Deviation from this test's original expected value (documented, per this
        // codebase's established root-cause-first pattern -- see
        // autoFitStatusReportsStalledDistinctlyFromConverged's precedent above):
        // structureTable_ unconditionally grows to 8 columns (Type, Sill, Range,
        // Minor Range, Angle, Vert. Range, Ang2, Ang3) as of the 3D anisotropy
        // columns change -- columns 5/6/7 are merely HIDDEN (QTableWidget::
        // setColumnHidden), not removed, for a 2D/no-dataset project like this
        // one, so columnCount() itself is unaffected by dimensionality and stays
        // 8 even here. 5 was correct before that change and is not achievable
        // going forward without contradicting the 8-column requirement.
        QCOMPARE(table->columnCount(), 8);
        QVERIFY(table->cellWidget(0, 3) != nullptr); // Minor Range
        QVERIFY(table->cellWidget(0, 4) != nullptr); // Angle
    }

    void chartShowsOneCurvePairPerDirection() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 300.0;
        vparams.numLags = 5;
        vparams.directions = {
            vw::variogram::DirectionalParams{0.0, 22.5},
            vw::variogram::DirectionalParams{90.0, 22.5},
        };
        QVERIFY(project.computeVariogram(vparams));

        ModelTabWidget widget(&project);
        widget.addStructure();

        auto* chart = widget.findChild<LineChartWidget*>("modelChart");
        // 2 directions x (1 experimental + 1 model) = 4 series.
        QCOMPARE(chart->series().size(), 4);
    }

    void anisotropicModelProducesDifferentCurvesPerDirection() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 300.0;
        vparams.numLags = 5;
        vparams.directions = {
            vw::variogram::DirectionalParams{0.0, 22.5},
            vw::variogram::DirectionalParams{90.0, 22.5},
        };
        QVERIFY(project.computeVariogram(vparams));

        ModelTabWidget widget(&project);
        widget.addStructure();

        auto* table = widget.findChild<QTableWidget*>("structureTable");
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 1))->setValue(5.0);  // sill
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 2))->setValue(1000.0); // range (major)
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 3))->setValue(100.0);  // minor range
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 4))->setValue(0.0);    // angle: major axis East

        auto* chart = widget.findChild<LineChartWidget*>("modelChart");
        // Find the two model series (as opposed to the two experimental
        // ones) by name and confirm their y-values differ at the same lag --
        // an anisotropic model must disagree between an East-aligned
        // direction (near its major axis) and a North direction (near its
        // minor axis) at the same distance, unlike an isotropic model.
        // Exact-match on the full series name, not substring containment --
        // "Model 90" contains the character "0", so a naive
        // s.name.contains("Model") && s.name.contains("0") check would
        // false-match BOTH directions against the "east" branch (an actual
        // bug an external review caught in this exact test before it was
        // ever run: it would have failed against fully-correct code).
        double eastModelY = 0.0, northModelY = 0.0;
        for (const auto& s : chart->series()) {
            if (s.name == "Model 0") {
                eastModelY = s.points.size() > 1 ? s.points[1].y() : 0.0;
            }
            if (s.name == "Model 90") {
                northModelY = s.points.size() > 1 ? s.points[1].y() : 0.0;
            }
        }
        QVERIFY(qAbs(eastModelY - northModelY) > 0.1);
    }

    void switchingToPowerBoundsTheRangeSpin() {
        Project project;
        ModelTabWidget widget(&project);
        widget.addStructure();

        auto* table = widget.findChild<QTableWidget*>("structureTable");
        auto* typeCombo = qobject_cast<QComboBox*>(table->cellWidget(0, 0));
        auto* rangeSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 2));

        QCOMPARE(rangeSpin->value(), 100.0); // default, still a valid *range* for non-Power types

        typeCombo->setCurrentIndex(3); // Power (see modelTypeForComboIndex: 0=Spherical..3=Power)

        QVERIFY(rangeSpin->maximum() <= 2.0);
        QVERIFY(rangeSpin->value() <= 1.999); // the out-of-range default must have been clamped
    }

    void refreshFromProjectPopulatesStructureTableFromExternallySetModel() {
        Project project;
        vw::VariogramModel externalModel;
        externalModel.setNugget(0.7);
        externalModel.addStructure(
            vw::NestedStructure{vw::ModelType::Exponential, 3.0, 250.0, 100.0, 45.0});
        externalModel.addStructure(
            vw::NestedStructure{vw::ModelType::Gaussian, 1.5, 600.0, 600.0, 0.0});
        project.setModel(externalModel); // NOT via widget.addStructure()

        ModelTabWidget widget(&project);
        widget.refreshFromProject();

        auto* table = widget.findChild<QTableWidget*>("structureTable");
        QCOMPARE(table->rowCount(), 2);
        QCOMPARE(widget.findChild<QDoubleSpinBox*>("nuggetSpin")->value(), 0.7);

        auto* sillSpin0 = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 1));
        QCOMPARE(sillSpin0->value(), 3.0);
        auto* rangeSpin0 = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 2));
        QCOMPARE(rangeSpin0->value(), 250.0);
    }

    void crossValidateRequiresDatasetAndModel() {
        Project project;
        ModelTabWidget widget(&project);
        QVERIFY(!widget.runCrossValidation()); // no dataset, no model yet
    }

    void crossValidatePopulatesResultsTableAndSummary() {
        // Uses the small 4-point fixtures/points.csv, NOT fixtures/GOSSAN.DAT --
        // LOOCV's documented O(n^4) brute-force cost (design doc's Performance
        // note) would make a 546-point run far too slow for a routine unit test.
        Project project;
        QVERIFY(project.loadVectorFile("fixtures/points.csv"));

        ModelTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("nuggetSpin")->setValue(0.5);
        widget.addStructure();
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 1))->setValue(2.0);    // sill
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 2))->setValue(1000.0); // range

        QVERIFY(widget.runCrossValidation());

        auto* cvTable = widget.findChild<QTableWidget*>("cvResultsTable");
        QVERIFY(cvTable != nullptr);
        QCOMPARE(cvTable->rowCount(), static_cast<int>(project.dataset()->pointCount()));
        QCOMPARE(cvTable->columnCount(), 7); // X, Y, Actual, Estimate, Error, Kriging Variance, Standardized Error

        auto* summaryLabel = widget.findChild<QLabel*>("cvSummaryLabel");
        QVERIFY(summaryLabel != nullptr);
        QVERIFY(!summaryLabel->text().isEmpty());
    }

    void threeDColumnsHiddenForDefaultProjectAndShownAfter3DLoad() {
        Project project;
        ModelTabWidget widget(&project);
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        QVERIFY(table->isColumnHidden(5));
        QVERIFY(table->isColumnHidden(6));
        QVERIFY(table->isColumnHidden(7));

        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));

        QVERIFY(!table->isColumnHidden(5));
        QVERIFY(!table->isColumnHidden(6));
        QVERIFY(!table->isColumnHidden(7));
    }

    void threeDColumnsHideAgainAfterReloadingAs2D() {
        Project project;
        ModelTabWidget widget(&project);
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        QVERIFY(!table->isColumnHidden(5));

        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5)); // reload, no Z column

        QVERIFY(table->isColumnHidden(5));
        QVERIFY(table->isColumnHidden(6));
        QVERIFY(table->isColumnHidden(7));
    }

    void isotropicOnlyCheckBoxHiddenFor3DProjectAndVisibleFor2D() {
        Project project;
        ModelTabWidget widget(&project);
        widget.show();
        auto* checkBox = widget.findChild<QCheckBox*>("isotropicOnlyCheckBox");
        QVERIFY(checkBox->isVisible());

        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));
        QVERIFY(!checkBox->isVisible());

        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        QVERIFY(checkBox->isVisible());
    }

    void addStructureFillsNewColumnsWithDefaultsAndTheyFlowIntoProjectModel() {
        Project project;
        ModelTabWidget widget(&project);
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));

        widget.addStructure();
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        auto* rangeVertSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 5));
        auto* ang2Spin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 6));
        auto* ang3Spin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 7));
        QVERIFY(rangeVertSpin);
        QVERIFY(ang2Spin);
        QVERIFY(ang3Spin);
        QCOMPARE(ang2Spin->value(), 0.0);
        QCOMPARE(ang3Spin->value(), 0.0);

        rangeVertSpin->setValue(55.0);
        ang2Spin->setValue(15.0);
        ang3Spin->setValue(30.0);

        QVERIFY(project.hasModel());
        const auto& structure = project.model()->structures()[0];
        QCOMPARE(structure.rangeVert, 55.0);
        QCOMPARE(structure.ang2, 15.0);
        QCOMPARE(structure.ang3, 30.0);
    }

    void runAutoFitDispatchesToAutoFit3DForA3DDataset() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));

        // Deviation from the brief's design-only directions (documented, per the brief's own
        // "inspect lags, adjust only inputs, don't loosen assertions" instruction -- this
        // codebase's established root-cause-first pattern, matching
        // autoFitStatusReportsStalledDistinctlyFromConverged's precedent above): the brief
        // proposed dip=60/30 with a 22.5 deg tolerance, chosen without checking the fixture's
        // actual geometry. GOSSAN.DAT's elevation column spans only ~108m while its horizontal
        // extent spans ~1500-2500m (measured directly from the fixture) -- since the 3D lag
        // distance h is sqrt(dx^2+dy^2+dz^2) and the direction cone is centered on the full
        // (azimuth,dip) unit vector, a 60-degree dip requires dz ~= h*sin(60) ~= 0.87h, so only
        // lag bins with h <~ 108/0.87 =~ 124 are geometrically possible at all -- confirmed by
        // inspection (project.variogram()->directions()[i].lags pair counts) to leave the
        // dip=60 direction with only 1/8 usable lags and the dip=30 direction with 3/8, a
        // genuine data-density shortfall, not a bug in the dispatch code below. Reducing the
        // dip magnitudes to 15/10 degrees and widening angleToleranceDeg from 22.5 to 30
        // degrees (both azimuth directions keep dip=0, unaffected) brings every direction to
        // 8/8 usable lags, confirmed by the same inspection.
        vw::variogram::ComputeParams computeParams;
        computeParams.lagSpacing = 50.0;
        computeParams.numLags = 8;
        computeParams.directions = {
            {0.0, 30.0, 0.0}, {90.0, 30.0, 0.0}, {0.0, 30.0, 15.0}, {45.0, 30.0, 10.0}};
        QVERIFY(project.computeVariogram(computeParams));

        ModelTabWidget widget(&project);
        widget.addStructure();
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        auto* rangeSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 2));
        auto* minorRangeSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 3));
        auto* angleSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 4));
        auto* rangeVertSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 5));
        rangeSpin->setValue(80.0);
        minorRangeSpin->setValue(80.0);
        rangeVertSpin->setValue(80.0);
        angleSpin->setValue(0.0); // fixed angle -- must come back unchanged, never fit

        const bool ok = widget.runAutoFit();

        QVERIFY(ok);
        QCOMPARE(angleSpin->value(), 0.0); // angle held fixed, not fit
        auto* statusLabel = widget.findChild<QLabel*>("statusLabel");
        QVERIFY(statusLabel->text().contains("converged") || statusLabel->text().contains("stalled") ||
                statusLabel->text().contains("stopped"));
    }

    void runAutoFitReportsInsufficientDirectionsFor3DWithoutCallingAutoFit3D() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));

        vw::variogram::ComputeParams computeParams;
        computeParams.lagSpacing = 50.0;
        computeParams.numLags = 8;
        computeParams.directions = {{0.0, 22.5, 0.0}, {90.0, 22.5, 0.0}}; // only 2, need 3
        QVERIFY(project.computeVariogram(computeParams));

        ModelTabWidget widget(&project);
        widget.addStructure();

        const bool ok = widget.runAutoFit();

        QVERIFY(!ok);
        auto* statusLabel = widget.findChild<QLabel*>("statusLabel");
        QVERIFY(statusLabel->text().contains("3 usable 3D directions"));
    }

    void refreshFromProjectRestoresThreeDColumnValues() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));
        vw::VariogramModel model;
        vw::NestedStructure s{vw::ModelType::Spherical, 2.0, 100.0, 50.0, 30.0};
        s.rangeVert = 70.0;
        s.ang2 = 12.0;
        s.ang3 = 8.0;
        model.addStructure(s);
        project.setModel(model);

        ModelTabWidget widget(&project);
        widget.refreshFromProject();

        auto* table = widget.findChild<QTableWidget*>("structureTable");
        auto* rangeVertSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 5));
        auto* ang2Spin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 6));
        auto* ang3Spin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 7));
        QCOMPARE(rangeVertSpin->value(), 70.0);
        QCOMPARE(ang2Spin->value(), 12.0);
        QCOMPARE(ang3Spin->value(), 8.0);
    }
};

QTEST_MAIN(TestModelTabWidget)
#include "test_model_tab_widget.moc"
