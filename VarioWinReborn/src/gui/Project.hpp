// VarioWinReborn/src/gui/Project.hpp
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <optional>

#include "vw/geometry/cell_declustering.hpp"
#include "vw/types/dataset.hpp"
#include "vw/types/experimental_variogram.hpp"
#include "vw/types/variogram_model.hpp"
#include "vw/variogram/experimental_variogram.hpp"

class Project : public QObject {
    Q_OBJECT

public:
    explicit Project(QObject* parent = nullptr);

    // xColumn/yColumn/valueColumn are 0-based indices into the loaded file's
    // variable list. Returns false (and fills errorMessage if non-null) on
    // failure; on success, replaces any existing dataset and clears any
    // decluster/variogram results computed from the previous one.
    bool loadGeoEas(const QString& path, int xColumn, int yColumn, int valueColumn,
                     QString* errorMessage = nullptr);

    // Loads points from a GDAL/OGR-supported vector file (SHP, GeoPackage,
    // or CSV with auto-detected X/Y columns). The value column is the first
    // non-geometry attribute field found (no manual field picker in this
    // version). Returns false (and fills errorMessage if non-null) on
    // failure; on success, behaves exactly like loadGeoEas -- replaces the
    // dataset, resets declusterResult_/variogram_ (NOT model_ -- loadGeoEas
    // doesn't touch it either; a user may want to keep the same model shape
    // across a data reload, per Project.cpp's existing documented rationale).
    bool loadVectorFile(const QString& path, QString* errorMessage = nullptr);

    bool hasDataset() const { return dataset_.has_value(); }
    const vw::Dataset* dataset() const { return dataset_ ? &*dataset_ : nullptr; }

    // Returns false without effect if hasDataset() is false. On success,
    // applies the resulting weights back onto the dataset (per the spec's
    // data-flow: declustering weights become part of the Dataset) and clears
    // any variogram computed from the previous weighting.
    bool declusterCell(const vw::geometry::CellDeclusterParams& params);

    // Polygonal (Voronoi) declustering. Returns false without effect if
    // hasDataset() is false, or if vw::geometry::declusterPolygon throws
    // (e.g. degenerate/duplicate coordinates) -- the exception is caught and
    // converted to a false return, matching loadGeoEas's error-handling style.
    bool declusterPolygon();

    bool hasDeclusterResult() const { return declusterResult_.has_value(); }
    const vw::geometry::CellDeclusterResult* declusterResult() const {
        return declusterResult_ ? &*declusterResult_ : nullptr;
    }

    // Returns false without effect if hasDataset() is false.
    bool computeVariogram(const vw::variogram::ComputeParams& params);

    bool hasVariogram() const { return variogram_.has_value(); }
    const vw::ExperimentalVariogram* variogram() const {
        return variogram_ ? &*variogram_ : nullptr;
    }

    void setModel(const vw::VariogramModel& model);

    bool hasModel() const { return model_.has_value(); }
    const vw::VariogramModel* model() const { return model_ ? &*model_ : nullptr; }

signals:
    void datasetChanged();
    void declusterChanged();
    void variogramChanged();
    void modelChanged();

private:
    std::optional<vw::Dataset> dataset_;
    std::optional<vw::geometry::CellDeclusterResult> declusterResult_;
    std::optional<vw::ExperimentalVariogram> variogram_;
    std::optional<vw::VariogramModel> model_;
};

// Reads just the title/variable-name header of a GeoEAS file, without loading
// data rows — used to populate column pickers before a full load. Returns an
// empty list (and fills errorMessage if non-null) on failure.
QStringList peekGeoEasVariableNames(const QString& path, QString* errorMessage = nullptr);
