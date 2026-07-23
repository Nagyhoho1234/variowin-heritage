// VarioWinReborn/src/gui/Project.cpp
#include "Project.hpp"

#include "vw/geometry/polygon_declustering.hpp"
#include "vw/io/gdal/vector_reader.hpp"
#include "vw/io/legacy/geoeas_reader.hpp"

Project::Project(QObject* parent) : QObject(parent) {}

bool Project::loadGeoEas(const QString& path, int xColumn, int yColumn, int valueColumn,
                          QString* errorMessage) {
    vw::io::GeoEasTable table;
    try {
        table = vw::io::readGeoEas(path.toStdString());
    } catch (const std::exception& e) {
        if (errorMessage) {
            *errorMessage = QString::fromStdString(e.what());
        }
        return false;
    }

    std::vector<vw::DataPoint> points;
    points.reserve(table.rows.size());
    for (const auto& row : table.rows) {
        points.push_back(vw::DataPoint{
            row[static_cast<std::size_t>(xColumn)],
            row[static_cast<std::size_t>(yColumn)],
            {row[static_cast<std::size_t>(valueColumn)]},
            1.0});
    }

    dataset_ = vw::Dataset({table.variableNames[static_cast<std::size_t>(valueColumn)]}, points);
    datasetSourceKind_ = DatasetSourceKind::GeoEas;
    datasetSourcePath_ = path;
    geoEasXColumn_ = xColumn;
    geoEasYColumn_ = yColumn;
    geoEasValueColumn_ = valueColumn;
    declusterMethod_ = DeclusterMethod::None;
    lastCellDeclusterParams_.reset();
    lastComputeParams_.reset();
    declusterResult_.reset();
    variogram_.reset();

    emit datasetChanged();
    emit declusterChanged();
    emit variogramChanged();
    return true;
}

bool Project::loadVectorFile(const QString& path, QString* errorMessage) {
    vw::io::gdal::VectorTable table;
    try {
        table = vw::io::gdal::readVectorPoints(path.toStdString());
    } catch (const std::exception& e) {
        if (errorMessage) {
            *errorMessage = QString::fromStdString(e.what());
        }
        return false;
    }

    if (table.points.empty() || table.points[0].attributes.empty()) {
        if (errorMessage) {
            *errorMessage = "No usable attribute field found to use as the value column.";
        }
        return false;
    }

    const std::string valueFieldName = table.points[0].attributes[0].first;
    std::vector<vw::DataPoint> points;
    points.reserve(table.points.size());
    for (const auto& p : table.points) {
        // If this point's field was null/unset (not present in its
        // attributes), skip the point entirely rather than fabricating a
        // 0.0 -- a real zero is indistinguishable from missing data
        // downstream, and would silently corrupt the variogram.
        bool found = false;
        double value = 0.0;
        for (const auto& [name, v] : p.attributes) {
            if (name == valueFieldName) {
                value = v;
                found = true;
                break;
            }
        }
        if (!found) {
            continue;
        }
        points.push_back(vw::DataPoint{p.x, p.y, {value}, 1.0});
    }

    if (points.empty()) {
        if (errorMessage) {
            *errorMessage = "No points had a value for field \"" +
                             QString::fromStdString(valueFieldName) + "\".";
        }
        return false;
    }

    dataset_ = vw::Dataset({valueFieldName}, points);
    datasetSourceKind_ = DatasetSourceKind::Vector;
    datasetSourcePath_ = path;
    declusterMethod_ = DeclusterMethod::None;
    lastCellDeclusterParams_.reset();
    lastComputeParams_.reset();
    declusterResult_.reset();
    variogram_.reset();

    emit datasetChanged();
    emit declusterChanged();
    emit variogramChanged();
    return true;
}

bool Project::declusterCell(const vw::geometry::CellDeclusterParams& params) {
    if (!dataset_) {
        return false;
    }

    auto result = vw::geometry::declusterCell(*dataset_, 0, params);
    dataset_->setWeights(result.weights);
    declusterResult_ = std::move(result);
    declusterMethod_ = DeclusterMethod::Cell;
    lastCellDeclusterParams_ = params;
    lastComputeParams_.reset();
    variogram_.reset();

    emit datasetChanged();
    emit declusterChanged();
    emit variogramChanged();
    return true;
}

bool Project::declusterPolygon() {
    if (!dataset_) {
        return false;
    }

    std::vector<double> weights;
    try {
        weights = vw::geometry::declusterPolygon(*dataset_);
    } catch (const std::exception&) {
        return false;
    }

    dataset_->setWeights(weights);
    declusterResult_.reset(); // cell-specific result is now stale/inapplicable
    declusterMethod_ = DeclusterMethod::Polygonal;
    lastCellDeclusterParams_.reset();
    lastComputeParams_.reset();
    variogram_.reset();

    emit datasetChanged();
    emit declusterChanged();
    emit variogramChanged();
    return true;
}

bool Project::computeVariogram(const vw::variogram::ComputeParams& params) {
    if (!dataset_) {
        return false;
    }

    variogram_ = vw::variogram::computeExperimentalVariogram(*dataset_, 0, params);
    lastComputeParams_ = params;
    emit variogramChanged();
    return true;
}

void Project::setModel(const vw::VariogramModel& model) {
    model_ = model;
    emit modelChanged();
}

QStringList peekGeoEasVariableNames(const QString& path, QString* errorMessage) {
    try {
        auto table = vw::io::readGeoEas(path.toStdString());
        QStringList names;
        names.reserve(static_cast<int>(table.variableNames.size()));
        for (const auto& name : table.variableNames) {
            names.push_back(QString::fromStdString(name));
        }
        return names;
    } catch (const std::exception& e) {
        if (errorMessage) {
            *errorMessage = QString::fromStdString(e.what());
        }
        return {};
    }
}
