// VarioWinReborn/src/gui/GridTabWidget.cpp
#include "GridTabWidget.hpp"
#include "PixelMapWidget.hpp"
#include "Project.hpp"

#include "vw/io/gdal/raster_io.hpp"
#include "vw/io/legacy/surfer_grd.hpp"
#include "vw/types/grid_rasterize.hpp"
#include "vw/variogram/variogram_surface.hpp"

#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace {

// Case-insensitive check for a ".tif"/".tiff" extension, used to branch
// grid export between GeoTIFF (real numeric Grid2D values) and rendered
// JPG/PNG images (PixelMapWidget's color-mapped picture).
bool isGeoTiffPath(const QString& path) {
    return path.endsWith(".tif", Qt::CaseInsensitive) ||
           path.endsWith(".tiff", Qt::CaseInsensitive);
}

} // namespace

GridTabWidget::GridTabWidget(Project* project, QWidget* parent)
    : QWidget(parent), project_(project) {
    loadButton_ = new QPushButton("Load .GRD...", this);
    exportLoadedButton_ = new QPushButton("Export Loaded (JPG/PNG)...", this);
    loadedGridView_ = new PixelMapWidget(this);
    loadedGridView_->setObjectName("loadedGridView");

    halfExtentSpin_ = new QDoubleSpinBox(this);
    halfExtentSpin_->setObjectName("halfExtentSpin");
    halfExtentSpin_->setRange(0.01, 1e9);
    halfExtentSpin_->setValue(100.0);

    gridSizeSpin_ = new QSpinBox(this);
    gridSizeSpin_->setObjectName("gridSizeSpin");
    gridSizeSpin_->setRange(2, 500);
    gridSizeSpin_->setValue(21);

    showModelButton_ = new QPushButton("Rasterize Current Model", this);
    exportModelButton_ = new QPushButton("Export Model (JPG/PNG)...", this);
    modelGridView_ = new PixelMapWidget(this);
    modelGridView_->setObjectName("modelGridView");

    statusLabel_ = new QLabel(this);

    auto* loadedGroup = new QGroupBox("Loaded Grid", this);
    auto* loadedLayout = new QVBoxLayout(loadedGroup);
    loadedLayout->addWidget(loadButton_);
    loadedLayout->addWidget(loadedGridView_);
    loadedLayout->addWidget(exportLoadedButton_);

    auto* modelForm = new QFormLayout;
    modelForm->addRow("Half-extent:", halfExtentSpin_);
    modelForm->addRow("Grid size:", gridSizeSpin_);

    auto* modelGroup = new QGroupBox("Modeled Surface", this);
    auto* modelLayout = new QVBoxLayout(modelGroup);
    modelLayout->addLayout(modelForm);
    modelLayout->addWidget(showModelButton_);
    modelLayout->addWidget(modelGridView_);
    modelLayout->addWidget(exportModelButton_);

    experimentalHalfExtentSpin_ = new QDoubleSpinBox(this);
    experimentalHalfExtentSpin_->setObjectName("experimentalHalfExtentSpin");
    experimentalHalfExtentSpin_->setRange(0.01, 1e9);
    experimentalHalfExtentSpin_->setValue(100.0);

    experimentalGridSizeSpin_ = new QSpinBox(this);
    experimentalGridSizeSpin_->setObjectName("experimentalGridSizeSpin");
    experimentalGridSizeSpin_->setRange(2, 200); // O(n^2) pairs -- keep modest by default
    experimentalGridSizeSpin_->setValue(21);

    computeExperimentalButton_ = new QPushButton("Compute Experimental Surface", this);
    exportExperimentalButton_ = new QPushButton("Export Experimental (JPG/PNG)...", this);
    experimentalGridView_ = new PixelMapWidget(this);
    experimentalGridView_->setObjectName("experimentalGridView");

    auto* experimentalForm = new QFormLayout;
    experimentalForm->addRow("Half-extent:", experimentalHalfExtentSpin_);
    experimentalForm->addRow("Grid size:", experimentalGridSizeSpin_);

    auto* experimentalGroup = new QGroupBox("Experimental Surface (computed)", this);
    auto* experimentalLayout = new QVBoxLayout(experimentalGroup);
    experimentalLayout->addLayout(experimentalForm);
    experimentalLayout->addWidget(computeExperimentalButton_);
    experimentalLayout->addWidget(experimentalGridView_);
    experimentalLayout->addWidget(exportExperimentalButton_);

    // PLACEHOLDER: a fourth panel, "Kriged Map" (a genuine data-driven interpolated grid --
    // currently missing from this app entirely, 2D or 3D), is designed in
    // docs/superpowers/specs/2026-07-24-kriged-grid-design.md but intentionally not implemented
    // here -- the user is building kriging from a different angle (a from-scratch GSLIB port to
    // C++ using polymorphism) in a separate effort. Do not add this panel from the design spec
    // without checking with the user first.

    auto* sideBySide = new QHBoxLayout;
    sideBySide->addWidget(loadedGroup);
    sideBySide->addWidget(modelGroup);
    sideBySide->addWidget(experimentalGroup);

    auto* layout = new QVBoxLayout(this);
    layout->addLayout(sideBySide);
    layout->addWidget(statusLabel_);

    connect(loadButton_, &QPushButton::clicked, this, &GridTabWidget::browseAndLoadGrid);
    connect(showModelButton_, &QPushButton::clicked, this, &GridTabWidget::showModelSurface);
    connect(exportLoadedButton_, &QPushButton::clicked, this,
            &GridTabWidget::browseAndExportLoaded);
    connect(exportModelButton_, &QPushButton::clicked, this,
            &GridTabWidget::browseAndExportModel);
    connect(computeExperimentalButton_, &QPushButton::clicked, this,
            &GridTabWidget::computeExperimentalSurface);
    connect(exportExperimentalButton_, &QPushButton::clicked, this,
            &GridTabWidget::browseAndExportExperimental);
    connect(project_, &Project::datasetChanged, this, &GridTabWidget::handleDatasetChanged);
    connect(project_, &Project::declusterChanged, this, &GridTabWidget::handleDatasetChanged);
    connect(project_, &Project::modelChanged, this, &GridTabWidget::handleModelChanged);
}

void GridTabWidget::handleDatasetChanged() {
    hasExperimentalGrid_ = false;
    experimentalGridView_->setGrid(nullptr);
    statusLabel_->setText("Data changed upstream -- recompute the experimental surface.");
}

void GridTabWidget::handleModelChanged() {
    hasModelGrid_ = false;
    modelGridView_->setGrid(nullptr);
    statusLabel_->setText("Model changed upstream -- re-rasterize the modeled surface.");
}

GridTabWidget::~GridTabWidget() {
    loadedGridView_->setGrid(nullptr);
    modelGridView_->setGrid(nullptr);
    experimentalGridView_->setGrid(nullptr);
}

bool GridTabWidget::loadGrid(const QString& path) {
    try {
        loadedGrid_ = vw::io::readSurferGrd(path.toStdString());
    } catch (const std::exception& e) {
        hasLoadedGrid_ = false;
        loadedGridView_->setGrid(nullptr);
        statusLabel_->setText("Failed to load grid: " + QString::fromStdString(e.what()));
        return false;
    }

    hasLoadedGrid_ = true;
    loadedGridView_->setGrid(&loadedGrid_);
    statusLabel_->setText("Loaded " + path);
    return true;
}

bool GridTabWidget::showModelSurface() {
    if (!project_->hasModel()) {
        statusLabel_->setText("No model to rasterize: build one in the Model tab first.");
        return false;
    }

    try {
        modelGrid_ = vw::rasterizeModelToGrid(*project_->model(), halfExtentSpin_->value(),
                                               gridSizeSpin_->value());
    } catch (const std::exception& e) {
        statusLabel_->setText("Failed to rasterize: " + QString::fromStdString(e.what()));
        return false;
    }
    hasModelGrid_ = true;
    modelGridView_->setGrid(&modelGrid_);
    statusLabel_->setText("Rasterized current model.");
    return true;
}

bool GridTabWidget::exportLoadedGridToImage(const QString& path) {
    if (!hasLoadedGrid_) {
        statusLabel_->setText("No loaded grid to export.");
        return false;
    }
    bool ok = false;
    if (isGeoTiffPath(path)) {
        try {
            vw::io::gdal::writeGeoTiff(path.toStdString(), loadedGrid_);
            ok = true;
        } catch (const std::exception& e) {
            statusLabel_->setText("Failed to export to " + path + ": " +
                                   QString::fromStdString(e.what()));
            return false;
        }
    } else {
        ok = loadedGridView_->renderToImage().save(path);
    }
    statusLabel_->setText(ok ? ("Exported to " + path) : ("Failed to export to " + path));
    return ok;
}

bool GridTabWidget::exportModelGridToImage(const QString& path) {
    if (!hasModelGrid_) {
        statusLabel_->setText("No model surface to export: rasterize a model first.");
        return false;
    }
    bool ok = false;
    if (isGeoTiffPath(path)) {
        try {
            vw::io::gdal::writeGeoTiff(path.toStdString(), modelGrid_);
            ok = true;
        } catch (const std::exception& e) {
            statusLabel_->setText("Failed to export to " + path + ": " +
                                   QString::fromStdString(e.what()));
            return false;
        }
    } else {
        ok = modelGridView_->renderToImage().save(path);
    }
    statusLabel_->setText(ok ? ("Exported to " + path) : ("Failed to export to " + path));
    return ok;
}

void GridTabWidget::browseAndLoadGrid() {
    const QString path = QFileDialog::getOpenFileName(this, "Load Surfer .GRD File");
    if (!path.isEmpty()) {
        loadGrid(path);
    }
}

void GridTabWidget::browseAndExportLoaded() {
    const QString path = QFileDialog::getSaveFileName(this, "Export Loaded Grid", {},
                                                        "Images (*.png *.jpg *.tif)");
    if (!path.isEmpty()) {
        exportLoadedGridToImage(path);
    }
}

void GridTabWidget::browseAndExportModel() {
    const QString path = QFileDialog::getSaveFileName(this, "Export Model Surface", {},
                                                        "Images (*.png *.jpg *.tif)");
    if (!path.isEmpty()) {
        exportModelGridToImage(path);
    }
}

bool GridTabWidget::computeExperimentalSurface() {
    if (!project_->hasDataset()) {
        statusLabel_->setText("No data to compute a surface from: load data in the Data tab first.");
        return false;
    }

    vw::variogram::SurfaceComputeParams params;
    params.halfExtent = experimentalHalfExtentSpin_->value();
    params.gridSize = experimentalGridSizeSpin_->value();

    try {
        experimentalGrid_ = vw::variogram::computeVariogramSurface(*project_->dataset(), 0, params);
    } catch (const std::exception& e) {
        statusLabel_->setText("Failed to compute surface: " + QString::fromStdString(e.what()));
        return false;
    }

    hasExperimentalGrid_ = true;
    experimentalGridView_->setGrid(&experimentalGrid_);
    statusLabel_->setText("Computed experimental surface.");
    return true;
}

bool GridTabWidget::exportExperimentalGridToImage(const QString& path) {
    if (!hasExperimentalGrid_) {
        statusLabel_->setText("No experimental surface to export: compute one first.");
        return false;
    }
    bool ok = false;
    if (isGeoTiffPath(path)) {
        try {
            vw::io::gdal::writeGeoTiff(path.toStdString(), experimentalGrid_);
            ok = true;
        } catch (const std::exception& e) {
            statusLabel_->setText("Failed to export to " + path + ": " +
                                   QString::fromStdString(e.what()));
            return false;
        }
    } else {
        ok = experimentalGridView_->renderToImage().save(path);
    }
    statusLabel_->setText(ok ? ("Exported to " + path) : ("Failed to export to " + path));
    return ok;
}

void GridTabWidget::browseAndExportExperimental() {
    const QString path = QFileDialog::getSaveFileName(this, "Export Experimental Surface", {},
                                                        "Images (*.png *.jpg *.tif)");
    if (!path.isEmpty()) {
        exportExperimentalGridToImage(path);
    }
}
