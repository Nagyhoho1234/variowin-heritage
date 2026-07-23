// VarioWinReborn/src/gui/ModelTabWidget.hpp
#pragma once

#include <QWidget>

class Project;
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

    // Runs Levenberg-Marquardt auto-fit against the first direction of the
    // project's computed variogram, using each structure row's current type
    // and sill/range values as initial guesses, and writes the fitted values
    // back into nuggetSpin_/structureTable_. Returns false (nothing changed)
    // if there is no variogram yet or no structures to fit.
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

private:
    Project* project_;
    QDoubleSpinBox* nuggetSpin_;
    QTableWidget* structureTable_;
    QDoubleSpinBox* maxLagSpin_;
    QPushButton* addButton_;
    QPushButton* removeButton_;
    QPushButton* exportButton_;
    QPushButton* autoFitButton_;
    QLabel* statusLabel_;
    LineChartWidget* chart_;
    QTableWidget* fitScoreTable_;
    QPushButton* crossValidateButton_;
    QTableWidget* cvResultsTable_;
    QLabel* cvSummaryLabel_;
};
