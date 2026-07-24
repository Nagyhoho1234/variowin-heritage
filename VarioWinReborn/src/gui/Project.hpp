// VarioWinReborn/src/gui/Project.hpp
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <optional>

#include "vw/geometry/cell_declustering.hpp"
#include "vw/transform/data_transform.hpp"
#include "vw/types/dataset.hpp"
#include "vw/types/experimental_variogram.hpp"
#include "vw/types/variogram_model.hpp"
#include "vw/variogram/experimental_variogram.hpp"

class Project : public QObject {
    Q_OBJECT

public:
    explicit Project(QObject* parent = nullptr);

    // Which loader most recently populated the dataset, and enough of the
    // load recipe to replay it -- used by saveToFile()/loadFromFile() to
    // reconstruct a session without persisting the dataset itself.
    enum class DatasetSourceKind { None, GeoEas, Vector };

    // Which declustering method (if any) was most recently applied
    // successfully. Cell declustering's input parameters are recorded too
    // (CellDeclusterResult only keeps the *output* weights/curve, not the
    // parameters that produced them); polygonal declustering has no tunable
    // parameters to record.
    enum class DeclusterMethod { None, Cell, Polygonal };

    // xColumn/yColumn/valueColumn/zColumn are 0-based indices into the
    // loaded file's variable list. zColumn defaults to -1, meaning "no Z
    // column selected" -- the dataset loads as 2D exactly as it did before
    // this parameter existed (default-unchanged behavior). Passing a
    // zColumn >= 0 loads a 3D dataset (Dataset::is3D() becomes true).
    // Returns false (and fills errorMessage if non-null) on failure; on
    // success, replaces any existing dataset and clears any
    // decluster/variogram results computed from the previous one.
    bool loadGeoEas(const QString& path, int xColumn, int yColumn, int valueColumn,
                     int zColumn = -1, QString* errorMessage = nullptr);

    // Loads points from a GDAL/OGR-supported vector file (SHP, GeoPackage,
    // or CSV with auto-detected X/Y columns). `valueField` selects which
    // numeric attribute field becomes the dataset's value column; pass an
    // empty QString to auto-select when the file has exactly one numeric
    // field (matching this method's original single-numeric-field behavior
    // -- existing callers that never specify a field keep working
    // unchanged). If the file has MORE than one numeric field and
    // `valueField` is empty, this returns false with an errorMessage asking
    // the caller to specify one explicitly -- it no longer silently picks
    // the first field found (see
    // docs/superpowers/specs/2026-07-23-variowin-reborn-gdal-field-picker-design.md
    // for why: this was a real, verified bug). Use peekVectorFieldNames()
    // below to discover the available fields before calling this. Returns
    // false (and fills errorMessage if non-null) on any other failure
    // (unreadable file, no numeric fields at all, an unrecognized
    // valueField); on success, behaves exactly like loadGeoEas -- replaces
    // the dataset, resets declusterResult_/variogram_ (NOT model_ --
    // loadGeoEas doesn't touch it either; a user may want to keep the same
    // model shape across a data reload, per Project.cpp's existing
    // documented rationale).
    bool loadVectorFile(const QString& path, const QString& valueField = QString(),
                         QString* errorMessage = nullptr);

    bool hasDataset() const { return dataset_.has_value(); }
    const vw::Dataset* dataset() const { return dataset_ ? &*dataset_ : nullptr; }

    // Convenience: true only when a dataset is loaded AND it is 3D. Equivalent to
    // hasDataset() && dataset()->is3D(), but avoids repeating that null-check pattern
    // at every 3D-aware GUI call site.
    bool datasetIs3D() const { return hasDataset() && dataset()->is3D(); }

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

    // Applies (or clears, via vw::transform::TransformKind::None) a value
    // transform to the dataset's active value column, in place. See
    // vw::transform::applyLogTransform/applyNormalScoreTransform for the
    // exact algorithms. Returns false without effect if hasDataset() is
    // false, or if the underlying transform throws std::invalid_argument:
    // for Log, any value + logShift <= 0 for any point; for NormalScore, any
    // point's CURRENT weight (1.0 if no declustering has run yet, else the
    // declustered weight, per the design doc's declustering-interaction
    // rationale) is <= 0 -- e.g. a degenerate zero-area Voronoi cell from
    // polygonal declustering. Either way errorMessage is filled with the
    // offending point/value and nothing is mutated on failure (computed into
    // a local buffer first, guarded by try/catch around the throwing call).
    // On success,
    // resets any computed variogram (the values it was computed from just
    // changed) and emits the EXISTING datasetChanged()/variogramChanged()
    // signals -- no new signal is introduced.
    bool applyTransform(vw::transform::TransformKind kind, double logShift = 0.0,
                         QString* errorMessage = nullptr);

    vw::transform::TransformKind dataTransform() const { return dataTransform_; }
    // Only meaningful when dataTransform() == Log.
    double dataTransformLogShift() const { return dataTransformLogShift_; }

    // Only meaningful when dataTransform() == NormalScore; empty otherwise.
    // Sorted, de-duplicated forward mapping, kept for a possible future
    // back-transform -- nothing in this codebase consumes it yet (see design
    // doc's "Forward-only, no back-transform bookkeeping needed today").
    const std::vector<vw::transform::NormalScoreLookupEntry>& normalScoreLookupTable() const {
        return normalScoreLookupTable_;
    }

    DatasetSourceKind datasetSourceKind() const { return datasetSourceKind_; }
    QString datasetSourcePath() const { return datasetSourcePath_; }
    // Only meaningful when datasetSourceKind() == GeoEas.
    int geoEasXColumn() const { return geoEasXColumn_; }
    int geoEasYColumn() const { return geoEasYColumn_; }
    int geoEasValueColumn() const { return geoEasValueColumn_; }
    // -1 means no Z column was selected (2D load); only meaningful when
    // datasetSourceKind() == GeoEas.
    int geoEasZColumn() const { return geoEasZColumn_; }

    // Only meaningful when datasetSourceKind() == Vector: the numeric
    // attribute field name used as the value column, either auto-selected
    // (single-numeric-field file) or explicitly chosen via loadVectorFile's
    // valueField parameter.
    QString vectorValueField() const { return vectorValueField_; }

    DeclusterMethod declusterMethod() const { return declusterMethod_; }
    // Returns nullptr unless declusterMethod() == Cell.
    const vw::geometry::CellDeclusterParams* lastCellDeclusterParams() const {
        return lastCellDeclusterParams_ ? &*lastCellDeclusterParams_ : nullptr;
    }

    // Returns nullptr if no variogram has been computed yet.
    const vw::variogram::ComputeParams* lastComputeParams() const {
        return lastComputeParams_ ? &*lastComputeParams_ : nullptr;
    }

    // Writes the current session (dataset source recipe, decluster method +
    // params, variogram compute params, fitted model) to `path` as JSON.
    // Does NOT write the dataset, decluster result, or computed variogram
    // themselves -- those are recomputed on load by replaying this recipe.
    // Returns false (and fills errorMessage if non-null) if the file can't
    // be opened for writing.
    bool saveToFile(const QString& path, QString* errorMessage = nullptr) const;

    // Reads a project file written by saveToFile() and replays it: reloads
    // the dataset from its recorded source path, then re-applies
    // declustering/variogram-compute/model exactly as saveToFile() recorded
    // them, using this class's own existing public methods (no separate
    // compute path). Returns false (and fills errorMessage if non-null, with
    // a specific, actionable reason) on malformed JSON, a missing project
    // file, or -- most commonly -- the original data file having moved or
    // been deleted. The dataset-reload check runs before any state-changing
    // call, so a missing/invalid source data file leaves this Project
    // untouched. However, the decluster-replay and variogram-replay steps
    // run through this class's normal mutating methods (declusterCell/
    // declusterPolygon/computeVariogram), so a later stage failing (e.g. a
    // hand-edited/corrupted file with a degenerate lagSpacing/numLags) can
    // leave the dataset/decluster state already updated even though
    // loadFromFile() as a whole returns false -- callers should always
    // refresh their view of this Project after a loadFromFile() call,
    // success or failure. Any exception thrown by a replayed step (e.g.
    // vw::variogram::computeExperimentalVariogram allocating a
    // pathological-size buffer for a corrupt numLags) is caught here and
    // converted into a false return with errorMessage set -- it never
    // propagates out of this call.
    bool loadFromFile(const QString& path, QString* errorMessage = nullptr);

    // Test-only access to internal state that has no legitimate public
    // mutator: TestProject uses this to engineer a degenerate (<= 0) point
    // weight directly, exercising Project::applyTransform's NormalScore
    // exception-safety guard without depending on coaxing an exact-zero-area
    // Voronoi cell out of declusterPolygon's floating-point geometry (found,
    // by direct experiment, to be numerically unreliable to hit exactly --
    // see the regression test for details).
    friend class TestProject;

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

    DatasetSourceKind datasetSourceKind_ = DatasetSourceKind::None;
    QString datasetSourcePath_;
    int geoEasXColumn_ = 0;
    int geoEasYColumn_ = 0;
    int geoEasValueColumn_ = 0;
    int geoEasZColumn_ = -1;
    QString vectorValueField_;

    DeclusterMethod declusterMethod_ = DeclusterMethod::None;
    std::optional<vw::geometry::CellDeclusterParams> lastCellDeclusterParams_;

    std::optional<vw::variogram::ComputeParams> lastComputeParams_;

    std::vector<double> originalValues_; // raw, as-loaded value column, parallel to dataset_->points()
    vw::transform::TransformKind dataTransform_ = vw::transform::TransformKind::None;
    double dataTransformLogShift_ = 0.0;
    std::vector<vw::transform::NormalScoreLookupEntry> normalScoreLookupTable_;
};

// Reads just the title/variable-name header of a GeoEAS file, without loading
// data rows — used to populate column pickers before a full load. Returns an
// empty list (and fills errorMessage if non-null) on failure.
QStringList peekGeoEasVariableNames(const QString& path, QString* errorMessage = nullptr);

// Reads just the numeric attribute field names of a GDAL/OGR-supported
// vector file, without building a full Dataset -- used to populate the
// value-field picker before a full load, mirroring
// peekGeoEasVariableNames()'s role for GeoEAS files. Returns an empty list
// (and fills errorMessage if non-null) on failure or if the file has no
// numeric fields.
QStringList peekVectorFieldNames(const QString& path, QString* errorMessage = nullptr);
