// VarioWinReborn/src/gui/LineChartWidget.cpp
#include "LineChartWidget.hpp"

#include <QPainter>
#include <algorithm>
#include <limits>

LineChartWidget::LineChartWidget(QWidget* parent) : QWidget(parent) {
    setMinimumSize(300, 200);
}

void LineChartWidget::setSeries(const QVector<Series>& series) {
    series_ = series;
    update();
}

void LineChartWidget::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), Qt::white);

    if (series_.isEmpty()) {
        return;
    }

    double xMin = std::numeric_limits<double>::max();
    double xMax = std::numeric_limits<double>::lowest();
    double yMin = std::numeric_limits<double>::max();
    double yMax = std::numeric_limits<double>::lowest();
    bool anyPoints = false;
    for (const auto& s : series_) {
        for (const auto& p : s.points) {
            anyPoints = true;
            xMin = std::min(xMin, p.x());
            xMax = std::max(xMax, p.x());
            yMin = std::min(yMin, p.y());
            yMax = std::max(yMax, p.y());
        }
    }
    if (!anyPoints || xMax <= xMin || yMax <= yMin) {
        return;
    }

    const int margin = 30;
    const QRectF plotArea(margin, margin, width() - 2 * margin, height() - 2 * margin);

    auto toWidget = [&](const QPointF& p) {
        const double nx = (p.x() - xMin) / (xMax - xMin);
        const double ny = (p.y() - yMin) / (yMax - yMin);
        return QPointF(plotArea.left() + nx * plotArea.width(),
                        plotArea.bottom() - ny * plotArea.height());
    };

    painter.setPen(Qt::black);
    painter.drawRect(plotArea);

    for (const auto& s : series_) {
        if (s.points.isEmpty()) {
            continue;
        }
        painter.setPen(QPen(s.color, 2));
        for (int i = 0; i + 1 < s.points.size(); ++i) {
            painter.drawLine(toWidget(s.points[i]), toWidget(s.points[i + 1]));
        }
        painter.setBrush(s.color);
        for (const auto& p : s.points) {
            painter.drawEllipse(toWidget(p), 3, 3);
        }
    }
}
