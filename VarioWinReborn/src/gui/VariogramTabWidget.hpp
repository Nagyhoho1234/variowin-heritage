// VarioWinReborn/src/gui/VariogramTabWidget.hpp
#pragma once

#include <QWidget>

class Project;
class QDoubleSpinBox;
class QSpinBox;
class QPushButton;
class QLabel;
class QTableView;
class QListWidget;
class QComboBox;
class LineChartWidget;

class VariogramTabWidget : public QWidget {
    Q_OBJECT

public:
    explicit VariogramTabWidget(Project* project, QWidget* parent = nullptr);

public slots:
    void compute();
    void addDirection();
    void removeSelectedDirection();
    void handleUpstreamDataChanged();

    // Repopulates the direction list, chart, and lag table from Project's
    // already-computed variogram -- used after a project is loaded via
    // MainWindow's "Open Project..." action. Does NOT recompute -- the
    // variogram was already (re)computed by Project::loadFromFile's replay.
    void refreshFromProject();

private:
    void updateChartAndTable();

    Project* project_;
    QDoubleSpinBox* lagSpacingSpin_;
    QSpinBox* numLagsSpin_;
    QDoubleSpinBox* directionSpin_;
    QDoubleSpinBox* toleranceSpin_;
    QDoubleSpinBox* dipSpin_;
    QLabel* dipLabel_;
    QListWidget* directionList_;
    QComboBox* measureCombo_;
    QPushButton* computeButton_;
    QLabel* statusLabel_;
    LineChartWidget* chart_;
    QTableView* lagTableView_;
};
