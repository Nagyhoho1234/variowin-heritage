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

    void exportLoadedGridToGeoTiffWritesRealFile() {
        Project project;
        GridTabWidget widget(&project);
        QVERIFY(widget.loadGrid("fixtures/MODEL.GRD"));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("out.tif");

        QVERIFY(widget.exportLoadedGridToImage(path));
        QVERIFY(QFile::exists(path));
    }

    void exportModelGridToImageWithoutModelFails() {
        Project project;
        GridTabWidget widget(&project);
        QVERIFY(!widget.exportModelGridToImage("unused.png"));
    }

    void computeExperimentalSurfaceRequiresDatasetFirst() {
        Project project;
        GridTabWidget widget(&project);
        QVERIFY(!widget.computeExperimentalSurface());
    }

    void computeExperimentalSurfacePopulatesView() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        GridTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("experimentalHalfExtentSpin")->setValue(500.0);
        widget.findChild<QSpinBox*>("experimentalGridSizeSpin")->setValue(11);

        QVERIFY(widget.computeExperimentalSurface());

        auto* view = widget.findChild<PixelMapWidget*>("experimentalGridView");
        QVERIFY(view != nullptr);
        QCOMPARE(view->renderToImage().width(), 11);
    }

    void exportExperimentalGridToImageWithoutComputingFails() {
        Project project;
        GridTabWidget widget(&project);
        QVERIFY(!widget.exportExperimentalGridToImage("unused.png"));
    }

    void experimentalSurfaceClearsWhenDatasetChangesUpstream() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        GridTabWidget widget(&project);
        QVERIFY(widget.computeExperimentalSurface());
        auto* view = widget.findChild<PixelMapWidget*>("experimentalGridView");
        QVERIFY(view->renderToImage().width() > 0);

        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 6));

        QCOMPARE(view->renderToImage().width(), 0);
    }

    void modelSurfaceClearsWhenModelChanges() {
        Project project;
        vw::VariogramModel model;
        model.addStructure(vw::NestedStructure{vw::ModelType::Spherical, 1.0, 50.0, 50.0, 0.0});
        project.setModel(model);

        GridTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("halfExtentSpin")->setValue(100.0);
        widget.findChild<QSpinBox*>("gridSizeSpin")->setValue(11);
        QVERIFY(widget.showModelSurface());
        auto* view = widget.findChild<PixelMapWidget*>("modelGridView");
        QVERIFY(view->renderToImage().width() > 0);

        vw::VariogramModel model2;
        model2.addStructure(vw::NestedStructure{vw::ModelType::Spherical, 2.0, 60.0, 60.0, 0.0});
        project.setModel(model2);

        QCOMPARE(view->renderToImage().width(), 0);
    }
};

QTEST_MAIN(TestGridTabWidget)
#include "test_grid_tab_widget.moc"
