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

// RAII wrapper so GDALClose() runs on every exit path -- including a
// std::bad_alloc thrown from a vector push_back/emplace_back while the
// dataset is still open -- not just the explicit error throws that were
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

// Same rationale as GdalDatasetGuard, for the per-feature OGRFeature* handle.
struct OgrFeatureGuard {
    OGRFeature* feature;
    explicit OgrFeatureGuard(OGRFeature* f) : feature(f) {}
    ~OgrFeatureGuard() {
        if (feature) {
            OGRFeature::DestroyFeature(feature);
        }
    }
    OgrFeatureGuard(const OgrFeatureGuard&) = delete;
    OgrFeatureGuard& operator=(const OgrFeatureGuard&) = delete;
};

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
    //
    // AUTODETECT_TYPE=YES: the OGR CSV driver's default is NO, which means
    // every CSV column -- including a numeric "value" column -- comes back
    // typed as OFTString rather than OFTReal/OFTInteger. Since this file's
    // numeric-type field filter (see below) would otherwise skip an
    // untyped-but-numeric CSV column entirely, this option is required so
    // CSV's numeric columns are recognized as numeric like Shapefile's/
    // GeoPackage's already-typed fields are.
    //
    // Other drivers (Shapefile, GeoPackage) ignore all of these options;
    // they're a no-op for them since they don't derive geometry (or field
    // types) from column content in the first place.
    const char* openOptions[] = {"X_POSSIBLE_NAMES=X,Longitude", "Y_POSSIBLE_NAMES=Y,Latitude",
                                  "KEEP_GEOM_COLUMNS=NO", "AUTODETECT_TYPE=YES", nullptr};
    GDALDataset* dataset = static_cast<GDALDataset*>(
        GDALOpenEx(path.c_str(), GDAL_OF_VECTOR | GDAL_OF_READONLY, nullptr, openOptions,
                   nullptr));
    if (!dataset) {
        throw std::runtime_error("readVectorPoints: could not open file: " + path);
    }

    const GdalDatasetGuard datasetGuard{dataset};

    OGRLayer* layer = dataset->GetLayer(0);
    if (!layer) {
        throw std::runtime_error("readVectorPoints: no layers in file: " + path);
    }

    VectorTable table;
    OGRFeatureDefn* layerDefn = layer->GetLayerDefn();
    const int fieldCount = layerDefn->GetFieldCount();
    // Only numeric field types are kept: a non-numeric field (e.g. a text
    // station-name column) fed through GetFieldAsDouble() would silently
    // return 0.0 with no diagnostic, producing a dataset of fake zeros. Skip
    // non-numeric fields entirely rather than coercing them.
    std::vector<int> numericFieldIndices;
    for (int i = 0; i < fieldCount; ++i) {
        const OGRFieldType fieldType = layerDefn->GetFieldDefn(i)->GetType();
        if (fieldType == OFTReal || fieldType == OFTInteger || fieldType == OFTInteger64) {
            numericFieldIndices.push_back(i);
            table.fieldNames.emplace_back(layerDefn->GetFieldDefn(i)->GetNameRef());
        }
    }

    layer->ResetReading();
    for (OGRFeature* feature = layer->GetNextFeature(); feature != nullptr;
         feature = layer->GetNextFeature()) {
        const OgrFeatureGuard featureGuard{feature};
        const OGRGeometry* geometry = feature->GetGeometryRef();
        if (geometry && wkbFlatten(geometry->getGeometryType()) == wkbPoint) {
            const auto* point = geometry->toPoint();
            VectorPoint vp;
            vp.x = point->getX();
            vp.y = point->getY();
            for (std::size_t idx = 0; idx < numericFieldIndices.size(); ++idx) {
                const int i = numericFieldIndices[idx];
                if (feature->IsFieldSetAndNotNull(i)) {
                    vp.attributes.emplace_back(table.fieldNames[idx], feature->GetFieldAsDouble(i));
                }
            }
            table.points.push_back(std::move(vp));
        }
    }

    if (table.points.empty()) {
        throw std::runtime_error("readVectorPoints: no point features found in: " + path);
    }
    return table;
}

} // namespace vw::io::gdal
