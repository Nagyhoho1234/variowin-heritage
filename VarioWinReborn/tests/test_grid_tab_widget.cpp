// VarioWinReborn/tests/test_grid_tab_widget.cpp
#include <QtTest>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QTemporaryDir>

#include "GridTabWidget.hpp"
#include "PixelMapWidget.hpp"
#include "Project.hpp"
#include "vw/types/variogram_model.hpp"

class TestGridTabWidget : public QObject {
    Q_OBJECT
private slots:
    void loadGridPopulatesLoadedView() {
        Project project;
        GridTabWidget widget(&project);

        widget.loadGrid("fixtures/MODEL.GRD");

        auto* view = widget.findChild<PixelMapWidget*>("loadedGridView");
        QVERIFY(view != nullptr);
        QCOMPARE(view->renderToImage().width(), 17);
        QCOMPARE(view->renderToImage().height(), 17);
    }

    void loadGridFailsGracefullyOnBadPath() {
        Project project;
        GridTabWidget widget(&project);
        QVERIFY(!widget.loadGrid("fixtures/DOES_NOT_EXIST.GRD"));
    }

    void showModelSurfaceRequiresModelFirst() {
        Project project;
        GridTabWidget widget(&project);
        QVERIFY(!widget.showModelSurface());
    }

    void showModelSurfacePopulatesModelView() {
        Project project;
        vw::VariogramModel model;
        model.addStructure(vw::NestedStructure{vw::ModelType::Spherical, 1.0, 50.0, 50.0, 0.0});
        project.setModel(model);

        GridTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("halfExtentSpin")->setValue(100.0);
        widget.findChild<QSpinBox*>("gridSizeSpin")->setValue(21);

        QVERIFY(widget.showModelSurface());

        auto* view = widget.findChild<PixelMapWidget*>("modelGridView");
        QVERIFY(view != nullptr);
        QCOMPARE(view->renderToImage().width(), 21);
    }

    void exportLoadedGridToImageWritesFile() {
        Project project;
        GridTabWidget widget(&project);
        QVERIFY(widget.loadGrid("fixtures/MODEL.GRD"));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("out.png");

        QVERIFY(widget.exportLoadedGridToImage(path));
        QVERIFY(QFile::exists(path));
    }

    void exportModelGridToImageWithoutModelFails() {
        Project project;
        GridTabWidget widget(&project);
        QVERIFY(!widget.exportModelGridToImage("unused.png"));
    }
};

QTEST_MAIN(TestGridTabWidget)
#include "test_grid_tab_widget.moc"
