// VarioWinReborn/src/gui/ModelTabWidget.cpp
#include "ModelTabWidget.hpp"
#include "LineChartWidget.hpp"
#include "Project.hpp"

#include "vw/io/gslib/variogram_export.hpp"
#include "vw/model/auto_fit.hpp"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QTextStream>
#include <QVBoxLayout>
#include <algorithm>

namespace {

constexpr int kColumnType = 0;
constexpr int kColumnSill = 1;
constexpr int kColumnRange = 2;

vw::ModelType modelTypeForComboIndex(int index) {
    switch (index) {
        case 0: return vw::ModelType::Spherical;
        case 1: return vw::ModelType::Exponential;
        case 2: return vw::ModelType::Gaussian;
        case 3: return vw::ModelType::Power;
        default: return vw::ModelType::Spherical;
    }
}

} // namespace

ModelTabWidget::ModelTabWidget(Project* project, QWidget* parent)
    : QWidget(parent), project_(project) {
    nuggetSpin_ = new QDoubleSpinBox(this);
    nuggetSpin_->setObjectName("nuggetSpin");
    nuggetSpin_->setRange(0.0, 1e9);
    nuggetSpin_->setDecimals(4);

    structureTable_ = new QTableWidget(0, 3, this);
    structureTable_->setObjectName("structureTable");
    structureTable_->setHorizontalHeaderLabels({"Type", "Sill", "Range / Exponent"});
    structureTable_->horizontalHeader()->setStretchLastSection(true);
    structureTable_->setSelectionBehavior(QAbstractItemView::SelectRows);

    maxLagSpin_ = new QDoubleSpinBox(this);
    maxLagSpin_->setObjectName("maxLagSpin");
    maxLagSpin_->setRange(0.0, 1e9);
    maxLagSpin_->setValue(0.0); // 0 = no limit, fit against every available lag
    maxLagSpin_->setToolTip("Maximum lag distance to include in the fit (0 = no limit)");

    addButton_ = new QPushButton("Add Structure", this);
    removeButton_ = new QPushButton("Remove Selected", this);
    exportButton_ = new QPushButton("Export to GSLIB...", this);
    autoFitButton_ = new QPushButton("Auto-fit", this);
    statusLabel_ = new QLabel(this);

    chart_ = new LineChartWidget(this);
    chart_->setObjectName("modelChart");

    fitScoreTable_ = new QTableWidget(0, 2, this);
    fitScoreTable_->setObjectName("fitScoreTable");
    fitScoreTable_->setHorizontalHeaderLabels({"Direction", "Fit Score (lower is better)"});
    fitScoreTable_->horizontalHeader()->setStretchLastSection(true);

    auto* nuggetForm = new QFormLayout;
    nuggetForm->addRow("Nugget:", nuggetSpin_);
    nuggetForm->addRow("Max lag (0=all):", maxLagSpin_);

    auto* buttonRow = new QHBoxLayout;
    buttonRow->addWidget(addButton_);
    buttonRow->addWidget(removeButton_);
    buttonRow->addWidget(exportButton_);
    buttonRow->addWidget(autoFitButton_);

    auto* layout = new QVBoxLayout(this);
    layout->addLayout(nuggetForm);
    layout->addWidget(structureTable_);
    layout->addLayout(buttonRow);
    layout->addWidget(statusLabel_);
    layout->addWidget(chart_);
    layout->addWidget(fitScoreTable_);

    connect(nuggetSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            &ModelTabWidget::rebuildModel);
    connect(addButton_, &QPushButton::clicked, this, &ModelTabWidget::addStructure);
    connect(removeButton_, &QPushButton::clicked, this, &ModelTabWidget::removeSelectedStructure);
    connect(exportButton_, &QPushButton::clicked, this, &ModelTabWidget::browseAndExport);
    connect(autoFitButton_, &QPushButton::clicked, this, &ModelTabWidget::runAutoFit);
    connect(project_, &Project::variogramChanged, this, &ModelTabWidget::refreshChart);
}

void ModelTabWidget::addStructure() {
    const int row = structureTable_->rowCount();
    structureTable_->insertRow(row);

    auto* typeCombo = new QComboBox(structureTable_);
    typeCombo->addItems({"Spherical", "Exponential", "Gaussian", "Power"});
    structureTable_->setCellWidget(row, kColumnType, typeCombo);

    auto* sillSpin = new QDoubleSpinBox(structureTable_);
    sillSpin->setRange(0.0001, 1e9);
    sillSpin->setValue(1.0);
    sillSpin->setDecimals(4);
    structureTable_->setCellWidget(row, kColumnSill, sillSpin);

    auto* rangeSpin = new QDoubleSpinBox(structureTable_);
    rangeSpin->setRange(0.0001, 1e9);
    rangeSpin->setValue(100.0);
    rangeSpin->setDecimals(4);
    structureTable_->setCellWidget(row, kColumnRange, rangeSpin);

    connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            &ModelTabWidget::rebuildModel);
    connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [rangeSpin](int index) {
                if (modelTypeForComboIndex(index) == vw::ModelType::Power) {
                    rangeSpin->setRange(0.001, 1.999);
                    if (rangeSpin->value() > 1.999) {
                        rangeSpin->setValue(1.0);
                    }
                } else {
                    rangeSpin->setRange(0.0001, 1e9);
                }
            });
    connect(sillSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            &ModelTabWidget::rebuildModel);
    connect(rangeSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            &ModelTabWidget::rebuildModel);

    rebuildModel();
}

void ModelTabWidget::removeSelectedStructure() {
    const int row = structureTable_->currentRow();
    if (row >= 0) {
        structureTable_->removeRow(row);
        rebuildModel();
    }
}

void ModelTabWidget::rebuildModel() {
    vw::VariogramModel model;
    model.setNugget(nuggetSpin_->value());

    for (int row = 0; row < structureTable_->rowCount(); ++row) {
        auto* typeCombo = qobject_cast<QComboBox*>(structureTable_->cellWidget(row, kColumnType));
        auto* sillSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnSill));
        auto* rangeSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRange));

        vw::NestedStructure structure;
        structure.type = modelTypeForComboIndex(typeCombo->currentIndex());
        structure.sill = sillSpin->value();
        structure.rangeMajor = rangeSpin->value();
        structure.rangeMinor = rangeSpin->value(); // isotropic only in this plan
        structure.angleDeg = 0.0;
        model.addStructure(structure);
    }

    project_->setModel(model);
    refreshChart();
}

void ModelTabWidget::refreshChart() {
    QVector<LineChartWidget::Series> series;

    double maxLag = 100.0;
    if (project_->hasVariogram() && !project_->variogram()->directions().empty()) {
        const auto& lags = project_->variogram()->directions()[0].lags;
        LineChartWidget::Series expSeries;
        expSeries.name = "Experimental";
        expSeries.color = Qt::red;
        for (const auto& lag : lags) {
            if (lag.pairCount == 0) {
                continue;
            }
            expSeries.points.push_back(QPointF(lag.meanDistance, lag.variogramValue));
            maxLag = std::max(maxLag, lag.meanDistance);
        }
        series.push_back(expSeries);
    }

    if (project_->hasModel()) {
        LineChartWidget::Series modelSeries;
        modelSeries.name = "Model";
        modelSeries.color = Qt::blue;
        constexpr int kSamples = 50;
        for (int i = 0; i <= kSamples; ++i) {
            const double h = maxLag * static_cast<double>(i) / kSamples;
            modelSeries.points.push_back(QPointF(h, project_->model()->evaluate(h)));
        }
        series.push_back(modelSeries);
    }

    chart_->setSeries(series);

    fitScoreTable_->setRowCount(0);
    if (project_->hasVariogram() && project_->hasModel()) {
        const auto& directions = project_->variogram()->directions();
        fitScoreTable_->setRowCount(static_cast<int>(directions.size()));
        for (std::size_t d = 0; d < directions.size(); ++d) {
            double weightedSumSq = 0.0;
            double totalWeight = 0.0;
            for (const auto& lag : directions[d].lags) {
                if (lag.pairCount == 0) continue;
                const double modelValue = project_->model()->evaluate(lag.meanDistance);
                const double residual = modelValue - lag.variogramValue;
                weightedSumSq += static_cast<double>(lag.pairCount) * residual * residual;
                totalWeight += static_cast<double>(lag.pairCount);
            }
            const double score = (totalWeight > 0.0) ? (weightedSumSq / totalWeight) : 0.0;

            const int row = static_cast<int>(d);
            fitScoreTable_->setItem(
                row, 0,
                new QTableWidgetItem(QString("Direction %1").arg(directions[d].directionDeg)));
            fitScoreTable_->setItem(row, 1, new QTableWidgetItem(QString::number(score)));
        }
    }
}

bool ModelTabWidget::exportToGslibFile(const QString& path) {
    if (!project_->hasModel() || project_->model()->structures().empty()) {
        statusLabel_->setText("Nothing to export: add at least one structure first.");
        return false;
    }

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        statusLabel_->setText("Failed to open file for writing: " + path);
        return false;
    }

    const std::string text = vw::io::gslib::formatVariogramModel(*project_->model());
    QTextStream out(&file);
    out << QString::fromStdString(text);

    statusLabel_->setText("Exported to " + path);
    return true;
}

void ModelTabWidget::browseAndExport() {
    const QString path = QFileDialog::getSaveFileName(this, "Export GSLIB Parameters");
    if (!path.isEmpty()) {
        exportToGslibFile(path);
    }
}

bool ModelTabWidget::runAutoFit() {
    if (!project_->hasVariogram() || project_->variogram()->directions().empty()) {
        statusLabel_->setText("Auto-fit failed: compute a variogram in the Variogram tab first.");
        return false;
    }
    if (structureTable_->rowCount() == 0) {
        statusLabel_->setText("Auto-fit failed: add at least one structure first.");
        return false;
    }

    vw::model::AutoFitParams params;
    params.initialNugget = nuggetSpin_->value();
    params.maxLag = maxLagSpin_->value();

    for (int row = 0; row < structureTable_->rowCount(); ++row) {
        auto* typeCombo = qobject_cast<QComboBox*>(structureTable_->cellWidget(row, kColumnType));
        auto* sillSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnSill));
        auto* rangeSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRange));
        params.structures.push_back({modelTypeForComboIndex(typeCombo->currentIndex()),
                                      sillSpin->value(), rangeSpin->value()});
    }

    vw::model::AutoFitResult result;
    try {
        result = vw::model::autoFitUnivariate(project_->variogram()->directions()[0], params);
    } catch (const std::exception& e) {
        statusLabel_->setText("Auto-fit failed: " + QString::fromStdString(e.what()));
        return false;
    }

    nuggetSpin_->setValue(result.model.nugget());
    for (int row = 0; row < structureTable_->rowCount(); ++row) {
        auto* sillSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnSill));
        auto* rangeSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRange));
        sillSpin->setValue(result.model.structures()[static_cast<std::size_t>(row)].sill);
        rangeSpin->setValue(result.model.structures()[static_cast<std::size_t>(row)].rangeMajor);
    }
    // Changing the spin boxes above already triggers rebuildModel() via their
    // existing valueChanged connections (set up in addStructure()), so the
    // chart/fit-score table refresh automatically -- no explicit call needed.

    statusLabel_->setText(QString("Auto-fit %1 (cost %2, %3 iterations).")
                               .arg(result.converged ? "converged" : "stopped")
                               .arg(result.finalCost)
                               .arg(result.iterations));
    return true;
}
