// VarioWinReborn/tests/test_variogram_tab_widget.cpp
#include <QtTest>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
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

    void dipSpinHiddenForDefaultProjectAndShownAfter3DLoad() {
        Project project;
        VariogramTabWidget widget(&project);
        widget.show();
        auto* dipSpin = widget.findChild<QDoubleSpinBox*>("dipSpin");
        QVERIFY(dipSpin);
        QVERIFY(!dipSpin->isVisible());

        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));

        QVERIFY(dipSpin->isVisible());
    }

    void addDirectionStoresNoDipFor2DDatasetAndRealDipFor3D() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5)); // 2D
        VariogramTabWidget widget(&project);

        widget.findChild<QDoubleSpinBox*>("directionSpin")->setValue(45.0);
        widget.findChild<QDoubleSpinBox*>("toleranceSpin")->setValue(10.0);
        widget.addDirection();

        auto* list = widget.findChild<QListWidget*>("directionList");
        QCOMPARE(list->count(), 1);
        QVariantList data2D = list->item(0)->data(Qt::UserRole).toList();
        QVERIFY(!data2D.value(2).isValid()); // no dip stored for a 2D dataset

        Project project3D;
        QVERIFY(project3D.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3)); // 3D
        VariogramTabWidget widget3D(&project3D);
        widget3D.findChild<QDoubleSpinBox*>("directionSpin")->setValue(45.0);
        widget3D.findChild<QDoubleSpinBox*>("toleranceSpin")->setValue(10.0);
        widget3D.findChild<QDoubleSpinBox*>("dipSpin")->setValue(30.0);
        widget3D.addDirection();

        auto* list3D = widget3D.findChild<QListWidget*>("directionList");
        QVariantList data3D = list3D->item(0)->data(Qt::UserRole).toList();
        QVERIFY(data3D.value(2).isValid());
        QCOMPARE(data3D.value(2).toDouble(), 30.0);
    }

    void refreshFromProjectRestoresDipValuesForReplayedThreeDDirections() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3)); // 3D
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 300.0;
        vparams.numLags = 5;
        vw::variogram::DirectionalParams dp{30.0, 15.0};
        dp.dipDeg = 25.0;
        vparams.directions = {dp};
        QVERIFY(project.computeVariogram(vparams));

        VariogramTabWidget widget(&project);
        widget.refreshFromProject();

        auto* list = widget.findChild<QListWidget*>("directionList");
        QCOMPARE(list->count(), 1);
        QVariantList data = list->item(0)->data(Qt::UserRole).toList();
        QVERIFY(data.value(2).isValid());
        QCOMPARE(data.value(2).toDouble(), 25.0);
    }

    void computeReportsDimensionalityMismatchWithoutCallingComputeVariogram() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3)); // 3D dataset
        VariogramTabWidget widget(&project);
        QSignalSpy spy(&project, &Project::variogramChanged);

        // Add a direction while the dataset is 3D (so dipSpin_ is visible and
        // dip gets stored), then defeat that by removing it, add another
        // direction with dip explicitly zeroed via the raw list item so this
        // test exercises the mismatch path deterministically rather than
        // depending on a follow-up 2D-load-then-3D-load sequence to produce a
        // stale 2D-style entry.
        widget.findChild<QDoubleSpinBox*>("directionSpin")->setValue(0.0);
        widget.findChild<QDoubleSpinBox*>("toleranceSpin")->setValue(22.5);
        widget.addDirection(); // stores a real dip (dataset is 3D)
        auto* list = widget.findChild<QListWidget*>("directionList");
        QVariantList data = list->item(0)->data(Qt::UserRole).toList();
        data[2] = QVariant(); // force this entry back to "no dip", simulating a mismatch
        list->item(0)->setData(Qt::UserRole, data);

        widget.compute();

        QCOMPARE(spy.count(), 0); // computeVariogram (which emits variogramChanged) never ran
        auto* statusLabel = widget.findChild<QLabel*>("statusLabel");
        QVERIFY(statusLabel->text().contains("dip"));
    }
};

QTEST_MAIN(TestVariogramTabWidget)
#include "test_variogram_tab_widget.moc"
