// VarioWinReborn/tests/test_line_chart_widget.cpp
#include <QtTest>
#include <QPixmap>

#include "LineChartWidget.hpp"

class TestLineChartWidget : public QObject {
    Q_OBJECT
private slots:
    void startsWithNoSeries() {
        LineChartWidget chart;
        QCOMPARE(chart.series().size(), 0);
    }

    void setSeriesStoresData() {
        LineChartWidget chart;
        QVector<LineChartWidget::Series> series;
        series.push_back({"Direction 0", {{0.0, 0.0}, {10.0, 5.0}, {20.0, 8.0}}, Qt::blue});
        chart.setSeries(series);

        QCOMPARE(chart.series().size(), 1);
        QCOMPARE(chart.series()[0].points.size(), 3);
        QCOMPARE(chart.series()[0].name, QString("Direction 0"));
    }

    void paintsWithoutCrashingOnEmptyAndPopulatedData() {
        LineChartWidget chart;
        chart.resize(400, 300);

        QPixmap empty(400, 300);
        chart.render(&empty); // must not crash with zero series

        QVector<LineChartWidget::Series> series;
        series.push_back({"S", {{0.0, 1.0}, {1.0, 2.0}}, Qt::red});
        chart.setSeries(series);

        QPixmap populated(400, 300);
        chart.render(&populated); // must not crash with real data
    }
};

QTEST_MAIN(TestLineChartWidget)
#include "test_line_chart_widget.moc"
