// VarioWinReborn/src/gui/GridTabWidget.hpp
#pragma once

#include <QWidget>

#include "vw/types/grid2d.hpp"

class Project;
class PixelMapWidget;
class QPushButton;
class QLabel;
class QDoubleSpinBox;
class QSpinBox;

class GridTabWidget : public QWidget {
    Q_OBJECT

public:
    explicit GridTabWidget(Project* project, QWidget* parent = nullptr);
    ~GridTabWidget();

public slots:
    // Testable, no dialog. Returns false on read failure.
    bool loadGrid(const QString& path);
    // Requires project_->hasModel(). Returns false otherwise.
    bool showModelSurface();
    bool exportLoadedGridToImage(const QString& path);
    bool exportModelGridToImage(const QString& path);
    // Requires project_->hasDataset(). Returns false otherwise.
    bool computeExperimentalSurface();
    bool exportExperimentalGridToImage(const QString& path);
    void handleDatasetChanged();
    void handleModelChanged();

private slots:
    void browseAndLoadGrid();
    void browseAndExportLoaded();
    void browseAndExportModel();
    void browseAndExportExperimental();

private:
    Project* project_;

    vw::Grid2D loadedGrid_;
    bool hasLoadedGrid_ = false;
    vw::Grid2D modelGrid_;
    bool hasModelGrid_ = false;
    vw::Grid2D experimentalGrid_;
    bool hasExperimentalGrid_ = false;

    PixelMapWidget* loadedGridView_;
    PixelMapWidget* modelGridView_;
    PixelMapWidget* experimentalGridView_;
    QPushButton* loadButton_;
    QPushButton* showModelButton_;
    QPushButton* exportLoadedButton_;
    QPushButton* exportModelButton_;
    QDoubleSpinBox* halfExtentSpin_;
    QSpinBox* gridSizeSpin_;
    QDoubleSpinBox* experimentalHalfExtentSpin_;
    QSpinBox* experimentalGridSizeSpin_;
    QPushButton* computeExperimentalButton_;
    QPushButton* exportExperimentalButton_;
    QLabel* statusLabel_;
};
