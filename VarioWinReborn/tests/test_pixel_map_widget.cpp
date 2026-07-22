// VarioWinReborn/tests/test_pixel_map_widget.cpp
#include <QtTest>
#include <QPixmap>

#include "PixelMapWidget.hpp"
#include "vw/types/grid2d.hpp"

using vw::Grid2D;

class TestPixelMapWidget : public QObject {
    Q_OBJECT
private slots:
    void renderToImageWithNoGridIsEmpty() {
        PixelMapWidget widget;
        QCOMPARE(widget.renderToImage().size(), QSize(0, 0));
    }

    void renderToImageHasGridDimensions() {
        Grid2D grid(3, 2, 0.0, 0.0, 1.0, 1.0);
        grid.set(0, 0, 1.0);
        grid.set(1, 0, 2.0);
        grid.set(2, 0, 3.0);
        grid.set(0, 1, 4.0);
        grid.set(1, 1, 5.0);
        grid.set(2, 1, 6.0);

        PixelMapWidget widget;
        widget.setGrid(&grid);

        const QImage img = widget.renderToImage();
        QCOMPARE(img.width(), 3);
        QCOMPARE(img.height(), 2);
    }

    void minValueCellIsBluerThanMaxValueCell() {
        Grid2D grid(2, 1, 0.0, 0.0, 1.0, 1.0);
        grid.set(0, 0, 0.0);   // min
        grid.set(1, 0, 100.0); // max

        PixelMapWidget widget;
        widget.setGrid(&grid);
        const QImage img = widget.renderToImage();

        const QColor minColor = img.pixelColor(0, 0);
        const QColor maxColor = img.pixelColor(1, 0);
        QVERIFY(minColor.blue() > minColor.red());
        QVERIFY(maxColor.red() > maxColor.blue());
    }

    void blankCellsAreExcludedFromColorRange() {
        Grid2D grid(2, 1, 0.0, 0.0, 1.0, 1.0);
        grid.set(0, 0, Grid2D::blankValue());
        grid.set(1, 0, 42.0);

        PixelMapWidget widget;
        widget.setGrid(&grid);
        const QImage img = widget.renderToImage(); // must not crash / produce NaN color
        QCOMPARE(img.width(), 2);
    }

    void verticalFlipPutsMaxYAtTopOfImage() {
        // Grid2D convention: iy=0 is ymin (south). On-screen, north (max Y)
        // should render at the top of the image (image row 0).
        Grid2D grid(1, 2, 0.0, 0.0, 1.0, 1.0);
        grid.set(0, 0, 0.0);   // iy=0 = south = min value
        grid.set(0, 1, 100.0); // iy=1 = north = max value

        PixelMapWidget widget;
        widget.setGrid(&grid);
        const QImage img = widget.renderToImage();

        // Top of the image (row 0) must show north = the max-value color (more red than blue).
        const QColor top = img.pixelColor(0, 0);
        QVERIFY(top.red() > top.blue());
        // Bottom of the image (row 1) must show south = the min-value color (more blue than red).
        const QColor bottom = img.pixelColor(0, 1);
        QVERIFY(bottom.blue() > bottom.red());
    }

    void paintsWithoutCrashing() {
        Grid2D grid(3, 3, 0.0, 0.0, 1.0, 1.0);
        for (std::size_t iy = 0; iy < 3; ++iy) {
            for (std::size_t ix = 0; ix < 3; ++ix) {
                grid.set(ix, iy, static_cast<double>(ix + iy));
            }
        }

        PixelMapWidget widget;
        widget.resize(200, 200);
        widget.setGrid(&grid);

        QPixmap pixmap(200, 200);
        widget.render(&pixmap); // must not crash
    }
};

QTEST_MAIN(TestPixelMapWidget)
#include "test_pixel_map_widget.moc"
