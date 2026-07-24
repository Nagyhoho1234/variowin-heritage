// VarioWinReborn/src/gui/Project.cpp
#include "Project.hpp"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

#include <algorithm>
#include <stdexcept>

#include "vw/geometry/polygon_declustering.hpp"
#include "vw/io/gdal/vector_reader.hpp"
#include "vw/io/legacy/geoeas_reader.hpp"

namespace {

constexpr int kProjectFileFormatVersion = 1;

QString modelTypeToString(vw::ModelType type) {
    switch (type) {
        case vw::ModelType::Nugget: return "nugget"; // not expected in structures list
        case vw::ModelType::Spherical: return "spherical";
        case vw::ModelType::Exponential: return "exponential";
        case vw::ModelType::Gaussian: return "gaussian";
        case vw::ModelType::Power: return "power";
    }
    return "spherical";
}

bool modelTypeFromString(const QString& text, vw::ModelType* out) {
    if (text == "nugget") { *out = vw::ModelType::Nugget; return true; }
    if (text == "spherical") { *out = vw::ModelType::Spherical; return true; }
    if (text == "exponential") { *out = vw::ModelType::Exponential; return true; }
    if (text == "gaussian") { *out = vw::ModelType::Gaussian; return true; }
    if (text == "power") { *out = vw::ModelType::Power; return true; }
    return false;
}

QJsonObject structureToJson(const vw::NestedStructure& s) {
    QJsonObject obj;
    obj["type"] = modelTypeToString(s.type);
    obj["sill"] = s.sill;
    obj["rangeMajor"] = s.rangeMajor;
    obj["rangeMinor"] = s.rangeMinor;
    obj["angleDeg"] = s.angleDeg;
    obj["rangeVert"] = s.rangeVert;
    obj["ang2"] = s.ang2;
    obj["ang3"] = s.ang3;
    return obj;
}

QJsonObject directionToJson(const vw::variogram::DirectionalParams& d) {
    QJsonObject obj;
    obj["directionDeg"] = d.directionDeg;
    obj["angleToleranceDeg"] = d.angleToleranceDeg;
    if (d.dipDeg.has_value()) {
        obj["dipDeg"] = d.dipDeg.value();
    }
    return obj;
}

QString transformKindToString(vw::transform::TransformKind kind) {
    switch (kind) {
        case vw::transform::TransformKind::None: return "none";
        case vw::transform::TransformKind::Log: return "log";
        case vw::transform::TransformKind::NormalScore: return "normalScore";
    }
    return "none";
}

bool transformKindFromString(const QString& text, vw::transform::TransformKind* out) {
    if (text == "none") { *out = vw::transform::TransformKind::None; return true; }
    if (text == "log") { *out = vw::transform::TransformKind::Log; return true; }
    if (text == "normalScore") { *out = vw::transform::TransformKind::NormalScore; return true; }
    return false;
}

} // namespace

Project::Project(QObject* parent) : QObject(parent) {}

bool Project::loadGeoEas(const QString& path, int xColumn, int yColumn, int valueColumn,
                          int zColumn, QString* errorMessage) {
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
        vw::DataPoint point;
        point.x = row[static_cast<std::size_t>(xColumn)];
        point.y = row[static_cast<std::size_t>(yColumn)];
        point.values = {row[static_cast<std::size_t>(valueColumn)]};
        point.weight = 1.0;
        if (zColumn >= 0) {
            point.z = row[static_cast<std::size_t>(zColumn)];
        }
        points.push_back(std::move(point));
    }

    dataset_ = vw::Dataset({table.variableNames[static_cast<std::size_t>(valueColumn)]}, points);
    originalValues_.clear();
    originalValues_.reserve(points.size());
    for (const auto& p : points) {
        originalValues_.push_back(p.values[0]);
    }
    dataTransform_ = vw::transform::TransformKind::None;
    dataTransformLogShift_ = 0.0;
    normalScoreLookupTable_.clear();
    datasetSourceKind_ = DatasetSourceKind::GeoEas;
    datasetSourcePath_ = path;
    geoEasXColumn_ = xColumn;
    geoEasYColumn_ = yColumn;
    geoEasValueColumn_ = valueColumn;
    geoEasZColumn_ = zColumn;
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

bool Project::loadVectorFile(const QString& path, const QString& valueField,
                              QString* errorMessage) {
    vw::io::gdal::VectorTable table;
    try {
        table = vw::io::gdal::readVectorPoints(path.toStdString());
    } catch (const std::exception& e) {
        if (errorMessage) {
            *errorMessage = QString::fromStdString(e.what());
        }
        return false;
    }

    if (table.fieldNames.empty()) {
        if (errorMessage) {
            *errorMessage = "No usable numeric attribute field found to use as the value column.";
        }
        return false;
    }

    std::string valueFieldName;
    if (valueField.isEmpty()) {
        // No field specified: auto-select only when there is exactly one
        // numeric field, matching this method's original single-field
        // behavior. With MORE than one, silently picking the first one is
        // exactly the bug this parameter exists to close -- refuse instead
        // and tell the caller to pick one (the GUI does this via
        // peekVectorFieldNames() + an inline picker; see DataTabWidget).
        if (table.fieldNames.size() > 1) {
            if (errorMessage) {
                *errorMessage = QString("File has %1 numeric fields; specify which one to use "
                                         "as the value column.")
                                     .arg(table.fieldNames.size());
            }
            return false;
        }
        valueFieldName = table.fieldNames[0];
    } else {
        valueFieldName = valueField.toStdString();
        const bool exists = std::find(table.fieldNames.begin(), table.fieldNames.end(),
                                       valueFieldName) != table.fieldNames.end();
        if (!exists) {
            if (errorMessage) {
                *errorMessage =
                    "Field \"" + valueField + "\" not found among this file's numeric fields.";
            }
            return false;
        }
    }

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
    originalValues_.clear();
    originalValues_.reserve(points.size());
    for (const auto& p : points) {
        originalValues_.push_back(p.values[0]);
    }
    dataTransform_ = vw::transform::TransformKind::None;
    dataTransformLogShift_ = 0.0;
    normalScoreLookupTable_.clear();
    datasetSourceKind_ = DatasetSourceKind::Vector;
    datasetSourcePath_ = path;
    vectorValueField_ = QString::fromStdString(valueFieldName);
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
    if (dataTransform_ != vw::transform::TransformKind::None) {
        // Declustering just changed each point's weight -- any previously
        // applied transform (normal-score in particular, since it's a
        // function of weight) was derived from the old weights and is now
        // stale. Restore the untransformed values and require an explicit
        // re-apply, matching the design doc's declustering-interaction
        // rationale, rather than silently re-deriving a new result
        // underneath a variogram the user may already be looking at.
        auto& points = dataset_->points();
        for (std::size_t i = 0; i < points.size(); ++i) {
            points[i].values[0] = originalValues_[i];
        }
        dataTransform_ = vw::transform::TransformKind::None;
        dataTransformLogShift_ = 0.0;
        normalScoreLookupTable_.clear();
    }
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
    if (dataTransform_ != vw::transform::TransformKind::None) {
        // Declustering just changed each point's weight -- any previously
        // applied transform (normal-score in particular, since it's a
        // function of weight) was derived from the old weights and is now
        // stale. Restore the untransformed values and require an explicit
        // re-apply, matching the design doc's declustering-interaction
        // rationale, rather than silently re-deriving a new result
        // underneath a variogram the user may already be looking at.
        auto& points = dataset_->points();
        for (std::size_t i = 0; i < points.size(); ++i) {
            points[i].values[0] = originalValues_[i];
        }
        dataTransform_ = vw::transform::TransformKind::None;
        dataTransformLogShift_ = 0.0;
        normalScoreLookupTable_.clear();
    }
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

    // VariogramTabWidget::compute() already blocks a dimensionality mismatch up front (its
    // pre-check compares each direction's dipDeg presence against dataset()->is3D() before
    // ever calling computeVariogram), so in the normal GUI flow this catch should never fire.
    // It stays as a defensive backstop for the project-RELOAD replay path: loadFromFile()
    // calls computeVariogram directly, without going through that widget-side pre-check, so a
    // hand-edited or otherwise malformed .vwproj file (e.g. 3D-dataset directions saved
    // without dipDeg) could still reach computeExperimentalVariogram with a mismatch and
    // trigger the std::invalid_argument it throws in that case. Catch it here so that stays a
    // clean "compute failed" return instead of an uncaught exception crashing the app.
    try {
        variogram_ = vw::variogram::computeExperimentalVariogram(*dataset_, 0, params);
    } catch (const std::invalid_argument&) {
        return false;
    }
    lastComputeParams_ = params;
    emit variogramChanged();
    return true;
}

void Project::setModel(const vw::VariogramModel& model) {
    model_ = model;
    emit modelChanged();
}

bool Project::applyTransform(vw::transform::TransformKind kind, double logShift,
                              QString* errorMessage) {
    if (!dataset_) {
        return false;
    }

    std::vector<double> transformedValues;
    std::vector<vw::transform::NormalScoreLookupEntry> lookupTable;

    switch (kind) {
        case vw::transform::TransformKind::None:
            transformedValues = originalValues_;
            break;
        case vw::transform::TransformKind::Log:
            try {
                transformedValues = vw::transform::applyLogTransform(originalValues_, logShift);
            } catch (const std::exception& e) {
                if (errorMessage) {
                    *errorMessage = QString::fromStdString(e.what());
                }
                return false;
            }
            break;
        case vw::transform::TransformKind::NormalScore: {
            std::vector<double> weights;
            weights.reserve(dataset_->pointCount());
            for (const auto& p : dataset_->points()) {
                weights.push_back(p.weight);
            }
            try {
                transformedValues = vw::transform::applyNormalScoreTransform(originalValues_,
                                                                               weights, &lookupTable);
            } catch (const std::exception& e) {
                if (errorMessage) {
                    *errorMessage = QString::fromStdString(e.what());
                }
                return false;
            }
            break;
        }
    }

    auto& points = dataset_->points();
    for (std::size_t i = 0; i < points.size(); ++i) {
        points[i].values[0] = transformedValues[i];
    }

    dataTransform_ = kind;
    dataTransformLogShift_ = (kind == vw::transform::TransformKind::Log) ? logShift : 0.0;
    normalScoreLookupTable_ = std::move(lookupTable);
    lastComputeParams_.reset();
    variogram_.reset();

    emit datasetChanged();
    emit variogramChanged();
    return true;
}

bool Project::saveToFile(const QString& path, QString* errorMessage) const {
    QJsonObject root;
    root["formatVersion"] = kProjectFileFormatVersion;

    if (datasetSourceKind_ != DatasetSourceKind::None) {
        QJsonObject datasetObj;
        datasetObj["sourcePath"] = datasetSourcePath_;
        if (datasetSourceKind_ == DatasetSourceKind::GeoEas) {
            datasetObj["loader"] = "geoeas";
            QJsonObject cols;
            cols["x"] = geoEasXColumn_;
            cols["y"] = geoEasYColumn_;
            cols["value"] = geoEasValueColumn_;
            cols["z"] = geoEasZColumn_;
            datasetObj["geoEasColumns"] = cols;
        } else {
            datasetObj["loader"] = "vector";
            datasetObj["vectorValueField"] = vectorValueField_;
        }
        root["dataset"] = datasetObj;
    }

    QJsonObject declusterObj;
    if (declusterMethod_ == DeclusterMethod::Cell && lastCellDeclusterParams_) {
        declusterObj["method"] = "cell";
        const auto& p = *lastCellDeclusterParams_;
        QJsonObject cellObj;
        cellObj["numCellSizes"] = p.numCellSizes;
        cellObj["minCellSize"] = p.minCellSize;
        cellObj["maxCellSize"] = p.maxCellSize;
        cellObj["numOffsets"] = p.numOffsets;
        cellObj["anisotropyY"] = p.anisotropyY;
        cellObj["anisotropyZ"] = p.anisotropyZ;
        cellObj["minimize"] = p.minimize;
        declusterObj["cellParams"] = cellObj;
    } else if (declusterMethod_ == DeclusterMethod::Polygonal) {
        declusterObj["method"] = "polygonal";
    } else {
        declusterObj["method"] = "none";
    }
    root["decluster"] = declusterObj;

    if (dataTransform_ != vw::transform::TransformKind::None) {
        QJsonObject transformObj;
        transformObj["kind"] = transformKindToString(dataTransform_);
        if (dataTransform_ == vw::transform::TransformKind::Log) {
            transformObj["logShift"] = dataTransformLogShift_;
        }
        root["transform"] = transformObj;
    }

    if (lastComputeParams_) {
        QJsonObject variogramObj;
        variogramObj["lagSpacing"] = lastComputeParams_->lagSpacing;
        variogramObj["lagTolerance"] = lastComputeParams_->lagTolerance;
        variogramObj["numLags"] = lastComputeParams_->numLags;
        QJsonArray dirs;
        for (const auto& d : lastComputeParams_->directions) {
            dirs.append(directionToJson(d));
        }
        variogramObj["directions"] = dirs;
        root["variogram"] = variogramObj;
    }

    if (model_) {
        QJsonObject modelObj;
        modelObj["nugget"] = model_->nugget();
        QJsonArray structures;
        for (const auto& s : model_->structures()) {
            structures.append(structureToJson(s));
        }
        modelObj["structures"] = structures;
        root["model"] = modelObj;
    }

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (errorMessage) {
            *errorMessage = "Failed to open file for writing: " + path;
        }
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    return true;
}

bool Project::loadFromFile(const QString& path, QString* errorMessage) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (errorMessage) {
            *errorMessage = "Failed to open project file: " + path;
        }
        return false;
    }
    const QByteArray bytes = file.readAll();

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorMessage) {
            *errorMessage = "Malformed project file (" + path + "): " + parseError.errorString();
        }
        return false;
    }
    const QJsonObject root = doc.object();

    if (root.value("formatVersion").toInt(-1) != kProjectFileFormatVersion) {
        if (errorMessage) {
            *errorMessage = "Unsupported project file format version in: " + path;
        }
        return false;
    }

    if (root.contains("dataset")) {
        const QJsonObject datasetObj = root.value("dataset").toObject();
        const QString sourcePath = datasetObj.value("sourcePath").toString();
        const QString loader = datasetObj.value("loader").toString();

        if (!QFile::exists(sourcePath)) {
            if (errorMessage) {
                *errorMessage =
                    "Cannot load project: the original data file was not found at \"" +
                    sourcePath +
                    "\". Move it back to that location, or load the data manually and re-save "
                    "the project, then try again.";
            }
            return false;
        }

        QString loadError;
        bool ok = false;
        if (loader == "geoeas") {
            const QJsonObject cols = datasetObj.value("geoEasColumns").toObject();
            // .toInt(-1): older .vwproj files saved before this plan have no
            // "z" key at all -- default to -1 ("no Z column"), preserving
            // their 2D load exactly.
            ok = loadGeoEas(sourcePath, cols.value("x").toInt(), cols.value("y").toInt(),
                             cols.value("value").toInt(), cols.value("z").toInt(-1), &loadError);
        } else if (loader == "vector") {
            ok = loadVectorFile(sourcePath, datasetObj.value("vectorValueField").toString(),
                                 &loadError);
        } else {
            if (errorMessage) {
                *errorMessage = "Unknown dataset loader \"" + loader + "\" in project file: " + path;
            }
            return false;
        }
        if (!ok) {
            if (errorMessage) {
                *errorMessage = "Failed to reload dataset from \"" + sourcePath + "\": " + loadError;
            }
            return false;
        }
    }

    if (root.contains("decluster")) {
        const QJsonObject declusterObj = root.value("decluster").toObject();
        const QString method = declusterObj.value("method").toString("none");
        if (method == "cell") {
            const QJsonObject cellObj = declusterObj.value("cellParams").toObject();
            vw::geometry::CellDeclusterParams params;
            params.numCellSizes = cellObj.value("numCellSizes").toInt(10);
            params.minCellSize = cellObj.value("minCellSize").toDouble(1.0);
            params.maxCellSize = cellObj.value("maxCellSize").toDouble(10.0);
            params.numOffsets = cellObj.value("numOffsets").toInt(4);
            params.anisotropyY = cellObj.value("anisotropyY").toDouble(1.0);
            params.anisotropyZ = cellObj.value("anisotropyZ").toDouble(1.0);
            params.minimize = cellObj.value("minimize").toBool(true);
            bool ok = false;
            try {
                ok = declusterCell(params);
            } catch (const std::exception& e) {
                if (errorMessage) {
                    *errorMessage = "Failed to replay cell declustering from project file (" +
                                     path + "): " + QString::fromStdString(e.what());
                }
                return false;
            }
            if (!ok) {
                if (errorMessage) {
                    *errorMessage = "Failed to replay cell declustering from project file: " + path;
                }
                return false;
            }
        } else if (method == "polygonal") {
            bool ok = false;
            try {
                ok = declusterPolygon();
            } catch (const std::exception& e) {
                if (errorMessage) {
                    *errorMessage = "Failed to replay polygonal declustering from project file (" +
                                     path + "): " + QString::fromStdString(e.what());
                }
                return false;
            }
            if (!ok) {
                if (errorMessage) {
                    *errorMessage =
                        "Failed to replay polygonal declustering from project file: " + path;
                }
                return false;
            }
        }
    }

    if (root.contains("transform")) {
        const QJsonObject transformObj = root.value("transform").toObject();
        vw::transform::TransformKind kind;
        if (!transformKindFromString(transformObj.value("kind").toString(), &kind)) {
            if (errorMessage) {
                *errorMessage = "Unknown transform kind in project file: " + path;
            }
            return false;
        }
        const double logShift = transformObj.value("logShift").toDouble(0.0);
        QString transformError;
        if (!applyTransform(kind, logShift, &transformError)) {
            if (errorMessage) {
                *errorMessage = "Failed to replay data transform from project file (" + path +
                                 "): " + transformError;
            }
            return false;
        }
    }

    if (root.contains("variogram")) {
        const QJsonObject variogramObj = root.value("variogram").toObject();
        vw::variogram::ComputeParams params;
        params.lagSpacing = variogramObj.value("lagSpacing").toDouble(0.0);
        params.lagTolerance = variogramObj.value("lagTolerance").toDouble(-1.0);
        params.numLags = variogramObj.value("numLags").toInt(10);
        const QJsonArray dirs = variogramObj.value("directions").toArray();
        for (const auto& v : dirs) {
            const QJsonObject d = v.toObject();
            vw::variogram::DirectionalParams dp{d.value("directionDeg").toDouble(0.0),
                                                 d.value("angleToleranceDeg").toDouble(22.5)};
            if (d.contains("dipDeg")) {
                dp.dipDeg = d.value("dipDeg").toDouble();
            }
            params.directions.push_back(dp);
        }
        bool ok = false;
        try {
            ok = computeVariogram(params);
        } catch (const std::exception& e) {
            if (errorMessage) {
                *errorMessage = "Failed to replay variogram computation from project file (" +
                                 path + "): " + QString::fromStdString(e.what());
            }
            return false;
        }
        if (!ok) {
            if (errorMessage) {
                *errorMessage = "Failed to replay variogram computation from project file: " + path;
            }
            return false;
        }
    }

    if (root.contains("model")) {
        const QJsonObject modelObj = root.value("model").toObject();
        vw::VariogramModel model;
        model.setNugget(modelObj.value("nugget").toDouble(0.0));
        const QJsonArray structures = modelObj.value("structures").toArray();
        for (const auto& v : structures) {
            const QJsonObject s = v.toObject();
            vw::ModelType type;
            if (!modelTypeFromString(s.value("type").toString(), &type)) {
                if (errorMessage) {
                    *errorMessage = "Unknown structure type in project file: " + path;
                }
                return false;
            }
            vw::NestedStructure structure;
            structure.type = type;
            structure.sill = s.value("sill").toDouble(0.0);
            structure.rangeMajor = s.value("rangeMajor").toDouble(0.0);
            structure.rangeMinor = s.value("rangeMinor").toDouble(0.0);
            structure.angleDeg = s.value("angleDeg").toDouble(0.0);
            structure.rangeVert = s.value("rangeVert").toDouble(structure.rangeMajor);
            structure.ang2 = s.value("ang2").toDouble(0.0);
            structure.ang3 = s.value("ang3").toDouble(0.0);
            model.addStructure(structure);
        }
        setModel(model);
    }

    return true;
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

QStringList peekVectorFieldNames(const QString& path, QString* errorMessage) {
    try {
        auto table = vw::io::gdal::readVectorPoints(path.toStdString());
        QStringList names;
        names.reserve(static_cast<int>(table.fieldNames.size()));
        for (const auto& name : table.fieldNames) {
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
