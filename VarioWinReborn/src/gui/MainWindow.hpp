// VarioWinReborn/src/gui/MainWindow.hpp
#pragma once

#include <QMainWindow>

class Project;
class DataTabWidget;
class VariogramTabWidget;
class ModelTabWidget;
class QTabWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

private slots:
    void openDataFile();

private:
    Project* project_;
    QTabWidget* tabs_;
    DataTabWidget* dataTab_;
    VariogramTabWidget* variogramTab_;
    ModelTabWidget* modelTab_;
};
