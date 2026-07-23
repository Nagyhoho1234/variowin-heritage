// VarioWinReborn/src/io/gdal/src/raster_io.cpp
#include "vw/io/gdal/raster_io.hpp"

#include <gdal_priv.h>

#include <mutex>
#include <stdexcept>
#include <vector>

namespace vw::io::gdal {

namespace {

void ensureGdalRegistered() {
    static std::once_flag flag;
    std::call_once(flag, []() { GDALAllRegister(); });
}

// RAII wrapper so GDALClose() runs on every exit path -- including a
// std::bad_alloc thrown from the std::vector<double> buffer allocation while
// the dataset is still open -- not just the explicit error throws that were
// manually calling GDALClose() before.
struct GdalDatasetGuard {
    GDALDataset* dataset;
    // Explicit constructor (rather than relying on aggregate init) because a
    // user-declared deleted copy constructor disqualifies this type as an
    // aggregate under C++20's rules (P1008R1) -- brace-init of an aggregate
    // is not usable here.
    explicit GdalDatasetGuard(GDALDataset* d) : dataset(d) {}
    ~GdalDatasetGuard() {
        if (dataset) {
            GDALClose(dataset);
        }
    }
    GdalDatasetGuard(const GdalDatasetGuard&) = delete;
    GdalDatasetGuard& operator=(const GdalDatasetGuard&) = delete;
};

} // namespace

vw::Grid2D readGeoTiff(const std::string& path) {
    ensureGdalRegistered();

    GDALDataset* dataset =
        static_cast<GDALDataset*>(GDALOpen(path.c_str(), GA_ReadOnly));
    if (!dataset) {
        throw std::runtime_error("readGeoTiff: could not open file: " + path);
    }

    const GdalDatasetGuard datasetGuard{dataset};

    const int nx = dataset->GetRasterXSize();
    const int ny = dataset->GetRasterYSize();
    if (nx < 1 || ny < 1 || dataset->GetRasterCount() < 1) {
        throw std::runtime_error("readGeoTiff: no readable raster band in: " + path);
    }

    double geoTransform[6];
    if (dataset->GetGeoTransform(geoTransform) != CE_None) {
        throw std::runtime_error("readGeoTiff: missing geotransform in: " + path);
    }
    const double pixelWidth = geoTransform[1];
    const double pixelHeight = -geoTransform[5]; // geotransform's [5] is negative for north-up
    // Corner (geotransform origin) -> Grid2D's cell-center convention:
    // half-pixel inward, and Grid2D's ymin is the SOUTH edge's row center,
    // while the geotransform origin is the NORTH edge -- flip needed on read.
    const double xmin = geoTransform[0] + pixelWidth / 2.0;
    const double ymax = geoTransform[3] - pixelHeight / 2.0; // center of the top row

    GDALRasterBand* band = dataset->GetRasterBand(1);
    int hasNoData = 0;
    const double noData = band->GetNoDataValue(&hasNoData);

    std::vector<double> buffer(static_cast<std::size_t>(nx) * static_cast<std::size_t>(ny));
    const CPLErr err = band->RasterIO(GF_Read, 0, 0, nx, ny, buffer.data(), nx, ny, GDT_Float64,
                                       0, 0);
    if (err != CE_None) {
        throw std::runtime_error("readGeoTiff: RasterIO read failed for: " + path);
    }

    const double ymin = ymax - static_cast<double>(ny - 1) * pixelHeight;
    vw::Grid2D grid(static_cast<std::size_t>(nx), static_cast<std::size_t>(ny), xmin, ymin,
                     pixelWidth, pixelHeight);

    for (int row = 0; row < ny; ++row) {
        // GDAL row 0 = north (top); Grid2D iy=0 = south -- flip.
        const std::size_t iy = static_cast<std::size_t>(ny - 1 - row);
        for (int col = 0; col < nx; ++col) {
            const double value = buffer[static_cast<std::size_t>(row) * nx + col];
            if (hasNoData && value == noData) {
                continue; // leave at Grid2D's default blankValue()
            }
            grid.set(static_cast<std::size_t>(col), iy, value);
        }
    }

    return grid;
}

void writeGeoTiff(const std::string& path, const vw::Grid2D& grid) {
    ensureGdalRegistered();

    GDALDriver* driver = GetGDALDriverManager()->GetDriverByName("GTiff");
    if (!driver) {
        throw std::runtime_error("writeGeoTiff: GTiff driver unavailable");
    }

    const int nx = static_cast<int>(grid.nx());
    const int ny = static_cast<int>(grid.ny());
    GDALDataset* dataset =
        driver->Create(path.c_str(), nx, ny, 1, GDT_Float64, nullptr);
    if (!dataset) {
        throw std::runtime_error("writeGeoTiff: could not create file: " + path);
    }

    const GdalDatasetGuard datasetGuard{dataset};

    // Grid2D's cell-center convention -> geotransform's upper-left-CORNER
    // convention: half-pixel outward, and geotransform origin is the NORTH
    // edge while Grid2D's ymin is the south row's center -- flip on write.
    const double originX = grid.xmin() - grid.xsize() / 2.0;
    const double topRowCenterY = grid.ymin() + static_cast<double>(grid.ny() - 1) * grid.ysize();
    const double originY = topRowCenterY + grid.ysize() / 2.0;

    const double geoTransform[6] = {originX, grid.xsize(), 0.0,
                                     originY, 0.0,          -grid.ysize()};
    dataset->SetGeoTransform(const_cast<double*>(geoTransform));

    GDALRasterBand* band = dataset->GetRasterBand(1);
    band->SetNoDataValue(vw::Grid2D::blankValue());

    std::vector<double> buffer(static_cast<std::size_t>(nx) * static_cast<std::size_t>(ny));
    for (int row = 0; row < ny; ++row) {
        const std::size_t iy = static_cast<std::size_t>(ny - 1 - row); // north-to-south write order
        for (int col = 0; col < nx; ++col) {
            buffer[static_cast<std::size_t>(row) * nx + col] =
                grid.at(static_cast<std::size_t>(col), iy);
        }
    }

    const CPLErr err = band->RasterIO(GF_Write, 0, 0, nx, ny, buffer.data(), nx, ny, GDT_Float64,
                                       0, 0);
    if (err != CE_None) {
        throw std::runtime_error("writeGeoTiff: RasterIO write failed for: " + path);
    }
}

} // namespace vw::io::gdal
