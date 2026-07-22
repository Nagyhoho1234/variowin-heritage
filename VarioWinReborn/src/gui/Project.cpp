// VarioWinReborn/src/gui/Project.cpp
#include "Project.hpp"

#include "vw/geometry/polygon_declustering.hpp"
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
