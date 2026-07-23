// VarioWinReborn/src/gui/MainWindow.cpp
#include "MainWindow.hpp"
#include "DataTabWidget.hpp"
#include "GridTabWidget.hpp"
#include "ModelTabWidget.hpp"
#include "Project.hpp"
#include "VariogramTabWidget.hpp"

#include <QFileDialog>
#include <QMessageBox>
#include <QStatusBar>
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

    auto* saveProjectAction = toolbar->addAction(
        style()->standardIcon(QStyle::SP_DialogSaveButton), "Save Project...");
    saveProjectAction->setObjectName("saveProjectAction");
    connect(saveProjectAction, &QAction::triggered, this, &MainWindow::saveProject);

    auto* openProjectAction = toolbar->addAction(
        style()->standardIcon(QStyle::SP_DirOpenIcon), "Open Project...");
    openProjectAction->setObjectName("openProjectAction");
    connect(openProjectAction, &QAction::triggered, this, &MainWindow::openProject);

    resize(1000, 700);
}

void MainWindow::openDataFile() {
    const QString path = QFileDialog::getOpenFileName(this, "Open Data File");
    if (!path.isEmpty()) {
        dataTab_->openFile(path);
        tabs_->setCurrentIndex(0);
    }
}

void MainWindow::saveProject() {
    const QString path = QFileDialog::getSaveFileName(this, "Save Project", {},
                                                        "VarioWin Reborn Project (*.vwproj)");
    if (path.isEmpty()) {
        return;
    }

    QString error;
    if (!project_->saveToFile(path, &error)) {
        QMessageBox::warning(this, "Save Project Failed", error);
        return;
    }
    statusBar()->showMessage("Project saved to " + path, 5000);
}

void MainWindow::openProject() {
    const QString path = QFileDialog::getOpenFileName(this, "Open Project", {},
                                                        "VarioWin Reborn Project (*.vwproj)");
    if (path.isEmpty()) {
        return;
    }

    QString error;
    if (!project_->loadFromFile(path, &error)) {
        QMessageBox::warning(this, "Open Project Failed", error);
        return;
    }

    dataTab_->refreshFromProject();
    variogramTab_->refreshFromProject();
    modelTab_->refreshFromProject();
    statusBar()->showMessage("Project loaded from " + path, 5000);
}
