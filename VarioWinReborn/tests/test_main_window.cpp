// VarioWinReborn/tests/test_main_window.cpp
#include <QtTest>
#include <QTabWidget>
#include "MainWindow.hpp"

class TestMainWindow : public QObject {
    Q_OBJECT
private slots:
    void hasExpectedTitle() {
        MainWindow window;
        QCOMPARE(window.windowTitle(), QString("VarioWin Reborn"));
    }

    void hasCentralTabWidget() {
        MainWindow window;
        auto* tabs = window.findChild<QTabWidget*>("mainTabWidget");
        QVERIFY(tabs != nullptr);
        QCOMPARE(window.centralWidget(), static_cast<QWidget*>(tabs));
    }
};

QTEST_MAIN(TestMainWindow)
#include "test_main_window.moc"
