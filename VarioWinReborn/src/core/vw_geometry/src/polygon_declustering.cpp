// VarioWinReborn/src/core/vw_geometry/src/polygon_declustering.cpp
#include "vw/geometry/polygon_declustering.hpp"

#include <geos_c.h>

#include <stdexcept>
#include <string>
#include <vector>

namespace vw::geometry {

namespace {

// RAII wrapper so every GEOSGeometry* we create is destroyed exactly once,
// even on early-return/throw. Geometries returned by GEOSGetGeometryN (const,
// owned by their parent collection) must NOT be wrapped here.
class OwnedGeom {
public:
    OwnedGeom(GEOSContextHandle_t ctx, GEOSGeometry* geom) : ctx_(ctx), geom_(geom) {}
    ~OwnedGeom() {
        if (geom_) GEOSGeom_destroy_r(ctx_, geom_);
    }
    OwnedGeom(const OwnedGeom&) = delete;
    OwnedGeom& operator=(const OwnedGeom&) = delete;

    GEOSGeometry* get() const { return geom_; }
    GEOSGeometry* release() {
        GEOSGeometry* g = geom_;
        geom_ = nullptr;
        return g;
    }

private:
    GEOSContextHandle_t ctx_;
    GEOSGeometry* geom_;
};

// Non-throwing: GEOS calls this as a plain C callback and does not expect an
// exception to propagate back through its own (C++-implemented) internals.
// Every GEOS call in declusterPolygon is explicitly null/return-code checked
// in C++ afterward instead of relying on this handler to raise anything --
// this only exists so GEOS has *some* handler installed (required) and so
// its message text is available for the explicit error checks to include.
thread_local std::string g_lastGeosError;

void geosErrorHandler(const char* message, void*) {
    g_lastGeosError = message ? message : "(no message)";
}

[[noreturn]] void throwGeosError(const std::string& context) {
    throw std::runtime_error("declusterPolygon: " + context +
                              (g_lastGeosError.empty() ? "" : (" (" + g_lastGeosError + ")")));
}

} // namespace

std::vector<double> declusterPolygon(const Dataset& dataset) {
    const auto& points = dataset.points();
    const std::size_t n = points.size();
    if (n < 3) {
        throw std::runtime_error("declusterPolygon: need at least 3 points");
    }

    GEOSContextHandle_t ctx = GEOS_init_r();
    GEOSContext_setErrorMessageHandler_r(ctx, geosErrorHandler, nullptr);
    g_lastGeosError.clear();

    std::vector<double> weights(n, 0.0);
    // Declared outside the try block (not just inside it) so the catch
    // block below can still destroy whichever site points were created
    // before an exception was thrown -- a vector of null pointers is a safe
    // starting state either way.
    std::vector<GEOSGeometry*> sitePoints(n, nullptr);

    try {
        for (std::size_t i = 0; i < n; ++i) {
            GEOSCoordSequence* seq = GEOSCoordSeq_create_r(ctx, 1, 2);
            if (!seq) throwGeosError("failed to create coordinate sequence");
            GEOSCoordSeq_setXY_r(ctx, seq, 0, points[i].x, points[i].y);
            sitePoints[i] = GEOSGeom_createPoint_r(ctx, seq); // takes ownership of seq on success only
            if (!sitePoints[i]) {
                // On failure, createPoint did NOT take ownership of seq -- free it
                // ourselves before throwing, or it leaks.
                GEOSCoordSeq_destroy_r(ctx, seq);
                throwGeosError("failed to create point geometry");
            }
        }

        // GEOSGeom_createCollection_r takes ownership of each element geometry
        // in the array, so clone the sites first -- the originals are still
        // needed below for the per-cell GEOSCovers_r checks.
        std::vector<GEOSGeometry*> siteCopiesForCollection(n, nullptr);
        GEOSGeometry* collection = nullptr;
        try {
            for (std::size_t i = 0; i < n; ++i) {
                siteCopiesForCollection[i] = GEOSGeom_clone_r(ctx, sitePoints[i]);
                if (!siteCopiesForCollection[i]) throwGeosError("failed to clone a site point");
            }
            collection = GEOSGeom_createCollection_r(ctx, GEOS_MULTIPOINT,
                                                       siteCopiesForCollection.data(),
                                                       static_cast<unsigned int>(n));
            if (!collection) throwGeosError("failed to build the site MultiPoint");
        } catch (...) {
            // GEOSGeom_createCollection_r only takes ownership of the clones on
            // success. On any failure above -- a clone failing partway through,
            // or the collection call itself failing -- destroy whichever clones
            // were already created so they don't leak.
            for (GEOSGeometry* clone : siteCopiesForCollection) {
                if (clone) GEOSGeom_destroy_r(ctx, clone);
            }
            throw;
        }
        OwnedGeom multiPoint(ctx, collection);

        OwnedGeom hull(ctx, GEOSConvexHull_r(ctx, multiPoint.get()));
        if (!hull.get()) throwGeosError("failed to compute the convex hull");

        // No env passed -- GEOS auto-pads the diagram's extent. The hull clip
        // happens explicitly below via GEOSIntersection_r, not via this call.
        OwnedGeom voronoi(ctx, GEOSVoronoiDiagram_r(ctx, multiPoint.get(), nullptr, 0.0, 0));
        if (!voronoi.get()) throwGeosError("GEOS returned a null Voronoi diagram");

        const int numCells = GEOSGetNumGeometries_r(ctx, voronoi.get());
        std::vector<double> areas(n, -1.0);

        for (std::size_t i = 0; i < n; ++i) {
            bool found = false;
            for (int c = 0; c < numCells; ++c) {
                const GEOSGeometry* cell = GEOSGetGeometryN_r(ctx, voronoi.get(), c);
                const char covers = GEOSCovers_r(ctx, cell, sitePoints[i]);
                if (covers == 2) throwGeosError("GEOSCovers_r failed");
                if (covers == 1) {
                    OwnedGeom clipped(ctx, GEOSIntersection_r(ctx, cell, hull.get()));
                    if (!clipped.get()) throwGeosError("failed to clip a Voronoi cell to the hull");
                    double area = 0.0;
                    if (GEOSArea_r(ctx, clipped.get(), &area) == 0) {
                        throwGeosError("failed to measure a clipped cell's area");
                    }
                    areas[i] = area;
                    found = true;
                    break;
                }
            }
            if (!found) {
                throw std::runtime_error(
                    "declusterPolygon: could not match a Voronoi cell to point " +
                    std::to_string(i) + " -- likely duplicate/degenerate input coordinates");
            }
        }

        for (auto*& p : sitePoints) {
            GEOSGeom_destroy_r(ctx, p);
            p = nullptr;
        }

        double sumAreas = 0.0;
        for (double a : areas) sumAreas += a;
        if (sumAreas <= 0.0) {
            throw std::runtime_error("declusterPolygon: total Voronoi cell area is non-positive");
        }

        for (std::size_t i = 0; i < n; ++i) {
            weights[i] = (areas[i] / sumAreas) * static_cast<double>(n);
        }
    } catch (...) {
        // GEOS_finish_r frees the context, not any still-live geometries --
        // on this path sitePoints[] weren't destroyed yet (that only happens
        // on the success path above), so free them here too.
        for (std::size_t i = 0; i < sitePoints.size(); ++i) {
            if (sitePoints[i]) GEOSGeom_destroy_r(ctx, sitePoints[i]);
        }
        GEOS_finish_r(ctx);
        throw;
    }

    GEOS_finish_r(ctx);
    return weights;
}

} // namespace vw::geometry
