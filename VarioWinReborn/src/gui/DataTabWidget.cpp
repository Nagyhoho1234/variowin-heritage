// VarioWinReborn/src/gui/DataTabWidget.cpp
#include "DataTabWidget.hpp"
#include "LineChartWidget.hpp"
#include "Project.hpp"

#include <QAbstractTableModel>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QTableView>
#include <QVBoxLayout>
#include <numeric>

#include "vw/transform/data_transform.hpp"

namespace {

class DatasetTableModel : public QAbstractTableModel {
    Q_OBJECT

public:
    explicit DatasetTableModel(QObject* parent = nullptr) : QAbstractTableModel(parent) {}

    void setDataset(const vw::Dataset* dataset) {
        beginResetModel();
        dataset_ = dataset;
        endResetModel();
    }

    int rowCount(const QModelIndex& = {}) const override {
        return dataset_ ? static_cast<int>(dataset_->pointCount()) : 0;
    }

    int columnCount(const QModelIndex& = {}) const override { return 4; }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
            return {};
        }
        static const QStringList headers = {"X", "Y", "Value", "Weight"};
        return headers.value(section);
    }

    QVariant data(const QModelIndex& index, int role) const override {
        if (!dataset_ || role != Qt::DisplayRole) {
            return {};
        }
        const auto& p = dataset_->points()[static_cast<std::size_t>(index.row())];
        switch (index.column()) {
            case 0: return p.x;
            case 1: return p.y;
            case 2: return p.values.empty() ? QVariant() : QVariant(p.values[0]);
            case 3: return p.weight;
            default: return {};
        }
    }

private:
    const vw::Dataset* dataset_ = nullptr;
};

} // namespace

DataTabWidget::DataTabWidget(Project* project, QWidget* parent)
    : QWidget(parent), project_(project) {
    browseButton_ = new QPushButton("Browse...", this);
    loadVectorButton_ = new QPushButton("Load Vector File (SHP/GeoPackage/CSV)...", this);
    statusLabel_ = new QLabel("No file loaded.", this);

    xColumnCombo_ = new QComboBox(this);
    xColumnCombo_->setObjectName("xColumnCombo");
    yColumnCombo_ = new QComboBox(this);
    yColumnCombo_->setObjectName("yColumnCombo");
    valueColumnCombo_ = new QComboBox(this);
    valueColumnCombo_->setObjectName("valueColumnCombo");

    zColumnCombo_ = new QComboBox(this);
    zColumnCombo_->setObjectName("zColumnCombo");

    vectorValueFieldCombo_ = new QComboBox(this);
    vectorValueFieldCombo_->setObjectName("vectorValueFieldCombo");
    vectorLoadButton_ = new QPushButton("Load Selected Field", this);
    vectorLoadButton_->setObjectName("vectorLoadButton");
    vectorLoadButton_->setEnabled(false);

    confirmButton_ = new QPushButton("Load", this);
    confirmButton_->setEnabled(false);

    tableView_ = new QTableView(this);
    tableView_->setObjectName("dataTableView");
    tableView_->setModel(new DatasetTableModel(tableView_));

    declusterMethodCombo_ = new QComboBox(this);
    declusterMethodCombo_->setObjectName("declusterMethodCombo");
    declusterMethodCombo_->addItems({"Cell", "Polygonal"});

    numCellSizesSpin_ = new QSpinBox(this);
    numCellSizesSpin_->setObjectName("numCellSizesSpin");
    numCellSizesSpin_->setRange(1, 100);
    numCellSizesSpin_->setValue(10);

    minCellSizeSpin_ = new QDoubleSpinBox(this);
    minCellSizeSpin_->setObjectName("minCellSizeSpin");
    minCellSizeSpin_->setRange(0.01, 1e9);
    minCellSizeSpin_->setValue(1.0);

    maxCellSizeSpin_ = new QDoubleSpinBox(this);
    maxCellSizeSpin_->setObjectName("maxCellSizeSpin");
    maxCellSizeSpin_->setRange(0.01, 1e9);
    maxCellSizeSpin_->setValue(10.0);

    numOffsetsSpin_ = new QSpinBox(this);
    numOffsetsSpin_->setObjectName("numOffsetsSpin");
    numOffsetsSpin_->setRange(1, 20);
    numOffsetsSpin_->setValue(4);

    anisotropyYSpin_ = new QDoubleSpinBox(this);
    anisotropyYSpin_->setObjectName("anisotropyYSpin");
    anisotropyYSpin_->setRange(0.01, 100.0);
    anisotropyYSpin_->setValue(1.0);
    anisotropyYSpin_->setDecimals(4);

    anisotropyZSpin_ = new QDoubleSpinBox(this);
    anisotropyZSpin_->setObjectName("anisotropyZSpin");
    anisotropyZSpin_->setRange(0.01, 100.0);
    anisotropyZSpin_->setValue(1.0);
    anisotropyZSpin_->setDecimals(4);

    declusterButton_ = new QPushButton("Decluster", this);
    declusterStatsLabel_ = new QLabel(this);
    declusterStatsLabel_->setObjectName("declusterStatsLabel");

    declusterCurveChart_ = new LineChartWidget(this);
    declusterCurveChart_->setObjectName("declusterCurveChart");

    transformCombo_ = new QComboBox(this);
    transformCombo_->setObjectName("transformCombo");
    transformCombo_->addItems({"None", "Log", "Normal Score"});

    logShiftSpin_ = new QDoubleSpinBox(this);
    logShiftSpin_->setObjectName("logShiftSpin");
    logShiftSpin_->setRange(-1e9, 1e9);
    logShiftSpin_->setDecimals(6);
    logShiftSpin_->setValue(0.0);
    logShiftSpin_->setEnabled(false);
    logShiftSpin_->setToolTip(
        "Added to every value before taking the log (ln(value + shift)). Increase this if any "
        "value is zero or negative.");

    applyTransformButton_ = new QPushButton("Apply Transform", this);
    transformStatusLabel_ = new QLabel(this);
    transformStatusLabel_->setObjectName("transformStatusLabel");

    auto* columnForm = new QFormLayout;
    columnForm->addRow("X column:", xColumnCombo_);
    columnForm->addRow("Y column:", yColumnCombo_);
    columnForm->addRow("Value column:", valueColumnCombo_);
    columnForm->addRow("Z column (optional):", zColumnCombo_);

    auto* vectorFieldForm = new QFormLayout;
    vectorFieldForm->addRow("Value field:", vectorValueFieldCombo_);

    auto* declusterForm = new QFormLayout;
    declusterForm->addRow("Method:", declusterMethodCombo_);
    declusterForm->addRow("Number of cell sizes:", numCellSizesSpin_);
    declusterForm->addRow("Min cell size:", minCellSizeSpin_);
    declusterForm->addRow("Max cell size:", maxCellSizeSpin_);
    declusterForm->addRow("Origin offsets:", numOffsetsSpin_);
    declusterForm->addRow("Y anisotropy:", anisotropyYSpin_);
    anisotropyZLabel_ = new QLabel("Z anisotropy:", this);
    declusterForm->addRow(anisotropyZLabel_, anisotropyZSpin_);

    auto* declusterGroup = new QGroupBox("Cell Declustering", this);
    auto* declusterLayout = new QVBoxLayout(declusterGroup);
    declusterLayout->addLayout(declusterForm);
    declusterLayout->addWidget(declusterButton_);
    declusterLayout->addWidget(declusterStatsLabel_);
    declusterLayout->addWidget(declusterCurveChart_);

    auto* transformForm = new QFormLayout;
    transformForm->addRow("Transform:", transformCombo_);
    transformForm->addRow("Log shift:", logShiftSpin_);

    auto* transformGroup = new QGroupBox("Transform", this);
    auto* transformLayout = new QVBoxLayout(transformGroup);
    transformLayout->addLayout(transformForm);
    transformLayout->addWidget(applyTransformButton_);
    transformLayout->addWidget(transformStatusLabel_);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(browseButton_);
    layout->addWidget(loadVectorButton_);
    layout->addLayout(vectorFieldForm);
    layout->addWidget(vectorLoadButton_);
    layout->addWidget(statusLabel_);
    layout->addLayout(columnForm);
    layout->addWidget(confirmButton_);
    layout->addWidget(tableView_);
    layout->addWidget(declusterGroup);
    layout->addWidget(transformGroup);

    connect(browseButton_, &QPushButton::clicked, this, &DataTabWidget::browseForFile);
    connect(loadVectorButton_, &QPushButton::clicked, this,
            &DataTabWidget::browseAndLoadVectorFile);
    connect(confirmButton_, &QPushButton::clicked, this, &DataTabWidget::confirmLoad);
    connect(vectorLoadButton_, &QPushButton::clicked, this, &DataTabWidget::confirmVectorLoad);
    connect(declusterButton_, &QPushButton::clicked, this, &DataTabWidget::runDeclustering);
    connect(declusterMethodCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int index) {
                const bool isCell = (index == 0);
                numCellSizesSpin_->setEnabled(isCell);
                minCellSizeSpin_->setEnabled(isCell);
                maxCellSizeSpin_->setEnabled(isCell);
                numOffsetsSpin_->setEnabled(isCell);
            });
    connect(applyTransformButton_, &QPushButton::clicked, this, &DataTabWidget::runTransform);
    connect(transformCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int index) { logShiftSpin_->setEnabled(index == 1); });
    // Mirrors ModelTabWidget::refreshDimensionality() and
    // VariogramTabWidget::handleUpstreamDataChanged()'s existing
    // Project::datasetChanged connections. updateDimensionalityUI() is a
    // pure function of project_'s current state (its only side effect --
    // resetting declusterMethodCombo_ off "Polygonal" for a newly-3D
    // dataset -- is idempotent), so it is safe to also invoke it here even
    // on paths that already call it manually afterward (confirmLoad(),
    // loadVectorFieldAndRefresh(), refreshFromProject()): the manual call
    // just re-runs the same now-settled state a second time.
    connect(project_, &Project::datasetChanged, this, &DataTabWidget::updateDimensionalityUI);

    anisotropyZSpin_->setVisible(false);
    anisotropyZLabel_->setVisible(false);
}

void DataTabWidget::browseForFile() {
    const QString path = QFileDialog::getOpenFileName(this, "Open Data File");
    if (!path.isEmpty()) {
        openFile(path);
    }
}

void DataTabWidget::openFile(const QString& path) {
    QString error;
    const QStringList names = peekGeoEasVariableNames(path, &error);
    if (names.isEmpty()) {
        statusLabel_->setText("Failed to read file: " + error);
        confirmButton_->setEnabled(false);
        return;
    }

    pendingFilePath_ = path;
    xColumnCombo_->clear();
    yColumnCombo_->clear();
    valueColumnCombo_->clear();
    zColumnCombo_->clear();
    xColumnCombo_->addItems(names);
    yColumnCombo_->addItems(names);
    valueColumnCombo_->addItems(names);
    zColumnCombo_->addItem("(none)");
    zColumnCombo_->addItems(names);

    statusLabel_->setText("Ready to load: " + path);
    confirmButton_->setEnabled(true);
}

void DataTabWidget::confirmLoad() {
    const int zIndex = zColumnCombo_->currentIndex();
    const int zColumn = (zIndex <= 0) ? -1 : (zIndex - 1);

    QString error;
    const bool ok = project_->loadGeoEas(pendingFilePath_, xColumnCombo_->currentIndex(),
                                          yColumnCombo_->currentIndex(),
                                          valueColumnCombo_->currentIndex(), zColumn, &error);
    if (!ok) {
        statusLabel_->setText("Load failed: " + error);
        return;
    }

    statusLabel_->setText("Loaded " + QString::number(project_->dataset()->pointCount()) +
                           " points from " + pendingFilePath_);

    // Symmetric fix to the one browseAndLoadVectorFile() already applies in
    // the other direction: a GeoEAS load just replaced whatever dataset was
    // active, so the vector picker's state (if any) is now stale -- clear it
    // so a stray click on "Load Selected Field" can't silently reload an old
    // vector file and discard the GeoEAS dataset just loaded.
    vectorValueFieldCombo_->clear();
    pendingVectorFilePath_.clear();
    vectorLoadButton_->setEnabled(false);

    refreshTable();
    // Project::loadGeoEas resets dataTransform_ to None; pull the Transform
    // group box back in line so it doesn't keep showing a previous
    // dataset's transform selection.
    syncTransformControlsFromProject();
    // syncTransformControlsFromProject() deliberately doesn't touch
    // transformStatusLabel_ (see its declaration), so without this the
    // label would keep showing a stale "Transform applied." from before
    // this load, even though the combo and Project's dataTransform() now
    // both say "None".
    updateTransformStatusLabel();
    updateDimensionalityUI();
}

void DataTabWidget::browseAndLoadVectorFile() {
    const QString path = QFileDialog::getOpenFileName(this, "Load Vector File", {},
                                                        "Vector files (*.shp *.gpkg *.csv)");
    if (!path.isEmpty()) {
        openVectorFile(path);
    }
}

void DataTabWidget::openVectorFile(const QString& path) {
    QString error;
    const QStringList fields = peekVectorFieldNames(path, &error);

    vectorValueFieldCombo_->clear();
    if (fields.isEmpty()) {
        statusLabel_->setText("Failed to read file: " +
                               (error.isEmpty() ? QString("no numeric fields found.") : error));
        pendingVectorFilePath_.clear();
        vectorLoadButton_->setEnabled(false);
        return;
    }

    vectorValueFieldCombo_->addItems(fields);
    pendingVectorFilePath_ = path;

    if (fields.size() == 1) {
        // Only one numeric field available -- nothing to pick, load
        // immediately (matches the app's pre-picker zero-friction UX for
        // the common single-value-column case).
        vectorLoadButton_->setEnabled(false);
        loadVectorFieldAndRefresh(path, fields[0]);
        return;
    }

    // Multiple numeric fields: require an explicit user choice before
    // loading -- this is the whole point of the picker. Previously
    // Project::loadVectorFile silently picked the first field with no user
    // choice; that was a real bug an ideation review flagged.
    vectorLoadButton_->setEnabled(true);
    statusLabel_->setText("Multiple numeric fields found in " + path +
                           " -- choose the value field, then click \"Load Selected Field\".");
}

void DataTabWidget::confirmVectorLoad() {
    if (pendingVectorFilePath_.isEmpty()) {
        return;
    }
    loadVectorFieldAndRefresh(pendingVectorFilePath_, vectorValueFieldCombo_->currentText());
}

void DataTabWidget::loadVectorFieldAndRefresh(const QString& path, const QString& field) {
    QString error;
    const bool ok = project_->loadVectorFile(path, field, &error);
    if (!ok) {
        statusLabel_->setText("Load failed: " + error);
        return;
    }

    // The GeoEAS picker's state (combos, pending path, enabled Load button)
    // is now stale -- it still points at whatever GeoEAS file was last
    // browsed, if any. Clear it so a stray click on "Load" can't silently
    // reload that old GeoEAS file and discard the vector dataset that's now
    // actually loaded in the project.
    xColumnCombo_->clear();
    yColumnCombo_->clear();
    valueColumnCombo_->clear();
    zColumnCombo_->clear();
    pendingFilePath_.clear();
    confirmButton_->setEnabled(false);

    statusLabel_->setText("Loaded " + QString::number(project_->dataset()->pointCount()) +
                           " points from " + path + " (value column: \"" + field + "\")");
    refreshTable();
    // Project::loadVectorFile resets dataTransform_ to None; pull the
    // Transform group box back in line so it doesn't keep showing a
    // previous dataset's transform selection.
    syncTransformControlsFromProject();
    // syncTransformControlsFromProject() deliberately doesn't touch
    // transformStatusLabel_ (see its declaration), so without this the
    // label would keep showing a stale "Transform applied." from before
    // this load, even though the combo and Project's dataTransform() now
    // both say "None".
    updateTransformStatusLabel();
    updateDimensionalityUI();
}

void DataTabWidget::runDeclustering() {
    bool ok = false;
    if (declusterMethodCombo_->currentIndex() == 0) {
        vw::geometry::CellDeclusterParams params;
        params.numCellSizes = numCellSizesSpin_->value();
        params.minCellSize = minCellSizeSpin_->value();
        params.maxCellSize = maxCellSizeSpin_->value();
        params.numOffsets = numOffsetsSpin_->value();
        params.anisotropyY = anisotropyYSpin_->value();
        params.anisotropyZ = anisotropyZSpin_->value();
        ok = project_->declusterCell(params);
    } else {
        ok = project_->declusterPolygon();
    }

    if (!ok) {
        declusterStatsLabel_->setText(
            "Decluster failed: no data loaded, or a computation error occurred.");
        declusterCurveChart_->setSeries({});
        return;
    }

    const auto& points = project_->dataset()->points();
    double naiveSum = 0.0, weightedSum = 0.0, weightSum = 0.0;
    for (const auto& p : points) {
        naiveSum += p.values[0];
        weightedSum += p.weight * p.values[0];
        weightSum += p.weight;
    }
    const double naiveMean = points.empty() ? 0.0 : naiveSum / static_cast<double>(points.size());
    const double weightedMean = (weightSum > 0.0) ? (weightedSum / weightSum) : 0.0;

    declusterStatsLabel_->setText(
        QString("Naive mean: %1  Declustered mean: %2").arg(naiveMean).arg(weightedMean));

    if (const auto* result = project_->declusterResult()) {
        LineChartWidget::Series curveSeries;
        curveSeries.name = "Declustered mean vs. cell size";
        curveSeries.color = Qt::blue;
        for (const auto& [cellSize, mean] : result->curve) {
            curveSeries.points.push_back(QPointF(cellSize, mean));
        }
        declusterCurveChart_->setSeries({curveSeries});
    } else {
        // Polygonal declustering has no cell-size sweep -- declusterResult()
        // returns nullptr for it (Project::declusterPolygon() resets
        // declusterResult_), so the chart stays empty for that method.
        declusterCurveChart_->setSeries({});
    }

    refreshTable();
    // declusterCell/declusterPolygon silently reset dataTransform_ back to
    // None (and restore the untransformed values) whenever a transform was
    // previously applied, since a transform derived from stale weights is
    // no longer valid. Resync the combo/shift, and the status label with
    // it, so they don't keep claiming a transform that Project no longer
    // has applied.
    syncTransformControlsFromProject();
    updateTransformStatusLabel();
}

void DataTabWidget::runTransform() {
    if (!project_->hasDataset()) {
        transformStatusLabel_->setText("Transform failed: no data loaded.");
        return;
    }

    vw::transform::TransformKind kind = vw::transform::TransformKind::None;
    switch (transformCombo_->currentIndex()) {
        case 0: kind = vw::transform::TransformKind::None; break;
        case 1: kind = vw::transform::TransformKind::Log; break;
        case 2: kind = vw::transform::TransformKind::NormalScore; break;
        default: break;
    }

    QString error;
    const bool ok = project_->applyTransform(kind, logShiftSpin_->value(), &error);
    if (!ok) {
        transformStatusLabel_->setText("Transform failed: " + error);
        // Project::applyTransform leaves dataTransform_ unchanged on
        // failure, but transformCombo_/logShiftSpin_ already reflect the
        // user's rejected selection (e.g. "Log" with a bad shift) -- pull
        // them back in line with Project's actual (unchanged) state rather
        // than leaving the combo showing a selection that never took
        // effect.
        syncTransformControlsFromProject();
        return;
    }

    transformStatusLabel_->setText(kind == vw::transform::TransformKind::None
                                        ? "No transform applied (raw values)."
                                        : "Transform applied.");
    refreshTable();
}

void DataTabWidget::syncTransformControlsFromProject() {
    switch (project_->dataTransform()) {
        case vw::transform::TransformKind::None:
            transformCombo_->setCurrentIndex(0);
            logShiftSpin_->setValue(0.0);
            break;
        case vw::transform::TransformKind::Log:
            transformCombo_->setCurrentIndex(1);
            logShiftSpin_->setValue(project_->dataTransformLogShift());
            break;
        case vw::transform::TransformKind::NormalScore:
            transformCombo_->setCurrentIndex(2);
            logShiftSpin_->setValue(0.0);
            break;
    }
}

void DataTabWidget::updateTransformStatusLabel() {
    transformStatusLabel_->setText(project_->dataTransform() == vw::transform::TransformKind::None
                                        ? "No transform applied (raw values)."
                                        : "Transform applied.");
}

void DataTabWidget::refreshFromProject() {
    if (!project_->hasDataset()) {
        return;
    }

    if (project_->datasetSourceKind() == Project::DatasetSourceKind::GeoEas) {
        QString error;
        const QStringList names =
            peekGeoEasVariableNames(project_->datasetSourcePath(), &error);
        if (!names.isEmpty()) {
            xColumnCombo_->clear();
            yColumnCombo_->clear();
            valueColumnCombo_->clear();
            zColumnCombo_->clear();
            xColumnCombo_->addItems(names);
            yColumnCombo_->addItems(names);
            valueColumnCombo_->addItems(names);
            zColumnCombo_->addItem("(none)");
            zColumnCombo_->addItems(names);
            xColumnCombo_->setCurrentIndex(project_->geoEasXColumn());
            yColumnCombo_->setCurrentIndex(project_->geoEasYColumn());
            valueColumnCombo_->setCurrentIndex(project_->geoEasValueColumn());
            zColumnCombo_->setCurrentIndex(
                project_->geoEasZColumn() < 0 ? 0 : project_->geoEasZColumn() + 1);
        }
        pendingFilePath_ = project_->datasetSourcePath();
        confirmButton_->setEnabled(true);

        vectorValueFieldCombo_->clear();
        pendingVectorFilePath_.clear();
        vectorLoadButton_->setEnabled(false);
    } else if (project_->datasetSourceKind() == Project::DatasetSourceKind::Vector) {
        QString error;
        const QStringList fields =
            peekVectorFieldNames(project_->datasetSourcePath(), &error);
        vectorValueFieldCombo_->clear();
        if (!fields.isEmpty()) {
            vectorValueFieldCombo_->addItems(fields);
            const int idx = vectorValueFieldCombo_->findText(project_->vectorValueField());
            vectorValueFieldCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
        }
        pendingVectorFilePath_ = project_->datasetSourcePath();
        vectorLoadButton_->setEnabled(fields.size() > 1);

        xColumnCombo_->clear();
        yColumnCombo_->clear();
        valueColumnCombo_->clear();
        zColumnCombo_->clear();
        pendingFilePath_.clear();
        confirmButton_->setEnabled(false);
    } else {
        xColumnCombo_->clear();
        yColumnCombo_->clear();
        valueColumnCombo_->clear();
        zColumnCombo_->clear();
        pendingFilePath_.clear();
        confirmButton_->setEnabled(false);

        vectorValueFieldCombo_->clear();
        pendingVectorFilePath_.clear();
        vectorLoadButton_->setEnabled(false);
    }

    statusLabel_->setText("Loaded " + QString::number(project_->dataset()->pointCount()) +
                           " points from " + project_->datasetSourcePath() + " (opened project).");

    if (project_->declusterMethod() == Project::DeclusterMethod::Cell) {
        declusterMethodCombo_->setCurrentIndex(0);
        if (const auto* p = project_->lastCellDeclusterParams()) {
            numCellSizesSpin_->setValue(p->numCellSizes);
            minCellSizeSpin_->setValue(p->minCellSize);
            maxCellSizeSpin_->setValue(p->maxCellSize);
            numOffsetsSpin_->setValue(p->numOffsets);
            anisotropyYSpin_->setValue(p->anisotropyY);
            anisotropyZSpin_->setValue(p->anisotropyZ);
        }
    } else if (project_->declusterMethod() == Project::DeclusterMethod::Polygonal) {
        declusterMethodCombo_->setCurrentIndex(1);
    }

    syncTransformControlsFromProject();
    // syncTransformControlsFromProject() deliberately doesn't touch
    // transformStatusLabel_ (see its declaration), so without this the
    // label would keep showing a stale transform status from a previous
    // project/session (or its blank constructor-default text on a first
    // "Open Project..." with a transform already recorded), even though
    // the combo and Project's dataTransform() now reflect the opened
    // project's actual state.
    updateTransformStatusLabel();

    refreshTable();
    updateDimensionalityUI();
}

void DataTabWidget::refreshTable() {
    auto* model = qobject_cast<DatasetTableModel*>(tableView_->model());
    model->setDataset(project_->dataset());
}

void DataTabWidget::updateDimensionalityUI() {
    const bool is3D = project_->datasetIs3D();
    anisotropyZSpin_->setVisible(is3D);
    anisotropyZLabel_->setVisible(is3D);

    auto* comboModel = qobject_cast<QStandardItemModel*>(declusterMethodCombo_->model());
    QStandardItem* polygonalItem = comboModel->item(1); // "Polygonal"
    polygonalItem->setEnabled(!is3D);
    if (is3D && declusterMethodCombo_->currentIndex() == 1) {
        declusterMethodCombo_->setCurrentIndex(0); // -> "Cell"
        declusterStatsLabel_->setText("Polygonal declustering is 2D-only; switched to Cell.");
    }
}

#include "DataTabWidget.moc"
