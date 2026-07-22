// VarioWinReborn/tests/test_data_tab_widget.cpp
#include <QtTest>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QSpinBox>
#include <QTableView>

#include "DataTabWidget.hpp"
#include "Project.hpp"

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
};

QTEST_MAIN(TestDataTabWidget)
#include "test_data_tab_widget.moc"
