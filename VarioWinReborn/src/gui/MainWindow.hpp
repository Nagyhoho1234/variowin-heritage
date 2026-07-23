// VarioWinReborn/src/gui/MainWindow.hpp
#pragma once

#include <QMainWindow>

class Project;
class DataTabWidget;
class VariogramTabWidget;
class ModelTabWidget;
class GridTabWidget;
class QTabWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

private slots:
    void openDataFile();
    void saveProject();
    void openProject();

private:
    Project* project_;
    QTabWidget* tabs_;
    DataTabWidget* dataTab_;
    VariogramTabWidget* variogramTab_;
    ModelTabWidget* modelTab_;
    GridTabWidget* gridTab_;
};
