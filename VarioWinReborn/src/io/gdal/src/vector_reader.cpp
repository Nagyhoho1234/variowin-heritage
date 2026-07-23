// VarioWinReborn/src/io/gdal/src/vector_reader.cpp
#include "vw/io/gdal/vector_reader.hpp"

#include <gdal_priv.h>
#include <ogrsf_frmts.h>

#include <mutex>
#include <stdexcept>

namespace vw::io::gdal {

namespace {

void ensureGdalRegistered() {
    static std::once_flag flag;
    std::call_once(flag, []() { GDALAllRegister(); });
}

} // namespace

VectorTable readVectorPoints(const std::string& path) {
    ensureGdalRegistered();

    // X_POSSIBLE_NAMES / Y_POSSIBLE_NAMES: as of GDAL 3.12, the OGR CSV
    // driver's default for these options is empty (confirmed via the
    // driver's GDAL_DMD_OPENOPTIONLIST metadata) -- it does NOT auto-detect
    // plain "X"/"Y" or "Longitude"/"Latitude" columns as point geometry
    // unless told to. Without these, GetGeometryRef() returns null for every
    // feature and readVectorPoints finds zero point features on a CSV like
    // our fixture. Passing them explicitly restores the documented
    // auto-detection behavior this plan relies on.
    //
    // KEEP_GEOM_COLUMNS=NO: the OGR CSV driver's default is YES, which keeps
    // the auto-detected X/Y (or Longitude/Latitude) columns as ordinary
    // attribute fields IN ADDITION TO synthesizing point geometry from them.
    // Without this, readGeoEas's caller (Project::loadVectorFile, which picks
    // the *first* attribute field as the value column) would silently pick
    // up the X coordinate as the "value" for any CSV loaded this way -- a
    // real bug an external review caught before this code was ever run.
    // Other drivers (Shapefile, GeoPackage) ignore all of these options;
    // they're a no-op for them since they don't derive geometry from
    // attribute columns in the first place.
    const char* openOptions[] = {"X_POSSIBLE_NAMES=X,Longitude", "Y_POSSIBLE_NAMES=Y,Latitude",
                                  "KEEP_GEOM_COLUMNS=NO", nullptr};
    GDALDataset* dataset = static_cast<GDALDataset*>(
        GDALOpenEx(path.c_str(), GDAL_OF_VECTOR | GDAL_OF_READONLY, nullptr, openOptions,
                   nullptr));
    if (!dataset) {
        throw std::runtime_error("readVectorPoints: could not open file: " + path);
    }

    OGRLayer* layer = dataset->GetLayer(0);
    if (!layer) {
        GDALClose(dataset);
        throw std::runtime_error("readVectorPoints: no layers in file: " + path);
    }

    VectorTable table;
    OGRFeatureDefn* layerDefn = layer->GetLayerDefn();
    const int fieldCount = layerDefn->GetFieldCount();
    for (int i = 0; i < fieldCount; ++i) {
        table.fieldNames.emplace_back(layerDefn->GetFieldDefn(i)->GetNameRef());
    }

    layer->ResetReading();
    for (OGRFeature* feature = layer->GetNextFeature(); feature != nullptr;
         feature = layer->GetNextFeature()) {
        const OGRGeometry* geometry = feature->GetGeometryRef();
        if (geometry && wkbFlatten(geometry->getGeometryType()) == wkbPoint) {
            const auto* point = geometry->toPoint();
            VectorPoint vp;
            vp.x = point->getX();
            vp.y = point->getY();
            for (int i = 0; i < fieldCount; ++i) {
                if (feature->IsFieldSetAndNotNull(i)) {
                    vp.attributes.emplace_back(table.fieldNames[static_cast<std::size_t>(i)],
                                                feature->GetFieldAsDouble(i));
                }
            }
            table.points.push_back(std::move(vp));
        }
        OGRFeature::DestroyFeature(feature);
    }

    GDALClose(dataset);

    if (table.points.empty()) {
        throw std::runtime_error("readVectorPoints: no point features found in: " + path);
    }
    return table;
}

} // namespace vw::io::gdal
