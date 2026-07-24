// VarioWinReborn/src/gui/ModelTabWidget.cpp
#include "ModelTabWidget.hpp"
#include "LineChartWidget.hpp"
#include "Project.hpp"

#include "vw/io/gslib/variogram_export.hpp"
#include "vw/model/auto_fit.hpp"
#include "vw/model/cross_validation.hpp"

#include <QApplication>
#include <QCheckBox>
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
#include <cmath>

namespace {

constexpr int kColumnType = 0;
constexpr int kColumnSill = 1;
constexpr int kColumnRange = 2;
constexpr int kColumnMinorRange = 3;
constexpr int kColumnAngle = 4;
constexpr int kColumnRangeVert = 5;
constexpr int kColumnAng2 = 6;
constexpr int kColumnAng3 = 7;

constexpr int kCvColumnX = 0;
constexpr int kCvColumnY = 1;
constexpr int kCvColumnActual = 2;
constexpr int kCvColumnEstimate = 3;
constexpr int kCvColumnError = 4;
constexpr int kCvColumnKrigingVariance = 5;
constexpr int kCvColumnStandardizedError = 6;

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

    structureTable_ = new QTableWidget(0, 8, this);
    structureTable_->setObjectName("structureTable");
    structureTable_->setHorizontalHeaderLabels({"Type", "Sill", "Range / Exponent", "Minor Range",
                                                 "Angle (deg)", "Vert. Range", "Ang2 (dip)",
                                                 "Ang3 (rotation)"});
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
    isotropicOnlyCheckBox_ = new QCheckBox("Force isotropic fit", this);
    isotropicOnlyCheckBox_->setObjectName("isotropicOnlyCheckBox");
    isotropicOnlyCheckBox_->setToolTip(
        "When checked, Auto-fit always uses the simpler single-direction isotropic fit, even if "
        "3+ directions are configured and an anisotropic fit would otherwise be used.");
    crossValidateButton_ = new QPushButton("Cross-Validate", this);
    statusLabel_ = new QLabel(this);
    statusLabel_->setObjectName("statusLabel");

    chart_ = new LineChartWidget(this);
    chart_->setObjectName("modelChart");

    fitScoreTable_ = new QTableWidget(0, 2, this);
    fitScoreTable_->setObjectName("fitScoreTable");
    fitScoreTable_->setHorizontalHeaderLabels({"Direction", "Fit Score (lower is better)"});
    fitScoreTable_->horizontalHeader()->setStretchLastSection(true);

    cvResultsTable_ = new QTableWidget(0, 7, this);
    cvResultsTable_->setObjectName("cvResultsTable");
    cvResultsTable_->setHorizontalHeaderLabels(
        {"X", "Y", "Actual", "Estimate", "Error", "Kriging Variance", "Standardized Error"});
    cvResultsTable_->horizontalHeader()->setStretchLastSection(true);

    cvSummaryLabel_ = new QLabel(this);
    cvSummaryLabel_->setObjectName("cvSummaryLabel");
    cvSummaryLabel_->setWordWrap(true);

    auto* nuggetForm = new QFormLayout;
    nuggetForm->addRow("Nugget:", nuggetSpin_);
    nuggetForm->addRow("Max lag (0=all):", maxLagSpin_);

    auto* buttonRow = new QHBoxLayout;
    buttonRow->addWidget(addButton_);
    buttonRow->addWidget(removeButton_);
    buttonRow->addWidget(exportButton_);
    buttonRow->addWidget(autoFitButton_);
    buttonRow->addWidget(isotropicOnlyCheckBox_);
    buttonRow->addWidget(crossValidateButton_);

    auto* layout = new QVBoxLayout(this);
    layout->addLayout(nuggetForm);
    layout->addWidget(structureTable_);
    layout->addLayout(buttonRow);
    layout->addWidget(statusLabel_);
    layout->addWidget(chart_);
    layout->addWidget(fitScoreTable_);
    layout->addWidget(cvResultsTable_);
    layout->addWidget(cvSummaryLabel_);

    connect(nuggetSpin_, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            &ModelTabWidget::rebuildModel);
    connect(addButton_, &QPushButton::clicked, this, &ModelTabWidget::addStructure);
    connect(removeButton_, &QPushButton::clicked, this, &ModelTabWidget::removeSelectedStructure);
    connect(exportButton_, &QPushButton::clicked, this, &ModelTabWidget::browseAndExport);
    connect(autoFitButton_, &QPushButton::clicked, this, &ModelTabWidget::runAutoFit);
    connect(crossValidateButton_, &QPushButton::clicked, this,
            &ModelTabWidget::runCrossValidation);
    connect(project_, &Project::variogramChanged, this, &ModelTabWidget::refreshChart);
    connect(project_, &Project::datasetChanged, this, &ModelTabWidget::refreshDimensionality);
    refreshDimensionality();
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

    auto* minorRangeSpin = new QDoubleSpinBox(structureTable_);
    minorRangeSpin->setRange(0.0001, 1e9);
    minorRangeSpin->setValue(100.0); // defaults equal to rangeSpin's default -> isotropic until adjusted
    minorRangeSpin->setDecimals(4);
    structureTable_->setCellWidget(row, kColumnMinorRange, minorRangeSpin);

    auto* angleSpin = new QDoubleSpinBox(structureTable_);
    angleSpin->setRange(0.0, 360.0);
    angleSpin->setValue(0.0);
    angleSpin->setDecimals(2);
    structureTable_->setCellWidget(row, kColumnAngle, angleSpin);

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
    connect(minorRangeSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            &ModelTabWidget::rebuildModel);
    connect(angleSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            &ModelTabWidget::rebuildModel);

    auto* rangeVertSpin = new QDoubleSpinBox(structureTable_);
    rangeVertSpin->setRange(0.0001, 1e9);
    rangeVertSpin->setValue(rangeSpin->value()); // defaults to rangeMajor's current value -- isotropic-vertical until adjusted
    rangeVertSpin->setDecimals(4);
    structureTable_->setCellWidget(row, kColumnRangeVert, rangeVertSpin);

    auto* ang2Spin = new QDoubleSpinBox(structureTable_);
    ang2Spin->setRange(-90.0, 90.0);
    ang2Spin->setValue(0.0);
    ang2Spin->setDecimals(2);
    structureTable_->setCellWidget(row, kColumnAng2, ang2Spin);

    auto* ang3Spin = new QDoubleSpinBox(structureTable_);
    ang3Spin->setRange(0.0, 360.0);
    ang3Spin->setValue(0.0);
    ang3Spin->setDecimals(2);
    structureTable_->setCellWidget(row, kColumnAng3, ang3Spin);

    connect(rangeVertSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            &ModelTabWidget::rebuildModel);
    connect(ang2Spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            &ModelTabWidget::rebuildModel);
    connect(ang3Spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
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
        auto* minorRangeSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnMinorRange));
        auto* angleSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAngle));
        auto* rangeVertSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRangeVert));
        auto* ang2Spin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAng2));
        auto* ang3Spin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAng3));

        vw::NestedStructure structure;
        structure.type = modelTypeForComboIndex(typeCombo->currentIndex());
        structure.sill = sillSpin->value();
        structure.rangeMajor = rangeSpin->value();
        structure.rangeMinor = minorRangeSpin->value(); // was: rangeSpin->value() (isotropic-only)
        structure.angleDeg = angleSpin->value();          // was: hardcoded 0.0
        structure.rangeVert = rangeVertSpin->value();
        structure.ang2 = ang2Spin->value();
        structure.ang3 = ang3Spin->value();
        model.addStructure(structure);
    }

    project_->setModel(model);
    refreshChart();
}

void ModelTabWidget::refreshChart() {
    QVector<LineChartWidget::Series> series;
    static const QVector<QColor> expColors = {Qt::red, Qt::darkRed, Qt::magenta};
    static const QVector<QColor> modelColors = {Qt::blue, Qt::darkBlue, Qt::cyan};

    double maxLag = 100.0;
    if (project_->hasVariogram()) {
        for (const auto& direction : project_->variogram()->directions()) {
            for (const auto& lag : direction.lags) {
                if (lag.pairCount == 0) continue;
                maxLag = std::max(maxLag, lag.meanDistance);
            }
        }
    }

    if (project_->hasVariogram()) {
        const auto& directions = project_->variogram()->directions();
        for (std::size_t d = 0; d < directions.size(); ++d) {
            const auto& direction = directions[d];

            LineChartWidget::Series expSeries;
            expSeries.name = QString("Experimental %1").arg(direction.directionDeg);
            expSeries.color = expColors[static_cast<int>(d) % expColors.size()];
            for (const auto& lag : direction.lags) {
                if (lag.pairCount == 0) continue;
                expSeries.points.push_back(QPointF(lag.meanDistance, lag.variogramValue));
            }
            series.push_back(expSeries);

            if (project_->hasModel()) {
                LineChartWidget::Series modelSeries;
                modelSeries.name = QString("Model %1").arg(direction.directionDeg);
                modelSeries.color = modelColors[static_cast<int>(d) % modelColors.size()];
                const double dirRad = direction.directionDeg * 3.14159265358979323846 / 180.0;
                constexpr int kSamples = 50;
                for (int i = 0; i <= kSamples; ++i) {
                    const double h = maxLag * static_cast<double>(i) / kSamples;
                    const double dx = h * std::cos(dirRad);
                    const double dy = h * std::sin(dirRad);
                    modelSeries.points.push_back(QPointF(h, project_->model()->evaluate(dx, dy)));
                }
                series.push_back(modelSeries);
            }
        }
    } else if (project_->hasModel()) {
        // No experimental data loaded yet, but a model exists (e.g. built by
        // hand before any data was loaded) -- show it isotropically along a
        // nominal direction so the chart isn't just blank.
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

    const double maxLag = maxLagSpin_->value();
    const int usableDirections = vw::model::countUsableDirections(*project_->variogram(), maxLag);

    // Auto-fit runs Levenberg-Marquardt synchronously on the GUI thread (this app has no
    // background-threading infrastructure). It is iteration-bounded, so unlike LOOCV it cannot
    // run away, but a pathological yet GUI-reachable configuration (many configured directions
    // x up to numLags=100 lags each x several structures) was measured hitting the full 200-
    // iteration budget at ~2s (Release) / ~8s (Debug) -- long enough for the window to look
    // hung. Show a wait cursor and a synchronously-painted status so it does not look crashed,
    // mirroring runCrossValidation's existing mitigation in this same widget. Every return path
    // below restores the cursor.
    statusLabel_->setText("Auto-fitting, please wait...");
    statusLabel_->repaint(); // force a synchronous paint before the blocking fit below
    QApplication::setOverrideCursor(Qt::WaitCursor);

    if (project_->datasetIs3D()) {
        if (usableDirections < vw::model::kMinDirectionsForFit3D) {
            QApplication::restoreOverrideCursor();
            statusLabel_->setText(
                QString("Auto-fit failed: need at least %1 usable 3D directions to fit "
                        "(currently have %2).")
                    .arg(vw::model::kMinDirectionsForFit3D)
                    .arg(usableDirections));
            return false;
        }

        vw::model::AutoFitParams3D params3D;
        params3D.initialNugget = nuggetSpin_->value();
        params3D.maxLag = maxLag;

        for (int row = 0; row < structureTable_->rowCount(); ++row) {
            auto* typeCombo =
                qobject_cast<QComboBox*>(structureTable_->cellWidget(row, kColumnType));
            auto* sillSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnSill));
            auto* rangeSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRange));
            auto* minorRangeSpin = qobject_cast<QDoubleSpinBox*>(
                structureTable_->cellWidget(row, kColumnMinorRange));
            auto* angleSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAngle));
            auto* rangeVertSpin = qobject_cast<QDoubleSpinBox*>(
                structureTable_->cellWidget(row, kColumnRangeVert));
            auto* ang2Spin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAng2));
            auto* ang3Spin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAng3));
            params3D.structures.push_back(
                {modelTypeForComboIndex(typeCombo->currentIndex()), sillSpin->value(),
                 rangeSpin->value(), minorRangeSpin->value(), rangeVertSpin->value(),
                 angleSpin->value(), ang2Spin->value(), ang3Spin->value()});
        }

        vw::model::AutoFitResult result3D;
        try {
            result3D = vw::model::autoFit3D(*project_->variogram(), params3D);
        } catch (const std::exception& e) {
            QApplication::restoreOverrideCursor();
            statusLabel_->setText("Auto-fit failed: " + QString::fromStdString(e.what()));
            return false;
        }

        nuggetSpin_->setValue(result3D.model.nugget());
        for (int row = 0; row < structureTable_->rowCount(); ++row) {
            const auto& structure = result3D.model.structures()[static_cast<std::size_t>(row)];
            auto* sillSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnSill));
            auto* rangeSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRange));
            auto* minorRangeSpin = qobject_cast<QDoubleSpinBox*>(
                structureTable_->cellWidget(row, kColumnMinorRange));
            auto* rangeVertSpin = qobject_cast<QDoubleSpinBox*>(
                structureTable_->cellWidget(row, kColumnRangeVert));
            sillSpin->setValue(structure.sill);
            rangeSpin->setValue(structure.rangeMajor);
            minorRangeSpin->setValue(structure.rangeMinor);
            rangeVertSpin->setValue(structure.rangeVert);
            // angleDeg/ang2/ang3 intentionally NOT written back -- autoFit3D
            // holds them fixed, they are unchanged from the values already
            // in the table (which is exactly what was passed in as
            // fixedAngleDeg/fixedAng2/fixedAng3 above).
        }

        const QString convergenceWord3D =
            result3D.converged
                ? "converged"
                : (result3D.stalled
                       ? "stalled (ill-conditioned fit -- try different initial values)"
                       : "stopped");
        statusLabel_->setText(QString("Auto-fit (3D, %1 directions) %2 (cost %3, %4 iterations).")
                                   .arg(usableDirections)
                                   .arg(convergenceWord3D)
                                   .arg(result3D.finalCost)
                                   .arg(result3D.iterations));
        QApplication::restoreOverrideCursor();
        return true;
    }

    if (usableDirections >= vw::model::kMinDirectionsForAnisotropicFit &&
        !isotropicOnlyCheckBox_->isChecked()) {
        vw::model::AutoFitAnisotropicParams params;
        params.initialNugget = nuggetSpin_->value();
        params.maxLag = maxLag;

        for (int row = 0; row < structureTable_->rowCount(); ++row) {
            auto* typeCombo =
                qobject_cast<QComboBox*>(structureTable_->cellWidget(row, kColumnType));
            auto* sillSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnSill));
            auto* rangeSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRange));
            auto* minorRangeSpin = qobject_cast<QDoubleSpinBox*>(
                structureTable_->cellWidget(row, kColumnMinorRange));
            auto* angleSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAngle));
            params.structures.push_back({modelTypeForComboIndex(typeCombo->currentIndex()),
                                          sillSpin->value(), rangeSpin->value(),
                                          minorRangeSpin->value(), angleSpin->value()});
        }

        vw::model::AutoFitResult result;
        try {
            result = vw::model::autoFitAnisotropic(*project_->variogram(), params);
        } catch (const std::exception& e) {
            QApplication::restoreOverrideCursor();
            statusLabel_->setText("Auto-fit failed: " + QString::fromStdString(e.what()));
            return false;
        }

        nuggetSpin_->setValue(result.model.nugget());
        for (int row = 0; row < structureTable_->rowCount(); ++row) {
            const auto& structure = result.model.structures()[static_cast<std::size_t>(row)];
            auto* sillSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnSill));
            auto* rangeSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRange));
            auto* minorRangeSpin = qobject_cast<QDoubleSpinBox*>(
                structureTable_->cellWidget(row, kColumnMinorRange));
            auto* angleSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAngle));
            sillSpin->setValue(structure.sill);
            rangeSpin->setValue(structure.rangeMajor);
            minorRangeSpin->setValue(structure.rangeMinor);
            angleSpin->setValue(structure.angleDeg);
        }
        // Changing the spin boxes above already triggers rebuildModel() via
        // their existing valueChanged connections, so the chart/fit-score
        // table refresh automatically -- no explicit call needed.

        const QString convergenceWordAniso =
            result.converged
                ? "converged"
                : (result.stalled
                       ? "stalled (ill-conditioned fit -- try different initial values)"
                       : "stopped");
        statusLabel_->setText(
            QString("Auto-fit (anisotropic, %1 directions) %2 (cost %3, %4 iterations).")
                .arg(usableDirections)
                .arg(convergenceWordAniso)
                .arg(result.finalCost)
                .arg(result.iterations));
        QApplication::restoreOverrideCursor();
        return true;
    }

    vw::model::AutoFitParams params;
    params.initialNugget = nuggetSpin_->value();
    params.maxLag = maxLag;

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
        QApplication::restoreOverrideCursor();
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

    if (isotropicOnlyCheckBox_->isChecked()) {
        // The user explicitly asked for isotropic-only fitting -- unlike the
        // "fewer than kMinDirectionsForAnisotropicFit usable directions"
        // fallback (which merely leaves whatever Minor Range/Angle values
        // were already there untouched), declare TRUE isotropy explicitly so
        // the table doesn't show a freshly-fit Range next to a stale,
        // unrelated Minor Range/Angle from an earlier anisotropic fit or
        // manual edit.
        for (int row = 0; row < structureTable_->rowCount(); ++row) {
            auto* rangeSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRange));
            auto* minorRangeSpin = qobject_cast<QDoubleSpinBox*>(
                structureTable_->cellWidget(row, kColumnMinorRange));
            auto* angleSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAngle));
            minorRangeSpin->setValue(rangeSpin->value());
            angleSpin->setValue(0.0);
        }
    }

    const QString convergenceWord =
        result.converged
            ? "converged"
            : (result.stalled ? "stalled (ill-conditioned fit -- try different initial values)"
                               : "stopped");
    statusLabel_->setText(
        QString("Auto-fit%1 %2 (cost %3, %4 iterations).")
            .arg(isotropicOnlyCheckBox_->isChecked() ? " (isotropic, forced)" : "")
            .arg(convergenceWord)
            .arg(result.finalCost)
            .arg(result.iterations));
    QApplication::restoreOverrideCursor();
    return true;
}

bool ModelTabWidget::runCrossValidation() {
    if (!project_->hasDataset() || project_->dataset()->pointCount() < 2) {
        statusLabel_->setText("Cross-validation failed: load at least 2 data points first.");
        return false;
    }
    if (!project_->hasModel() || project_->model()->structures().empty()) {
        statusLabel_->setText("Cross-validation failed: add at least one structure first.");
        return false;
    }

    // LOOCV is O(n) kriging solves, each up to O(n^3) Gaussian elimination -- a full real
    // dataset (e.g. the 546-point GOSSAN.DAT fixture) can block this GUI thread for a minute
    // or more. This app has no background-threading infrastructure (every compute runs
    // synchronously on the GUI thread), so at minimum show a wait cursor and a synchronously
    // painted "running" status so the window doesn't look hung/crashed while it churns.
    statusLabel_->setText(QString("Cross-validating %1 points, please wait...")
                              .arg(project_->dataset()->pointCount()));
    statusLabel_->repaint(); // force a synchronous paint before the blocking call below
    QApplication::setOverrideCursor(Qt::WaitCursor);

    vw::model::CrossValidationResult result;
    try {
        result = vw::model::leaveOneOutCrossValidate(*project_->dataset(), 0, *project_->model());
    } catch (const std::exception& e) {
        QApplication::restoreOverrideCursor();
        statusLabel_->setText("Cross-validation failed: " + QString::fromStdString(e.what()));
        return false;
    }
    QApplication::restoreOverrideCursor();

    cvResultsTable_->setRowCount(static_cast<int>(result.points.size()));
    for (std::size_t i = 0; i < result.points.size(); ++i) {
        const auto& p = result.points[i];
        const int row = static_cast<int>(i);
        cvResultsTable_->setItem(row, kCvColumnX, new QTableWidgetItem(QString::number(p.x)));
        cvResultsTable_->setItem(row, kCvColumnY, new QTableWidgetItem(QString::number(p.y)));
        cvResultsTable_->setItem(row, kCvColumnActual,
                                 new QTableWidgetItem(QString::number(p.actual)));
        if (p.ok) {
            cvResultsTable_->setItem(row, kCvColumnEstimate,
                                     new QTableWidgetItem(QString::number(p.estimate)));
            cvResultsTable_->setItem(row, kCvColumnError,
                                     new QTableWidgetItem(QString::number(p.error)));
            cvResultsTable_->setItem(row, kCvColumnKrigingVariance,
                                     new QTableWidgetItem(QString::number(p.krigingVariance)));
            cvResultsTable_->setItem(row, kCvColumnStandardizedError,
                                     new QTableWidgetItem(QString::number(p.standardizedError)));
        } else {
            for (int col = kCvColumnEstimate; col <= kCvColumnStandardizedError; ++col) {
                cvResultsTable_->setItem(row, col, new QTableWidgetItem("skipped (singular)"));
            }
        }
    }

    cvSummaryLabel_->setText(
        QString("Cross-validated %1/%2 points. Mean error: %3, MSE: %4, mean standardized "
                "error: %5, stddev standardized error: %6 (ideally near 0 and near 1 "
                "respectively for a well-fitted model).")
            .arg(result.summary.successCount)
            .arg(result.summary.pointCount)
            .arg(result.summary.meanError)
            .arg(result.summary.meanSquaredError)
            .arg(result.summary.meanStandardizedError)
            .arg(result.summary.stdDevStandardizedError));

    statusLabel_->setText(QString("Cross-validation complete (%1/%2 points succeeded).")
                               .arg(result.summary.successCount)
                               .arg(result.summary.pointCount));
    return true;
}

void ModelTabWidget::refreshFromProject() {
    // Explicit call rather than relying on Project::datasetChanged having
    // already fired during the preceding loadFromFile(): that ordering is
    // only guaranteed today by MainWindow::openProject calling
    // loadFromFile() to completion before refreshFromProject() on each tab
    // widget. Calling it directly here removes that fragile dependency.
    refreshDimensionality();

    if (!project_->hasModel()) {
        return;
    }

    structureTable_->setRowCount(0);

    const vw::VariogramModel* model = project_->model();
    nuggetSpin_->blockSignals(true);
    nuggetSpin_->setValue(model->nugget());
    nuggetSpin_->blockSignals(false);

    // Snapshot the structures list by value before iterating: addStructure()
    // below triggers rebuildModel(), which calls project_->setModel() and
    // overwrites Project's internal model_ -- the very object `model` points
    // at -- on every iteration. Iterating model->structures() directly would
    // leave the range-for's reference dangling into a vector that gets
    // reassigned out from under it mid-loop.
    const std::vector<vw::NestedStructure> structures = model->structures();

    for (const auto& structure : structures) {
        addStructure(); // creates a row wired to rebuildModel(), default values
        const int row = structureTable_->rowCount() - 1;

        auto* typeCombo = qobject_cast<QComboBox*>(structureTable_->cellWidget(row, kColumnType));
        auto* sillSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnSill));
        auto* rangeSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRange));
        auto* minorRangeSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnMinorRange));
        auto* angleSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAngle));
        auto* rangeVertSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRangeVert));
        auto* ang2Spin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAng2));
        auto* ang3Spin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAng3));

        int typeIndex = 0;
        switch (structure.type) {
            case vw::ModelType::Spherical: typeIndex = 0; break;
            case vw::ModelType::Exponential: typeIndex = 1; break;
            case vw::ModelType::Gaussian: typeIndex = 2; break;
            case vw::ModelType::Power: typeIndex = 3; break;
            case vw::ModelType::Nugget: typeIndex = 0; break; // not expected in structures list
        }
        typeCombo->setCurrentIndex(typeIndex); // also triggers rebuildModel() via its connection
        sillSpin->setValue(structure.sill);
        rangeSpin->setValue(structure.rangeMajor);
        minorRangeSpin->setValue(structure.rangeMinor);
        angleSpin->setValue(structure.angleDeg);
        rangeVertSpin->setValue(structure.rangeVert);
        ang2Spin->setValue(structure.ang2);
        ang3Spin->setValue(structure.ang3);
    }

    // Needed even though the loop above already triggers rebuildModel()
    // repeatedly via each spin box's valueChanged connection: if the loaded
    // model has zero structures (nugget-only), the loop never runs, and
    // nuggetSpin_'s own valueChanged was deliberately blocked above to avoid
    // clobbering project_'s model mid-refresh with an empty-structures
    // intermediate state -- so an explicit final call is required to apply
    // that case.
    rebuildModel();
    statusLabel_->setText("Loaded model from project file.");
}

void ModelTabWidget::refreshDimensionality() {
    const bool is3D = project_->datasetIs3D();
    structureTable_->setColumnHidden(kColumnRangeVert, !is3D);
    structureTable_->setColumnHidden(kColumnAng2, !is3D);
    structureTable_->setColumnHidden(kColumnAng3, !is3D);
    isotropicOnlyCheckBox_->setVisible(!is3D);
}
