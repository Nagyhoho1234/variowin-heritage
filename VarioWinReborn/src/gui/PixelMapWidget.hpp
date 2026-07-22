// VarioWinReborn/src/gui/PixelMapWidget.hpp
#pragma once

#include <QImage>
#include <QWidget>

namespace vw { class Grid2D; }

class PixelMapWidget : public QWidget {
    Q_OBJECT

public:
    explicit PixelMapWidget(QWidget* parent = nullptr);

    // Does not take ownership; the pointer must outlive calls to
    // renderToImage()/paintEvent() until a different grid (or nullptr) is set.
    void setGrid(const vw::Grid2D* grid);

    // Builds a color-mapped image directly from the grid data (min -> blue,
    // max -> red, ignoring Grid2D::blankValue() cells), one pixel per grid
    // cell, row 0 = north (max Y) at the top -- flipped from Grid2D's
    // iy=0-is-ymin storage convention to match on-screen "north up" display.
    // Returns a null (0x0) image if no grid is set.
    QImage renderToImage() const;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    const vw::Grid2D* grid_ = nullptr;
};
