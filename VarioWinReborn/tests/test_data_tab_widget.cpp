// VarioWinReborn/tests/test_data_tab_widget.cpp
#include <QtTest>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QSpinBox>
#include <QTableView>

#include "DataTabWidget.hpp"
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
};

QTEST_MAIN(TestDataTabWidget)
#include "test_data_tab_widget.moc"
