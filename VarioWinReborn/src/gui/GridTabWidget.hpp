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

private slots:
    void browseAndLoadGrid();
    void browseAndExportLoaded();
    void browseAndExportModel();

private:
    Project* project_;

    vw::Grid2D loadedGrid_;
    bool hasLoadedGrid_ = false;
    vw::Grid2D modelGrid_;
    bool hasModelGrid_ = false;

    PixelMapWidget* loadedGridView_;
    PixelMapWidget* modelGridView_;
    QPushButton* loadButton_;
    QPushButton* showModelButton_;
    QPushButton* exportLoadedButton_;
    QPushButton* exportModelButton_;
    QDoubleSpinBox* halfExtentSpin_;
    QSpinBox* gridSizeSpin_;
    QLabel* statusLabel_;
};
