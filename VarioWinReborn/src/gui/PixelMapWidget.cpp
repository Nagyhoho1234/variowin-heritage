// VarioWinReborn/src/gui/PixelMapWidget.cpp
#include "PixelMapWidget.hpp"

#include "vw/types/grid2d.hpp"

#include <QPainter>
#include <algorithm>
#include <limits>

PixelMapWidget::PixelMapWidget(QWidget* parent) : QWidget(parent) {
    setMinimumSize(200, 200);
}

void PixelMapWidget::setGrid(const vw::Grid2D* grid) {
    grid_ = grid;
    update();
}

QImage PixelMapWidget::renderToImage() const {
    if (!grid_ || grid_->nx() == 0 || grid_->ny() == 0) {
        return {};
    }

    double vmin = std::numeric_limits<double>::max();
    double vmax = std::numeric_limits<double>::lowest();
    for (std::size_t iy = 0; iy < grid_->ny(); ++iy) {
        for (std::size_t ix = 0; ix < grid_->nx(); ++ix) {
            const double v = grid_->at(ix, iy);
            if (v == vw::Grid2D::blankValue()) {
                continue;
            }
            vmin = std::min(vmin, v);
            vmax = std::max(vmax, v);
        }
    }

    QImage image(static_cast<int>(grid_->nx()), static_cast<int>(grid_->ny()),
                 QImage::Format_RGB32);
    image.fill(Qt::lightGray); // default for all-blank grids or blank cells

    const double range = (vmax > vmin) ? (vmax - vmin) : 1.0;
    for (std::size_t iy = 0; iy < grid_->ny(); ++iy) {
        // Flip vertically: Grid2D's iy=0 is ymin (south); image row 0 is the
        // top of the on-screen display, which should show north (max Y).
        const int imageRow = static_cast<int>(grid_->ny() - 1 - iy);
        for (std::size_t ix = 0; ix < grid_->nx(); ++ix) {
            const double v = grid_->at(ix, iy);
            if (v == vw::Grid2D::blankValue()) {
                continue;
            }
            const double t = std::clamp((v - vmin) / range, 0.0, 1.0);
            const int red = static_cast<int>(t * 255.0);
            const int blue = static_cast<int>((1.0 - t) * 255.0);
            image.setPixelColor(static_cast<int>(ix), imageRow, QColor(red, 0, blue));
        }
    }

    return image;
}

void PixelMapWidget::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), Qt::white);

    const QImage image = renderToImage();
    if (image.isNull()) {
        return;
    }

    const QImage scaled = image.scaled(size(), Qt::KeepAspectRatio, Qt::FastTransformation);
    const int x = (width() - scaled.width()) / 2;
    const int y = (height() - scaled.height()) / 2;
    painter.drawImage(x, y, scaled);
}
