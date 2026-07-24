// VarioWinReborn/src/gui/VariogramTabWidget.cpp
#include "VariogramTabWidget.hpp"
#include "LineChartWidget.hpp"
#include "Project.hpp"

#include <QAbstractTableModel>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QTableView>
#include <QVBoxLayout>
#include <QVariant>

namespace {

// The set of measures selectable in measureCombo_. The enum is the single
// source of truth for both the combo's item order (kMeasureItems below) and
// the mapping from a selected index to a VariogramLagBin field
// (measureValue()) — adding/reordering a measure here keeps both in sync
// instead of relying on a comment.
enum class Measure {
    Variogram = 0,
    StdVariogram,
    Correlogram,
    Covariance,
    Madogram,
};

struct MeasureItem {
    Measure measure;
    const char* label;
};

// Defines both the combo's item order and the enum-to-label mapping in one
// place; iterated to populate the combo box.
constexpr MeasureItem kMeasureItems[] = {
    {Measure::Variogram, "Variogram"},
    {Measure::StdVariogram, "Std. Variogram"},
    {Measure::Correlogram, "Correlogram"},
    {Measure::Covariance, "Covariance"},
    {Measure::Madogram, "Madogram"},
};

double measureValue(const vw::VariogramLagBin& lag, int measureIndex) {
    switch (static_cast<Measure>(measureIndex)) {
        case Measure::StdVariogram: return lag.stdVariogramValue;
        case Measure::Correlogram: return lag.correlogramValue;
        case Measure::Covariance: return lag.covarianceValue;
        case Measure::Madogram: return lag.madogramValue;
        case Measure::Variogram:
        default: return lag.variogramValue;
    }
}

class LagTableModel : public QAbstractTableModel {
    Q_OBJECT

public:
    explicit LagTableModel(QObject* parent = nullptr) : QAbstractTableModel(parent) {}

    void setLags(const std::vector<vw::VariogramLagBin>& lags) {
        beginResetModel();
        lags_ = lags;
        endResetModel();
    }

    void setMeasure(int measureIndex, const QString& measureName) {
        measureIndex_ = measureIndex;
        measureName_ = measureName;
    }

    int rowCount(const QModelIndex& = {}) const override {
        return static_cast<int>(lags_.size());
    }

    int columnCount(const QModelIndex& = {}) const override { return 3; }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
            return {};
        }
        const QStringList headers = {"Pairs", "Mean |h|", measureName_};
        return headers.value(section);
    }

    QVariant data(const QModelIndex& index, int role) const override {
        if (role != Qt::DisplayRole) {
            return {};
        }
        const auto& lag = lags_[static_cast<std::size_t>(index.row())];
        switch (index.column()) {
            case 0: return static_cast<qulonglong>(lag.pairCount);
            case 1: return lag.meanDistance;
            case 2: return measureValue(lag, measureIndex_);
            default: return {};
        }
    }

private:
    std::vector<vw::VariogramLagBin> lags_;
    int measureIndex_ = 0;
    QString measureName_ = "Variogram";
};

} // namespace

VariogramTabWidget::VariogramTabWidget(Project* project, QWidget* parent)
    : QWidget(parent), project_(project) {
    lagSpacingSpin_ = new QDoubleSpinBox(this);
    lagSpacingSpin_->setObjectName("lagSpacingSpin");
    lagSpacingSpin_->setRange(0.01, 1e9);
    lagSpacingSpin_->setValue(100.0);

    numLagsSpin_ = new QSpinBox(this);
    numLagsSpin_->setObjectName("numLagsSpin");
    numLagsSpin_->setRange(1, 100);
    numLagsSpin_->setValue(10);

    directionSpin_ = new QDoubleSpinBox(this);
    directionSpin_->setObjectName("directionSpin");
    directionSpin_->setRange(0.0, 360.0);
    directionSpin_->setValue(0.0);

    toleranceSpin_ = new QDoubleSpinBox(this);
    toleranceSpin_->setObjectName("toleranceSpin");
    toleranceSpin_->setRange(0.1, 90.0);
    toleranceSpin_->setValue(22.5);

    dipSpin_ = new QDoubleSpinBox(this);
    dipSpin_->setObjectName("dipSpin");
    dipSpin_->setRange(-90.0, 90.0);
    dipSpin_->setValue(0.0);

    directionList_ = new QListWidget(this);
    directionList_->setObjectName("directionList");

    auto* addDirButton = new QPushButton("Add Direction", this);
    auto* removeDirButton = new QPushButton("Remove Selected", this);

    measureCombo_ = new QComboBox(this);
    measureCombo_->setObjectName("measureCombo");
    for (const auto& item : kMeasureItems) {
        measureCombo_->addItem(item.label);
    }

    computeButton_ = new QPushButton("Compute", this);
    statusLabel_ = new QLabel(this);
    statusLabel_->setObjectName("statusLabel");

    chart_ = new LineChartWidget(this);
    chart_->setObjectName("variogramChart");

    lagTableView_ = new QTableView(this);
    lagTableView_->setObjectName("lagTableView");
    lagTableView_->setModel(new LagTableModel(lagTableView_));

    auto* form = new QFormLayout;
    form->addRow("Lag spacing:", lagSpacingSpin_);
    form->addRow("Number of lags:", numLagsSpin_);
    form->addRow("Direction (deg, 0=East, CCW+):", directionSpin_);
    form->addRow("Angular tolerance (deg):", toleranceSpin_);
    dipLabel_ = new QLabel("Dip (deg, +up):", this);
    dipLabel_->setObjectName("dipLabel");
    form->addRow(dipLabel_, dipSpin_);

    auto* dirButtonsLayout = new QHBoxLayout;
    dirButtonsLayout->addWidget(addDirButton);
    dirButtonsLayout->addWidget(removeDirButton);
    form->addRow(dirButtonsLayout);
    form->addRow("Directions:", directionList_);
    form->addRow("Measure:", measureCombo_);

    auto* layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(computeButton_);
    layout->addWidget(statusLabel_);
    layout->addWidget(chart_);
    layout->addWidget(lagTableView_);

    connect(computeButton_, &QPushButton::clicked, this, &VariogramTabWidget::compute);
    connect(addDirButton, &QPushButton::clicked, this, &VariogramTabWidget::addDirection);
    connect(removeDirButton, &QPushButton::clicked, this,
            &VariogramTabWidget::removeSelectedDirection);
    connect(project_, &Project::datasetChanged, this,
            &VariogramTabWidget::handleUpstreamDataChanged);
    connect(project_, &Project::declusterChanged, this,
            &VariogramTabWidget::handleUpstreamDataChanged);

    updateDipVisibility();
}

void VariogramTabWidget::addDirection() {
    const double dir = directionSpin_->value();
    const double tol = toleranceSpin_->value();
    QVariant dipVariant;
    // isVisibleTo(this), not isVisible(): dipSpin_'s on-screen visibility also
    // depends on whether this widget itself is currently shown/on the active
    // tab, which is irrelevant to the question "is dip applicable to the
    // current dataset" that dipSpin_'s own setVisible() calls (in the
    // constructor and handleUpstreamDataChanged()) already answer.
    if (dipSpin_->isVisibleTo(this)) {
        dipVariant = dipSpin_->value();
    }

    QString text = QString("Direction %1 (\xC2\xB1%2\xC2\xB0)").arg(dir).arg(tol);
    if (dipVariant.isValid()) {
        text += QString(", dip=%1\xC2\xB0").arg(dipVariant.toDouble());
    }
    auto* item = new QListWidgetItem(text);
    QVariantList data;
    data << dir << tol << dipVariant;
    item->setData(Qt::UserRole, data);
    directionList_->addItem(item);
}

void VariogramTabWidget::removeSelectedDirection() {
    delete directionList_->takeItem(directionList_->currentRow());
}

void VariogramTabWidget::handleUpstreamDataChanged() {
    chart_->setSeries({});
    auto* model = qobject_cast<LagTableModel*>(lagTableView_->model());
    model->setLags({});
    statusLabel_->setText("Data changed upstream -- click Compute to refresh the variogram.");

    updateDipVisibility();
}

void VariogramTabWidget::updateDipVisibility() {
    const bool is3D = project_->datasetIs3D();
    dipSpin_->setVisible(is3D);
    dipLabel_->setVisible(is3D);
}

void VariogramTabWidget::compute() {
    vw::variogram::ComputeParams params;
    params.lagSpacing = lagSpacingSpin_->value();
    params.numLags = numLagsSpin_->value();

    if (directionList_->count() > 0) {
        for (int i = 0; i < directionList_->count(); ++i) {
            const QListWidgetItem* item = directionList_->item(i);
            const QVariantList data = item->data(Qt::UserRole).toList();
            const double dir = data.value(0).toDouble();
            const double tol = data.value(1).toDouble();
            vw::variogram::DirectionalParams dp{dir, tol};
            const QVariant dipVariant = data.value(2);
            if (dipVariant.isValid()) {
                dp.dipDeg = dipVariant.toDouble();
            }
            params.directions.push_back(dp);
        }
    } else {
        // Fallback: no directions have been added to the list yet, so treat the
        // pending direction/tolerance/dip spin boxes as a single implicit direction.
        // This preserves the pre-multi-direction single-direction behavior.
        vw::variogram::DirectionalParams dp{directionSpin_->value(), toleranceSpin_->value()};
        if (dipSpin_->isVisibleTo(this)) {
            dp.dipDeg = dipSpin_->value();
        }
        params.directions = {dp};
    }

    auto* model = qobject_cast<LagTableModel*>(lagTableView_->model());

    if (project_->hasDataset()) {
        const bool datasetIs3D = project_->dataset()->is3D();
        for (std::size_t i = 0; i < params.directions.size(); ++i) {
            const bool dirHasDip = params.directions[i].dipDeg.has_value();
            if (dirHasDip != datasetIs3D) {
                statusLabel_->setText(
                    QString("Compute failed: direction %1 %2, but the loaded dataset is %3 -- "
                            "every direction must match the dataset's dimensionality.")
                        .arg(i + 1)
                        .arg(dirHasDip ? "has a dip set" : "has no dip set")
                        .arg(datasetIs3D ? "3D" : "2D"));
                chart_->setSeries({});
                model->setLags({});
                return;
            }
        }
    }

    if (!project_->computeVariogram(params)) {
        statusLabel_->setText("Compute failed: no data loaded.");
        chart_->setSeries({});
        model->setLags({});
        return;
    }

    updateChartAndTable();

    const auto& directions = project_->variogram()->directions();
    int tableDirIndex = directionList_->currentRow();
    if (tableDirIndex < 0 || tableDirIndex >= static_cast<int>(directions.size())) {
        tableDirIndex = 0;
    }
    statusLabel_->setText(QString("Computed %1 direction(s), %2 lags.")
                               .arg(directions.size())
                               .arg(directions[static_cast<std::size_t>(tableDirIndex)].lags.size()));
}

void VariogramTabWidget::updateChartAndTable() {
    const int measureIndex = measureCombo_->currentIndex();
    const auto& directions = project_->variogram()->directions();

    static const QVector<QColor> palette = {Qt::blue,      Qt::red,  Qt::darkGreen,
                                              Qt::magenta,  Qt::darkYellow, Qt::cyan};

    QVector<LineChartWidget::Series> series;
    for (std::size_t i = 0; i < directions.size(); ++i) {
        const auto& direction = directions[i];
        LineChartWidget::Series s;
        s.name = QString("Direction %1").arg(direction.directionDeg);
        s.color = palette[static_cast<int>(i) % palette.size()];
        for (const auto& lag : direction.lags) {
            if (lag.pairCount == 0) {
                continue;
            }
            s.points.push_back(QPointF(lag.meanDistance, measureValue(lag, measureIndex)));
        }
        series.push_back(s);
    }
    chart_->setSeries(series);

    int tableDirIndex = directionList_->currentRow();
    if (tableDirIndex < 0 || tableDirIndex >= static_cast<int>(directions.size())) {
        tableDirIndex = 0;
    }

    auto* model = qobject_cast<LagTableModel*>(lagTableView_->model());
    model->setMeasure(measureIndex, measureCombo_->currentText());
    if (!directions.empty()) {
        model->setLags(directions[static_cast<std::size_t>(tableDirIndex)].lags);
    } else {
        model->setLags({});
    }
}

void VariogramTabWidget::refreshFromProject() {
    // Explicit call rather than relying on Project::datasetChanged having
    // already fired during the preceding loadFromFile(): that ordering is
    // only guaranteed today by MainWindow::openProject calling
    // loadFromFile() to completion before refreshFromProject() on each tab
    // widget. Calling it directly here removes that fragile dependency,
    // without also triggering handleUpstreamDataChanged()'s unrelated
    // chart/table-clearing and "data changed upstream" status message,
    // which would be wrong here -- this method is populating the widget
    // FROM a freshly loaded project, not reacting to a stale-data event.
    updateDipVisibility();

    if (!project_->hasVariogram()) {
        return;
    }

    directionList_->clear();
    if (const auto* params = project_->lastComputeParams()) {
        lagSpacingSpin_->setValue(params->lagSpacing);
        numLagsSpin_->setValue(params->numLags);
        for (const auto& d : params->directions) {
            directionSpin_->setValue(d.directionDeg);
            toleranceSpin_->setValue(d.angleToleranceDeg);
            if (d.dipDeg.has_value()) {
                dipSpin_->setValue(*d.dipDeg);
            }
            addDirection();
        }
    }

    updateChartAndTable();
    statusLabel_->setText(QString("Loaded %1 direction(s) from project file.")
                               .arg(project_->variogram()->directions().size()));
}

#include "VariogramTabWidget.moc"
