// VarioWinReborn/src/gui/ModelTabWidget.hpp
#pragma once

#include <QWidget>

class Project;
class QDoubleSpinBox;
class QTableWidget;
class QPushButton;
class QLabel;
class LineChartWidget;

class ModelTabWidget : public QWidget {
    Q_OBJECT

public:
    explicit ModelTabWidget(Project* project, QWidget* parent = nullptr);

public slots:
    void addStructure();
    void removeSelectedStructure();
    void rebuildModel();

    // Writes the current model to `path` in GSLIB parameter format. Returns
    // false (no file written) if there are no structures yet. Split from the
    // "Export..." button's QFileDialog so it's testable without a dialog.
    bool exportToGslibFile(const QString& path);

private slots:
    void browseAndExport();

private:
    void refreshChart();

    Project* project_;
    QDoubleSpinBox* nuggetSpin_;
    QTableWidget* structureTable_;
    QPushButton* addButton_;
    QPushButton* removeButton_;
    QPushButton* exportButton_;
    QLabel* statusLabel_;
    LineChartWidget* chart_;
    QTableWidget* fitScoreTable_;
};
