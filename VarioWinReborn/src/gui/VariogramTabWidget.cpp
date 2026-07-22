// VarioWinReborn/src/gui/VariogramTabWidget.cpp
#include "VariogramTabWidget.hpp"
#include "LineChartWidget.hpp"
#include "Project.hpp"

#include <QAbstractTableModel>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTableView>
#include <QVBoxLayout>

namespace {

class LagTableModel : public QAbstractTableModel {
    Q_OBJECT

public:
    explicit LagTableModel(QObject* parent = nullptr) : QAbstractTableModel(parent) {}

    void setLags(const std::vector<vw::VariogramLagBin>& lags) {
        beginResetModel();
        lags_ = lags;
        endResetModel();
    }

    int rowCount(const QModelIndex& = {}) const override {
        return static_cast<int>(lags_.size());
    }

    int columnCount(const QModelIndex& = {}) const override { return 3; }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) {
            return {};
        }
        static const QStringList headers = {"Pairs", "Mean |h|", "Variogram"};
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
            case 2: return lag.variogramValue;
            default: return {};
        }
    }

private:
    std::vector<vw::VariogramLagBin> lags_;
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

    computeButton_ = new QPushButton("Compute", this);
    statusLabel_ = new QLabel(this);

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

    auto* layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(computeButton_);
    layout->addWidget(statusLabel_);
    layout->addWidget(chart_);
    layout->addWidget(lagTableView_);

    connect(computeButton_, &QPushButton::clicked, this, &VariogramTabWidget::compute);
}

void VariogramTabWidget::compute() {
    vw::variogram::ComputeParams params;
    params.lagSpacing = lagSpacingSpin_->value();
    params.numLags = numLagsSpin_->value();
    params.directions = {vw::variogram::DirectionalParams{directionSpin_->value(),
                                                            toleranceSpin_->value()}};

    if (!project_->computeVariogram(params)) {
        statusLabel_->setText("Compute failed: no data loaded.");
        chart_->setSeries({});
        return;
    }

    const auto& direction = project_->variogram()->directions()[0];

    QVector<LineChartWidget::Series> series;
    LineChartWidget::Series s;
    s.name = QString("Direction %1").arg(direction.directionDeg);
    s.color = Qt::blue;
    for (const auto& lag : direction.lags) {
        s.points.push_back(QPointF(lag.meanDistance, lag.variogramValue));
    }
    series.push_back(s);
    chart_->setSeries(series);

    auto* model = qobject_cast<LagTableModel*>(lagTableView_->model());
    model->setLags(direction.lags);

    statusLabel_->setText(QString("Computed %1 lags.").arg(direction.lags.size()));
}

#include "VariogramTabWidget.moc"
