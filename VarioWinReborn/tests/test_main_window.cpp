// VarioWinReborn/tests/test_main_window.cpp
#include <QtTest>
#include <QAction>
#include <QTabWidget>
#include "DataTabWidget.hpp"
#include "GridTabWidget.hpp"
#include "MainWindow.hpp"
#include "VariogramTabWidget.hpp"

class TestMainWindow : public QObject {
    Q_OBJECT
private slots:
    void hasExpectedTitle() {
        MainWindow window;
        QCOMPARE(window.windowTitle(), QString("VarioWin Reborn"));
    }

    void hasFourTabsWithCorrectEnabledState() {
        MainWindow window;
        auto* tabs = window.findChild<QTabWidget*>("mainTabWidget");
        QVERIFY(tabs != nullptr);
        QCOMPARE(tabs->count(), 4);
        QCOMPARE(tabs->tabText(0), QString("Data"));
        QCOMPARE(tabs->tabText(1), QString("Variogram"));
        QVERIFY(tabs->isTabEnabled(0));
        QVERIFY(tabs->isTabEnabled(1));
        QVERIFY(tabs->isTabEnabled(2));
        QVERIFY(tabs->isTabEnabled(3));
    }

    void firstTwoTabsAreTheRealWidgets() {
        MainWindow window;
        auto* tabs = window.findChild<QTabWidget*>("mainTabWidget");
        QVERIFY(qobject_cast<DataTabWidget*>(tabs->widget(0)) != nullptr);
        QVERIFY(qobject_cast<VariogramTabWidget*>(tabs->widget(1)) != nullptr);
        QVERIFY(qobject_cast<GridTabWidget*>(tabs->widget(3)) != nullptr);
    }

    void hasSaveAndOpenProjectToolbarActions() {
        MainWindow window;
        auto* saveAction = window.findChild<QAction*>("saveProjectAction");
        auto* openAction = window.findChild<QAction*>("openProjectAction");
        QVERIFY(saveAction != nullptr);
        QVERIFY(openAction != nullptr);
        QCOMPARE(saveAction->text(), QString("Save Project..."));
        QCOMPARE(openAction->text(), QString("Open Project..."));
    }
};

QTEST_MAIN(TestMainWindow)
#include "test_main_window.moc"
