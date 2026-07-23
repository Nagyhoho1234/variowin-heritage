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
    void runDeclustering();

private slots:
    void browseForFile();
    void browseAndLoadVectorFile();

private:
    void refreshTable();

    Project* project_;
    QString pendingFilePath_;

    QPushButton* browseButton_;
    QPushButton* loadVectorButton_;
    QLabel* statusLabel_;
    QComboBox* xColumnCombo_;
    QComboBox* yColumnCombo_;
    QComboBox* valueColumnCombo_;
    QPushButton* confirmButton_;
    QTableView* tableView_;

    QComboBox* declusterMethodCombo_;
    QSpinBox* numCellSizesSpin_;
    QDoubleSpinBox* minCellSizeSpin_;
    QDoubleSpinBox* maxCellSizeSpin_;
    QSpinBox* numOffsetsSpin_;
    QPushButton* declusterButton_;
    QLabel* declusterStatsLabel_;
};
