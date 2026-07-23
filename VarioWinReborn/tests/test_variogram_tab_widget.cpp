// VarioWinReborn/tests/test_variogram_tab_widget.cpp
#include <QtTest>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QListWidget>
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

    void addingTwoDirectionsComputesBoth() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        VariogramTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("lagSpacingSpin")->setValue(300.0);
        widget.findChild<QSpinBox*>("numLagsSpin")->setValue(5);

        widget.findChild<QDoubleSpinBox*>("directionSpin")->setValue(0.0);
        widget.addDirection();
        widget.findChild<QDoubleSpinBox*>("directionSpin")->setValue(90.0);
        widget.addDirection();

        auto* list = widget.findChild<QListWidget*>("directionList");
        QCOMPARE(list->count(), 2);

        widget.compute();

        QCOMPARE(project.variogram()->directions().size(), std::size_t(2));
        auto* chart = widget.findChild<LineChartWidget*>("variogramChart");
        QCOMPARE(chart->series().size(), 2);
    }

    void measureSelectorChangesPlottedValues() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        VariogramTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("lagSpacingSpin")->setValue(300.0);
        widget.findChild<QSpinBox*>("numLagsSpin")->setValue(5);
        widget.addDirection();
        widget.compute();

        auto* chart = widget.findChild<LineChartWidget*>("variogramChart");
        const auto variogramY = chart->series()[0].points[1].y();

        auto* measureCombo = widget.findChild<QComboBox*>("measureCombo");
        QVERIFY(measureCombo != nullptr);
        measureCombo->setCurrentIndex(2); // Correlogram
        widget.compute(); // re-plot with the new measure selection

        const auto correlogramY = chart->series()[0].points[1].y();
        QVERIFY(qAbs(variogramY - correlogramY) > 1e-6); // different scales, must differ
    }

    void chartSkipsEmptyLagBins() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        VariogramTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("lagSpacingSpin")->setValue(300.0);
        // Deliberately far more lags than GOSSAN.DAT's extent supports, so
        // several trailing bins are guaranteed empty (pairCount == 0).
        widget.findChild<QSpinBox*>("numLagsSpin")->setValue(50);

        widget.compute();

        auto* chart = widget.findChild<LineChartWidget*>("variogramChart");
        QCOMPARE(chart->series().size(), 1);
        QVERIFY(chart->series()[0].points.size() < 50);

        // The lag TABLE is unaffected by this fix -- it's still meant to show
        // every requested lag, including empty ones, as a diagnostic (you can
        // see "this bin got 0 pairs"). Only the chart plot must skip them.
        auto* table = widget.findChild<QTableView*>("lagTableView");
        QCOMPARE(table->model()->rowCount(), 50);
    }

    void chartClearsWhenDatasetChangesUpstream() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        VariogramTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("lagSpacingSpin")->setValue(300.0);
        widget.findChild<QSpinBox*>("numLagsSpin")->setValue(5);
        widget.compute();

        auto* chart = widget.findChild<LineChartWidget*>("variogramChart");
        QVERIFY(chart->series().size() > 0);
        auto* table = widget.findChild<QTableView*>("lagTableView");
        QVERIFY(table->model()->rowCount() > 0);

        // A reload emits Project::datasetChanged, which resets variogram_ --
        // the previously-plotted result is now stale and must not linger.
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 6));

        QCOMPARE(chart->series().size(), 0);
        QCOMPARE(table->model()->rowCount(), 0);
    }

    void refreshFromProjectPopulatesChartTableAndDirectionList() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 300.0;
        vparams.numLags = 5;
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5},
                               vw::variogram::DirectionalParams{90.0, 22.5}};
        QVERIFY(project.computeVariogram(vparams));

        VariogramTabWidget widget(&project);
        widget.refreshFromProject();

        auto* list = widget.findChild<QListWidget*>("directionList");
        QCOMPARE(list->count(), 2);

        auto* chart = widget.findChild<LineChartWidget*>("variogramChart");
        QCOMPARE(chart->series().size(), 2);

        auto* table = widget.findChild<QTableView*>("lagTableView");
        QCOMPARE(table->model()->rowCount(), 5);
    }
};

QTEST_MAIN(TestVariogramTabWidget)
#include "test_variogram_tab_widget.moc"
