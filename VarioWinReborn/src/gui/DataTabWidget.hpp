// VarioWinReborn/src/gui/DataTabWidget.hpp
#pragma once

#include <QWidget>

class Project;
class QComboBox;
class QLabel;
class QPushButton;
class QTableView;
class QSpinBox;
class QDoubleSpinBox;
class LineChartWidget;

class DataTabWidget : public QWidget {
    Q_OBJECT

public:
    explicit DataTabWidget(Project* project, QWidget* parent = nullptr);

public slots:
    // Loads a file's variable names into the column pickers. Split out from
    // the "Browse..." button's QFileDialog so it's testable without an
    // interactive dialog.
    void openFile(const QString& path);
    void confirmLoad();

    // Loads a vector file's numeric field names into the value-field picker.
    // If exactly one numeric field is found, loads immediately using it (no
    // picker needed -- matches the single-column GeoEAS load's zero-friction
    // UX). If multiple numeric fields are found, populates
    // vectorValueFieldCombo_ and enables vectorLoadButton_, requiring an
    // explicit confirmVectorLoad() call before any load happens -- the fix
    // for Project::loadVectorFile silently picking the first field with no
    // user choice. Split out from the "Load Vector File..." button's
    // QFileDialog so it's testable without an interactive dialog, mirroring
    // openFile()/browseForFile()'s existing split.
    void openVectorFile(const QString& path);

    // Loads pendingVectorFilePath_ (set by openVectorFile()) using
    // vectorValueFieldCombo_'s currently selected field. Only meaningful
    // after openVectorFile() found multiple numeric fields and left the
    // picker visible/enabled; a no-op if pendingVectorFilePath_ is empty.
    void confirmVectorLoad();

    void runDeclustering();
    void runTransform();

    // Repopulates the column pickers, table, and decluster controls from
    // Project's current state -- used after a project is loaded via
    // MainWindow's "Open Project..." action, which calls Project's loader
    // methods directly rather than going through this widget's own
    // openFile()/confirmLoad() flow.
    void refreshFromProject();

private slots:
    void browseForFile();
    void browseAndLoadVectorFile();

private:
    void refreshTable();
    void updateDimensionalityUI();

    // Shared post-load housekeeping for both openVectorFile()'s
    // single-field immediate-load path and confirmVectorLoad()'s
    // multi-field explicit-confirm path: calls project_->loadVectorFile,
    // clears the (now-stale) GeoEAS column-picker state, refreshes the
    // table, and resyncs the transform controls -- exact same set of steps
    // browseAndLoadVectorFile() used to do inline before this task split it
    // out for reuse between the two entry points.
    void loadVectorFieldAndRefresh(const QString& path, const QString& field);

    // Resyncs transformCombo_/logShiftSpin_ from project_->dataTransform()
    // (and, for Log, dataTransformLogShift()). Project's dataTransform_ can
    // change (or fail to change) as a side effect of several operations
    // besides a successful runTransform() -- a failed transform attempt,
    // re-declustering's invalidation cascade, and loading a new dataset all
    // leave these controls stale unless this is called afterward.
    //
    // Deliberately does NOT touch transformStatusLabel_: runTransform()'s
    // failure branch calls this to resync the combo/shift but needs its own
    // error message left alone in the label. Callers that need the label
    // updated (e.g. because they reset the transform to None as a side
    // effect and the label would otherwise show a stale message) must set
    // it themselves after calling this.
    void syncTransformControlsFromProject();

    // Sets transformStatusLabel_ to reflect project_->dataTransform()'s
    // current value ("No transform applied (raw values)." for None,
    // "Transform applied." otherwise). Used by callers that resync via
    // syncTransformControlsFromProject() and also need the label brought
    // back in line with Project's actual state -- i.e. everywhere except
    // runTransform(), which reports the outcome of the apply attempt just
    // made (success or a specific failure reason) rather than just
    // Project's current state.
    void updateTransformStatusLabel();

    Project* project_;
    QString pendingFilePath_;

    QPushButton* browseButton_;
    QPushButton* loadVectorButton_;
    QLabel* statusLabel_;
    QComboBox* xColumnCombo_;
    QComboBox* yColumnCombo_;
    QComboBox* valueColumnCombo_;
    QComboBox* zColumnCombo_;
    QComboBox* vectorValueFieldCombo_;
    QPushButton* vectorLoadButton_;
    QString pendingVectorFilePath_;
    QPushButton* confirmButton_;
    QTableView* tableView_;

    QComboBox* declusterMethodCombo_;
    QSpinBox* numCellSizesSpin_;
    QDoubleSpinBox* minCellSizeSpin_;
    QDoubleSpinBox* maxCellSizeSpin_;
    QSpinBox* numOffsetsSpin_;
    QPushButton* declusterButton_;
    QLabel* declusterStatsLabel_;
    LineChartWidget* declusterCurveChart_;
    QDoubleSpinBox* anisotropyYSpin_;
    QDoubleSpinBox* anisotropyZSpin_;
    QLabel* anisotropyZLabel_;

    QComboBox* transformCombo_;
    QDoubleSpinBox* logShiftSpin_;
    QPushButton* applyTransformButton_;
    QLabel* transformStatusLabel_;
};
