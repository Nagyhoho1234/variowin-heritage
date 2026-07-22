// VarioWinReborn/src/gui/LineChartWidget.hpp
#pragma once

#include <QColor>
#include <QPointF>
#include <QString>
#include <QVector>
#include <QWidget>

class LineChartWidget : public QWidget {
    Q_OBJECT

public:
    struct Series {
        QString name;
        QVector<QPointF> points;
        QColor color;
    };

    explicit LineChartWidget(QWidget* parent = nullptr);

    void setSeries(const QVector<Series>& series);
    const QVector<Series>& series() const { return series_; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QVector<Series> series_;
};
