// VarioWinReborn/src/gui/MainWindow.cpp
#include "MainWindow.hpp"

#include <QTabWidget>

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle("VarioWin Reborn");

    auto* tabs = new QTabWidget(this);
    tabs->setObjectName("mainTabWidget");
    setCentralWidget(tabs);

    resize(1000, 700);
}
