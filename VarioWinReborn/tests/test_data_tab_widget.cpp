// VarioWinReborn/tests/test_data_tab_widget.cpp
#include <QtTest>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTableView>

#include "DataTabWidget.hpp"
#include "LineChartWidget.hpp"
#include "Project.hpp"
#include "vw/geometry/cell_declustering.hpp"
#include "vw/transform/data_transform.hpp"

class TestDataTabWidget : public QObject {
    Q_OBJECT
private slots:
    void openFilePopulatesColumnCombos() {
        Project project;
        DataTabWidget widget(&project);

        widget.openFile("fixtures/GOSSAN.DAT");

        auto* xCombo = widget.findChild<QComboBox*>("xColumnCombo");
        QVERIFY(xCombo != nullptr);
        QCOMPARE(xCombo->count(), 7);
        QCOMPARE(xCombo->itemText(1), QString("easting   metres"));
    }

    void confirmLoadPopulatesTableAndProject() {
        Project project;
        DataTabWidget widget(&project);

        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        QVERIFY(project.hasDataset());
        QCOMPARE(project.dataset()->pointCount(), std::size_t(546));

        auto* table = widget.findChild<QTableView*>("dataTableView");
        QVERIFY(table != nullptr);
        QVERIFY(table->model() != nullptr);
        QCOMPARE(table->model()->rowCount(), 546);
        QCOMPARE(table->model()->columnCount(), 4); // x, y, value, weight
    }

    void openFilePopulatesZColumnComboWithNoneFirst() {
        Project project;
        DataTabWidget widget(&project);

        widget.openFile("fixtures/GOSSAN.DAT");

        auto* zCombo = widget.findChild<QComboBox*>("zColumnCombo");
        QVERIFY(zCombo != nullptr);
        QCOMPARE(zCombo->count(), 8); // "(none)" + 7 variable names
        QCOMPARE(zCombo->itemText(0), QString("(none)"));
        QCOMPARE(zCombo->itemText(4), QString("elevation metres")); // index 4 = "(none)" + column 3
    }

    void confirmLoadWithNoneZSelectionStaysDefaultUnchanged2D() {
        Project project;
        DataTabWidget widget(&project);

        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        // zColumnCombo left at its default index 0 ("(none)") deliberately.
        widget.confirmLoad();

        QVERIFY(project.hasDataset());
        QVERIFY(!project.dataset()->is3D());
        QCOMPARE(project.geoEasZColumn(), -1);
    }

    void confirmLoadWithZSelectionLoads3DDataset() {
        Project project;
        DataTabWidget widget(&project);

        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.findChild<QComboBox*>("zColumnCombo")->setCurrentIndex(4); // elevation
        widget.confirmLoad();

        QVERIFY(project.hasDataset());
        QVERIFY(project.dataset()->is3D());
        QCOMPARE(project.geoEasZColumn(), 3);
    }

    void openVectorFileSingleFieldLoadsImmediatelyWithPickerDisabled() {
        Project project;
        DataTabWidget widget(&project);

        widget.openVectorFile("fixtures/points.csv");

        QVERIFY(project.hasDataset());
        QCOMPARE(project.dataset()->pointCount(), std::size_t(4));
        QCOMPARE(project.vectorValueField(), QString("value"));

        auto* combo = widget.findChild<QComboBox*>("vectorValueFieldCombo");
        QVERIFY(combo != nullptr);
        QCOMPARE(combo->count(), 1);
        auto* loadButton = widget.findChild<QPushButton*>("vectorLoadButton");
        QVERIFY(loadButton != nullptr);
        QVERIFY(!loadButton->isEnabled());
    }

    void openVectorFileMultipleFieldsRequiresExplicitConfirm() {
        Project project;
        DataTabWidget widget(&project);

        widget.openVectorFile("fixtures/points_multi_value.csv");

        // Nothing loaded yet -- the whole point of the picker.
        QVERIFY(!project.hasDataset());

        auto* combo = widget.findChild<QComboBox*>("vectorValueFieldCombo");
        QVERIFY(combo != nullptr);
        QCOMPARE(combo->count(), 2);
        QCOMPARE(combo->itemText(0), QString("gold"));
        QCOMPARE(combo->itemText(1), QString("silver"));
        auto* loadButton = widget.findChild<QPushButton*>("vectorLoadButton");
        QVERIFY(loadButton != nullptr);
        QVERIFY(loadButton->isEnabled());
    }

    void confirmVectorLoadUsesTheSelectedField() {
        Project project;
        DataTabWidget widget(&project);

        widget.openVectorFile("fixtures/points_multi_value.csv");
        widget.findChild<QComboBox*>("vectorValueFieldCombo")->setCurrentIndex(1); // "silver"
        widget.confirmVectorLoad();

        QVERIFY(project.hasDataset());
        QCOMPARE(project.vectorValueField(), QString("silver"));
        QVERIFY(qAbs(project.dataset()->points()[0].values[0] - 5.5) < 1e-9);

        auto* table = widget.findChild<QTableView*>("dataTableView");
        QCOMPARE(table->model()->rowCount(), 4);
    }

    void confirmLoadClearsStaleVectorPickerState() {
        // Regression coverage for the staleness fix folded into this task:
        // after loading a GeoEAS file, a previously-populated vector picker
        // must not be left claiming a field selection that no longer applies
        // to the now-active (GeoEAS) dataset -- the exact bug class this
        // codebase has hit before (browseAndLoadVectorFile already clears
        // the GeoEAS combos symmetrically; confirmLoad() did not clear the
        // vector combo until this fix).
        Project project;
        DataTabWidget widget(&project);

        widget.openVectorFile("fixtures/points_multi_value.csv");
        QVERIFY(widget.findChild<QPushButton*>("vectorLoadButton")->isEnabled());

        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        QCOMPARE(project.datasetSourceKind(), Project::DatasetSourceKind::GeoEas);
        QVERIFY(!widget.findChild<QPushButton*>("vectorLoadButton")->isEnabled());
        QCOMPARE(widget.findChild<QComboBox*>("vectorValueFieldCombo")->count(), 0);
    }

    void refreshFromProjectRestoresVectorFieldSelection() {
        Project project;
        QVERIFY(project.loadVectorFile("fixtures/points_multi_value.csv", "silver"));

        DataTabWidget widget(&project);
        widget.refreshFromProject();

        auto* combo = widget.findChild<QComboBox*>("vectorValueFieldCombo");
        QVERIFY(combo != nullptr);
        QCOMPARE(combo->count(), 2);
        QCOMPARE(combo->currentText(), QString("silver"));
        QVERIFY(widget.findChild<QPushButton*>("vectorLoadButton")->isEnabled());
    }

    void runDeclusteringUpdatesProjectAndStatsLabel() {
        Project project;
        DataTabWidget widget(&project);
        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        widget.findChild<QSpinBox*>("numCellSizesSpin")->setValue(3);
        widget.findChild<QDoubleSpinBox*>("minCellSizeSpin")->setValue(50.0);
        widget.findChild<QDoubleSpinBox*>("maxCellSizeSpin")->setValue(500.0);
        widget.findChild<QSpinBox*>("numOffsetsSpin")->setValue(2);
        widget.runDeclustering();

        QVERIFY(project.hasDeclusterResult());
        auto* statsLabel = widget.findChild<QLabel*>("declusterStatsLabel");
        QVERIFY(statsLabel != nullptr);
        QVERIFY(!statsLabel->text().isEmpty());
    }

    void polygonalMethodCallsProjectDeclusterPolygon() {
        Project project;
        DataTabWidget widget(&project);
        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        auto* methodCombo = widget.findChild<QComboBox*>("declusterMethodCombo");
        QVERIFY(methodCombo != nullptr);
        methodCombo->setCurrentIndex(1); // "Polygonal"

        widget.runDeclustering();

        // Polygonal declustering has no CellDeclusterResult -- confirm via
        // the effect (weights actually changed) rather than that struct.
        QVERIFY(project.dataset()->points()[0].weight != 1.0 ||
                project.dataset()->points()[1].weight != 1.0);
    }

    void refreshFromProjectPopulatesColumnsTableAndDeclusterControls() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::geometry::CellDeclusterParams params;
        params.numCellSizes = 3;
        params.minCellSize = 50.0;
        params.maxCellSize = 500.0;
        params.numOffsets = 2;
        QVERIFY(project.declusterCell(params));

        DataTabWidget widget(&project);
        widget.refreshFromProject();

        auto* xCombo = widget.findChild<QComboBox*>("xColumnCombo");
        QCOMPARE(xCombo->currentIndex(), 1);
        auto* valueCombo = widget.findChild<QComboBox*>("valueColumnCombo");
        QCOMPARE(valueCombo->currentIndex(), 5);

        auto* table = widget.findChild<QTableView*>("dataTableView");
        QCOMPARE(table->model()->rowCount(), 546);

        auto* methodCombo = widget.findChild<QComboBox*>("declusterMethodCombo");
        QCOMPARE(methodCombo->currentIndex(), 0); // Cell
        QCOMPARE(widget.findChild<QSpinBox*>("numCellSizesSpin")->value(), 3);
        QCOMPARE(widget.findChild<QDoubleSpinBox*>("minCellSizeSpin")->value(), 50.0);

        // zColumnCombo must also come back on "(none)" -- this project was
        // loaded 2D (no zColumn argument), so a stale non-zero index here
        // would misrepresent Project's actual state.
        auto* zCombo = widget.findChild<QComboBox*>("zColumnCombo");
        QVERIFY(zCombo != nullptr);
        QCOMPARE(zCombo->currentIndex(), 0);
    }

    // State-consistency regression: refreshFromProject() (the path
    // MainWindow's "Open Project..." handler uses) must restore
    // zColumnCombo_'s selection to reflect a dataset that WAS loaded with a
    // real Z column -- not just leave it defaulted to "(none)". This is
    // exactly the class of GUI-staleness bug this widget has hit before
    // (see the transform-controls resync regressions above).
    void refreshFromProjectRestoresZColumnSelection() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3)); // zColumn = elevation

        DataTabWidget widget(&project);
        widget.refreshFromProject();

        auto* zCombo = widget.findChild<QComboBox*>("zColumnCombo");
        QVERIFY(zCombo != nullptr);
        QCOMPARE(zCombo->currentIndex(), 4); // "(none)" + column 3 = index 4
    }

    // State-consistency regression: switching from a 3D GeoEAS load to a
    // Vector load must clear zColumnCombo_ (it becomes irrelevant/stale for
    // a Vector-sourced dataset), mirroring the existing x/y/value clearing
    // in this same branch.
    void loadVectorFieldAfterZSelectionClearsZColumnCombo() {
        Project project;
        DataTabWidget widget(&project);
        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.findChild<QComboBox*>("zColumnCombo")->setCurrentIndex(4); // elevation
        widget.confirmLoad();
        QVERIFY(project.dataset()->is3D());

        widget.openVectorFile("fixtures/points.csv");

        QCOMPARE(project.datasetSourceKind(), Project::DatasetSourceKind::Vector);
        QCOMPARE(widget.findChild<QComboBox*>("zColumnCombo")->count(), 0);
    }

    void runTransformAppliesLogAndUpdatesStatusLabel() {
        Project project;
        DataTabWidget widget(&project);
        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        auto* transformCombo = widget.findChild<QComboBox*>("transformCombo");
        QVERIFY(transformCombo != nullptr);
        transformCombo->setCurrentIndex(1); // "Log"

        widget.runTransform();

        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::Log);
        auto* statusLabel = widget.findChild<QLabel*>("transformStatusLabel");
        QVERIFY(statusLabel != nullptr);
        QVERIFY(!statusLabel->text().isEmpty());
        QVERIFY(!statusLabel->text().contains("failed"));
    }

    void runTransformSurfacesGuardFailureInStatusLabel() {
        Project project;
        DataTabWidget widget(&project);
        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        auto* transformCombo = widget.findChild<QComboBox*>("transformCombo");
        transformCombo->setCurrentIndex(1); // "Log"
        // GOSSAN.DAT's gold column is always positive -- a large negative
        // shift makes every value + shift <= 0, guaranteed to trip the guard.
        widget.findChild<QDoubleSpinBox*>("logShiftSpin")->setValue(-1000.0);

        widget.runTransform();

        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::None);
        auto* statusLabel = widget.findChild<QLabel*>("transformStatusLabel");
        QVERIFY(statusLabel->text().contains("failed"));
    }

    void logShiftSpinIsOnlyEnabledForLogTransform() {
        Project project;
        DataTabWidget widget(&project);

        auto* transformCombo = widget.findChild<QComboBox*>("transformCombo");
        auto* logShiftSpin = widget.findChild<QDoubleSpinBox*>("logShiftSpin");
        QVERIFY(transformCombo != nullptr);
        QVERIFY(logShiftSpin != nullptr);
        QVERIFY(!logShiftSpin->isEnabled()); // "None" is the default selection

        transformCombo->setCurrentIndex(1); // "Log"
        QVERIFY(logShiftSpin->isEnabled());

        transformCombo->setCurrentIndex(2); // "Normal Score"
        QVERIFY(!logShiftSpin->isEnabled());
    }

    void refreshFromProjectRestoresTransformSelection() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        QVERIFY(project.applyTransform(vw::transform::TransformKind::Log, 3.5));

        DataTabWidget widget(&project);
        widget.refreshFromProject();

        auto* transformCombo = widget.findChild<QComboBox*>("transformCombo");
        QCOMPARE(transformCombo->currentIndex(), 1); // "Log"
        auto* logShiftSpin = widget.findChild<QDoubleSpinBox*>("logShiftSpin");
        QCOMPARE(logShiftSpin->value(), 3.5);
    }

    // Regression test for gap #1: a successful transform followed by a
    // failed transform attempt must not leave transformCombo_ stuck on the
    // rejected selection -- it should revert to reflect Project's actual
    // (unchanged) dataTransform() state.
    void runTransformFailureRevertsComboToProjectState() {
        Project project;
        DataTabWidget widget(&project);
        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        auto* transformCombo = widget.findChild<QComboBox*>("transformCombo");
        auto* logShiftSpin = widget.findChild<QDoubleSpinBox*>("logShiftSpin");

        // First, successfully apply a Log transform so the combo starts on
        // something other than "None".
        transformCombo->setCurrentIndex(1); // "Log"
        widget.runTransform();
        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::Log);
        QCOMPARE(transformCombo->currentIndex(), 1);

        // Now select Log again with a shift that guarantees every value +
        // shift <= 0, tripping the guard. Project::applyTransform leaves
        // dataTransform_ unchanged (still Log) on failure, but the combo
        // was already on "Log" from the prior success -- so exercise the
        // actual staleness scenario by switching selection and shift to
        // something that fails while Project's committed state differs
        // from what the user is attempting.
        logShiftSpin->setValue(-1000.0);
        widget.runTransform();

        auto* statusLabel = widget.findChild<QLabel*>("transformStatusLabel");
        QVERIFY(statusLabel->text().contains("failed"));
        // dataTransform_ is left unchanged by the failed attempt (still the
        // previously-applied Log transform from before).
        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::Log);
        // The combo must reflect that unchanged committed state, not
        // whatever partial UI selection was in flight when it failed.
        QCOMPARE(transformCombo->currentIndex(), 1); // "Log"
        QCOMPARE(logShiftSpin->value(), project.dataTransformLogShift());
    }

    // Second half of the gap #1 regression: start from "None", attempt a
    // Log transform that fails the guard, and confirm the combo reverts to
    // "None" (project_->dataTransform() is unchanged by the failure)
    // instead of staying on the rejected "Log" selection.
    void runTransformFailureFromNoneRevertsComboToNone() {
        Project project;
        DataTabWidget widget(&project);
        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        auto* transformCombo = widget.findChild<QComboBox*>("transformCombo");
        transformCombo->setCurrentIndex(1); // "Log"
        widget.findChild<QDoubleSpinBox*>("logShiftSpin")->setValue(-1000.0);

        widget.runTransform();

        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::None);
        QCOMPARE(transformCombo->currentIndex(), 0); // "None" -- was "Log" before the fix
    }

    // Regression test for gap #2: re-declustering after a transform was
    // applied invalidates the transform (Project resets dataTransform_ to
    // None), but runDeclustering() previously left transformCombo_ and
    // transformStatusLabel_ stale.
    void runDeclusteringResyncsTransformControlsAfterInvalidation() {
        Project project;
        DataTabWidget widget(&project);
        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        auto* transformCombo = widget.findChild<QComboBox*>("transformCombo");
        transformCombo->setCurrentIndex(1); // "Log"
        widget.runTransform();
        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::Log);

        auto* statusLabel = widget.findChild<QLabel*>("transformStatusLabel");
        QVERIFY(statusLabel->text().contains("Transform applied"));

        widget.findChild<QSpinBox*>("numCellSizesSpin")->setValue(3);
        widget.findChild<QDoubleSpinBox*>("minCellSizeSpin")->setValue(50.0);
        widget.findChild<QDoubleSpinBox*>("maxCellSizeSpin")->setValue(500.0);
        widget.findChild<QSpinBox*>("numOffsetsSpin")->setValue(2);
        widget.runDeclustering();

        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::None);
        QCOMPARE(transformCombo->currentIndex(), 0); // "None" -- was "Log" before the fix
        QVERIFY(!statusLabel->text().contains("Transform applied"));
    }

    // Regression test for gap #3: loading a new GeoEAS file resets
    // Project's dataTransform() to None, but confirmLoad() previously left
    // transformCombo_ showing the previous dataset's transform selection.
    void confirmLoadResetsTransformComboToNone() {
        Project project;
        DataTabWidget widget(&project);
        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        auto* transformCombo = widget.findChild<QComboBox*>("transformCombo");
        transformCombo->setCurrentIndex(1); // "Log"
        widget.runTransform();
        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::Log);

        // Re-load the same GeoEAS file, simulating loading a fresh dataset.
        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::None);
        QCOMPARE(transformCombo->currentIndex(), 0); // "None" -- was "Log" before the fix
    }

    // Regression test for the re-review finding: syncTransformControlsFromProject()
    // deliberately never touches transformStatusLabel_, but confirmLoad()'s
    // success path previously called it and stopped there, leaving the label
    // showing a stale "Transform applied." from a transform applied to the
    // previously loaded dataset even though the combo and Project's
    // dataTransform() both now say "None".
    void confirmLoadResetsTransformStatusLabel() {
        Project project;
        DataTabWidget widget(&project);
        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        auto* transformCombo = widget.findChild<QComboBox*>("transformCombo");
        auto* statusLabel = widget.findChild<QLabel*>("transformStatusLabel");
        transformCombo->setCurrentIndex(1); // "Log"
        widget.runTransform();
        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::Log);
        QVERIFY(statusLabel->text().contains("Transform applied"));

        // Re-load the same GeoEAS file, simulating loading a fresh dataset.
        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::None);
        QVERIFY(!statusLabel->text().contains("Transform applied"));
        QVERIFY(statusLabel->text().contains("No transform"));
    }

    // Regression test for the re-review finding (follow-up to the
    // confirmLoad()/browseAndLoadVectorFile() fix above): refreshFromProject()
    // -- the path MainWindow's "Open Project..." handler calls on its single,
    // persistent DataTabWidget -- also calls syncTransformControlsFromProject()
    // and previously stopped there, leaving transformStatusLabel_ showing a
    // stale "Transform applied." from a transform applied earlier in the same
    // session even though the combo and Project::dataTransform() both now say
    // "None". Reuses a single DataTabWidget instance across both phases (a
    // fresh-instance-per-test structure would never exercise the label's
    // stale carry-over from a prior session, since a fresh widget's label
    // starts blank rather than "Transform applied.").
    void refreshFromProjectResetsTransformStatusLabel() {
        Project project;
        DataTabWidget widget(&project);
        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        auto* transformCombo = widget.findChild<QComboBox*>("transformCombo");
        auto* statusLabel = widget.findChild<QLabel*>("transformStatusLabel");
        transformCombo->setCurrentIndex(1); // "Log"
        widget.runTransform();
        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::Log);
        QVERIFY(statusLabel->text().contains("Transform applied"));

        // Mutate project_ in place the way MainWindow's "Open Project..."
        // handler does (project_->loadFromFile(), bypassing this widget's
        // own openFile()/confirmLoad() slots entirely) so that
        // dataTransform() resets to None without any DataTabWidget slot
        // having had a chance to resync the label itself -- isolating
        // refreshFromProject()'s own responsibility to do so.
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::None);
        QVERIFY(statusLabel->text().contains("Transform applied")); // still stale

        widget.refreshFromProject();

        QVERIFY(!statusLabel->text().contains("Transform applied"));
        QVERIFY(statusLabel->text().contains("No transform"));
    }

    // Regression test for the "no dataset loaded" Minor finding: clicking
    // Apply Transform with no dataset loaded must produce an informative
    // status message instead of a bare "Transform failed: ".
    void runTransformWithNoDatasetShowsInformativeMessage() {
        Project project;
        DataTabWidget widget(&project);

        widget.runTransform();

        auto* statusLabel = widget.findChild<QLabel*>("transformStatusLabel");
        QCOMPARE(statusLabel->text(), QString("Transform failed: no data loaded."));
    }

    // Regression test for the logShiftSpin_ Minor finding: moving the
    // combo away from "Log" via syncTransformControlsFromProject() (here,
    // triggered by decluster invalidation) must reset the displayed shift
    // value back to its 0.0 default.
    void syncTransformControlsResetsLogShiftWhenNotLog() {
        Project project;
        DataTabWidget widget(&project);
        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        auto* transformCombo = widget.findChild<QComboBox*>("transformCombo");
        auto* logShiftSpin = widget.findChild<QDoubleSpinBox*>("logShiftSpin");
        transformCombo->setCurrentIndex(1); // "Log"
        logShiftSpin->setValue(7.25);
        widget.runTransform();
        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::Log);
        QCOMPARE(logShiftSpin->value(), 7.25);

        widget.findChild<QSpinBox*>("numCellSizesSpin")->setValue(3);
        widget.findChild<QDoubleSpinBox*>("minCellSizeSpin")->setValue(50.0);
        widget.findChild<QDoubleSpinBox*>("maxCellSizeSpin")->setValue(500.0);
        widget.findChild<QSpinBox*>("numOffsetsSpin")->setValue(2);
        widget.runDeclustering();

        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::None);
        QCOMPARE(logShiftSpin->value(), 0.0);
    }

    void anisotropyYFlowsIntoCellDeclusterParamsForBoth2DAnd3D() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        DataTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("anisotropyYSpin")->setValue(2.5);

        widget.runDeclustering();

        QVERIFY(project.declusterMethod() == Project::DeclusterMethod::Cell);
        QCOMPARE(project.lastCellDeclusterParams()->anisotropyY, 2.5);
    }

    void anisotropyZSpinHiddenForDefaultProjectAndShownAfter3DLoadAndFlowsIntoParams() {
        Project project;
        DataTabWidget widget(&project);
        widget.show();
        auto* zSpin = widget.findChild<QDoubleSpinBox*>("anisotropyZSpin");
        QVERIFY(zSpin);
        QVERIFY(!zSpin->isVisible());

        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));
        widget.refreshFromProject();
        QVERIFY(zSpin->isVisible());

        zSpin->setValue(3.5);
        widget.runDeclustering();

        QCOMPARE(project.lastCellDeclusterParams()->anisotropyZ, 3.5);
    }

    void polygonalDisabledAndResetToCellWhen3DDatasetLoadedWhilePolygonalSelected() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5)); // 2D first
        DataTabWidget widget(&project);
        widget.refreshFromProject();
        auto* methodCombo = widget.findChild<QComboBox*>("declusterMethodCombo");
        methodCombo->setCurrentIndex(1); // Polygonal
        QCOMPARE(methodCombo->currentIndex(), 1);

        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3)); // reload as 3D
        widget.refreshFromProject();

        QCOMPARE(methodCombo->currentIndex(), 0); // reset to Cell
        auto* declusterStatsLabel = widget.findChild<QLabel*>("declusterStatsLabel");
        QVERIFY(declusterStatsLabel->text().contains("2D-only"));
    }

    // Proactive fix (found while implementing this task, same bug class as
    // Task 3's VariogramTabWidget::refreshFromProject() gap): the existing
    // decluster-params restore block in refreshFromProject() restored
    // numCellSizes/minCellSize/maxCellSize/numOffsets from
    // lastCellDeclusterParams() but not anisotropyY/anisotropyZ, so reloading
    // a saved project via "Open Project..." would silently leave both
    // anisotropy spin boxes at their construction default (1.0) instead of
    // the project's actual saved values.
    void refreshFromProjectRestoresAnisotropyYAndZFromCellDeclusterParams() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3)); // 3D dataset
        vw::geometry::CellDeclusterParams params;
        params.numCellSizes = 3;
        params.minCellSize = 50.0;
        params.maxCellSize = 500.0;
        params.numOffsets = 2;
        params.anisotropyY = 2.5;
        params.anisotropyZ = 4.5;
        QVERIFY(project.declusterCell(params));

        DataTabWidget widget(&project);
        widget.refreshFromProject();

        QCOMPARE(widget.findChild<QDoubleSpinBox*>("anisotropyYSpin")->value(), 2.5);
        QCOMPARE(widget.findChild<QDoubleSpinBox*>("anisotropyZSpin")->value(), 4.5);
    }

    void runDeclusteringPopulatesCurveChartWithNumCellSizesPlusOnePoints() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        DataTabWidget widget(&project);
        widget.findChild<QSpinBox*>("numCellSizesSpin")->setValue(5);

        widget.runDeclustering();

        auto* chart = widget.findChild<LineChartWidget*>("declusterCurveChart");
        QVERIFY(chart);
        QCOMPARE(chart->series().size(), 1);
        QCOMPARE(chart->series()[0].points.size(), 6); // numCellSizes(5) + 1 candidate sizes

        // Cross-check against Project's own already-computed result, not a
        // separately re-derived expectation: the chart must show exactly
        // what declusterResult()->curve contains, point for point.
        const auto& curve = project.declusterResult()->curve;
        QCOMPARE(chart->series()[0].points.size(), static_cast<int>(curve.size()));
        for (int i = 0; i < chart->series()[0].points.size(); ++i) {
            QCOMPARE(chart->series()[0].points[i].x(), curve[static_cast<std::size_t>(i)].first);
            QCOMPARE(chart->series()[0].points[i].y(), curve[static_cast<std::size_t>(i)].second);
        }
    }

    void declusterCurveChartClearsOnFailedDecluster() {
        Project project; // no dataset loaded
        DataTabWidget widget(&project);

        widget.runDeclustering();

        auto* chart = widget.findChild<LineChartWidget*>("declusterCurveChart");
        QVERIFY(chart->series().isEmpty());
    }
};

QTEST_MAIN(TestDataTabWidget)
#include "test_data_tab_widget.moc"
