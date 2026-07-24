// VarioWinReborn/src/gui/ModelTabWidget.hpp
#pragma once

#include <QWidget>

class Project;
class QCheckBox;
class QDoubleSpinBox;
class QTableWidget;
class QPushButton;
class QLabel;
class LineChartWidget;

class ModelTabWidget : public QWidget {
    Q_OBJECT

public:
    explicit ModelTabWidget(Project* project, QWidget* parent = nullptr);

public slots:
    void addStructure();
    void removeSelectedStructure();
    void rebuildModel();

    // Writes the current model to `path` in GSLIB parameter format. Returns
    // false (no file written) if there are no structures yet. Split from the
    // "Export..." button's QFileDialog so it's testable without a dialog.
    bool exportToGslibFile(const QString& path);

    // Runs Levenberg-Marquardt auto-fit, using each structure row's current
    // type/sill/range/minorRange/angle values as initial guesses, and writes
    // the fitted values back into nuggetSpin_/structureTable_. When the
    // project's computed variogram has at least
    // vw::model::kMinDirectionsForAnisotropicFit usable directions AND
    // isotropicOnlyCheckBox_ is unchecked, fits a genuine anisotropic model
    // (sill, rangeMajor, rangeMinor, angleDeg per structure) jointly against
    // ALL of them via autoFitAnisotropic -- writing all four Minor
    // Range/Angle columns, not just Sill/Range. Otherwise (fewer than
    // kMinDirectionsForAnisotropicFit usable directions, OR
    // isotropicOnlyCheckBox_ is checked -- an explicit user override that
    // always wins regardless of direction count) falls back to the original
    // single-direction isotropic autoFitUnivariate against directions()[0].
    // In that fallback case, if isotropicOnlyCheckBox_ was checked, Minor
    // Range/Angle are additionally reset to declare true isotropy
    // (rangeMinor = the freshly fitted rangeMajor, angleDeg = 0); if the
    // fallback instead happened only because there weren't enough usable
    // directions, Minor Range/Angle are left untouched, unchanged from
    // before this plan. Returns false (nothing changed) if there is no
    // variogram yet or no structures to fit.
    bool runAutoFit();

    // Repopulates the nugget/structure table from Project's current model --
    // used after a project is loaded via MainWindow's "Open Project..."
    // action, which calls Project::setModel indirectly via loadFromFile's
    // replay, bypassing this widget's own addStructure()/rebuildModel() flow
    // (ModelTabWidget listens to Project::variogramChanged to refresh its
    // chart, but NOT to Project::modelChanged -- an externally-set model
    // would otherwise never appear in the table).
    void refreshFromProject();

    // Runs leave-one-out cross-validation (via ordinary kriging) against the
    // project's dataset and current model, populating cvResultsTable_/
    // cvSummaryLabel_. Returns false (nothing changed) if there's no dataset,
    // fewer than 2 points, or no model with at least one structure yet.
    bool runCrossValidation();

private slots:
    void browseAndExport();
    void refreshChart();
    void refreshDimensionality();

private:
    Project* project_;
    QDoubleSpinBox* nuggetSpin_;
    QTableWidget* structureTable_;
    QDoubleSpinBox* maxLagSpin_;
    QPushButton* addButton_;
    QPushButton* removeButton_;
    QPushButton* exportButton_;
    QPushButton* autoFitButton_;
    QCheckBox* isotropicOnlyCheckBox_;
    QLabel* statusLabel_;
    LineChartWidget* chart_;
    QTableWidget* fitScoreTable_;
    QPushButton* crossValidateButton_;
    QTableWidget* cvResultsTable_;
    QLabel* cvSummaryLabel_;
};
