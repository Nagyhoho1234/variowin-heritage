// VarioWinReborn/tests/test_variogram_tab_widget.cpp
#include <QtTest>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QTableView>

#include "LineChartWidget.hpp"
#include "Project.hpp"
#include "VariogramTabWidget.hpp"

class TestVariogramTabWidget : public QObject {
    Q_OBJECT
private slots:
    void computePopulatesProjectChartAndTable() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        VariogramTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("lagSpacingSpin")->setValue(300.0);
        widget.findChild<QSpinBox*>("numLagsSpin")->setValue(5);
        widget.findChild<QDoubleSpinBox*>("directionSpin")->setValue(0.0);
        widget.findChild<QDoubleSpinBox*>("toleranceSpin")->setValue(22.5);

        widget.compute();

        QVERIFY(project.hasVariogram());
        QCOMPARE(project.variogram()->directions().size(), std::size_t(1));

        auto* chart = widget.findChild<LineChartWidget*>("variogramChart");
        QVERIFY(chart != nullptr);
        QCOMPARE(chart->series().size(), 1);
        QCOMPARE(chart->series()[0].points.size(), 5);

        auto* table = widget.findChild<QTableView*>("lagTableView");
        QVERIFY(table != nullptr);
        QVERIFY(table->model() != nullptr);
        QCOMPARE(table->model()->rowCount(), 5);
    }

    void computeWithoutDatasetLeavesChartEmpty() {
        Project project;
        VariogramTabWidget widget(&project);
        widget.compute();

        QVERIFY(!project.hasVariogram());
        auto* chart = widget.findChild<LineChartWidget*>("variogramChart");
        QCOMPARE(chart->series().size(), 0);
    }
};

QTEST_MAIN(TestVariogramTabWidget)
#include "test_variogram_tab_widget.moc"
