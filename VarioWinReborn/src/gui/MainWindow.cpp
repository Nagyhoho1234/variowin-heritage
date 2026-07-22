// VarioWinReborn/src/gui/MainWindow.cpp
#include "MainWindow.hpp"
#include "DataTabWidget.hpp"
#include "GridTabWidget.hpp"
#include "ModelTabWidget.hpp"
#include "Project.hpp"
#include "VariogramTabWidget.hpp"

#include <QFileDialog>
#include <QStyle>
#include <QTabWidget>
#include <QToolBar>

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle("VarioWin Reborn");

    project_ = new Project(this);

    tabs_ = new QTabWidget(this);
    tabs_->setObjectName("mainTabWidget");
    setCentralWidget(tabs_);

    dataTab_ = new DataTabWidget(project_, tabs_);
    variogramTab_ = new VariogramTabWidget(project_, tabs_);
    tabs_->addTab(dataTab_, "Data");
    tabs_->addTab(variogramTab_, "Variogram");

    modelTab_ = new ModelTabWidget(project_, tabs_);
    tabs_->addTab(modelTab_, "Model");

    gridTab_ = new GridTabWidget(project_, tabs_);
    tabs_->addTab(gridTab_, "Grid Display");

    auto* toolbar = addToolBar("Main");
    toolbar->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    auto* openAction = toolbar->addAction(
        style()->standardIcon(QStyle::SP_DialogOpenButton), "Open Data...");
    connect(openAction, &QAction::triggered, this, &MainWindow::openDataFile);

    resize(1000, 700);
}

void MainWindow::openDataFile() {
    const QString path = QFileDialog::getOpenFileName(this, "Open Data File");
    if (!path.isEmpty()) {
        dataTab_->openFile(path);
        tabs_->setCurrentIndex(0);
    }
}
