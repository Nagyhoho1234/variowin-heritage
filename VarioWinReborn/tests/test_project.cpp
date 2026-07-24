// VarioWinReborn/tests/test_project.cpp
#include <QtTest>
#include <QSignalSpy>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <cmath>

#include "Project.hpp"
#include "vw/geometry/cell_declustering.hpp"
#include "vw/transform/data_transform.hpp"
#include "vw/types/variogram_model.hpp"
#include "vw/variogram/experimental_variogram.hpp"

class TestProject : public QObject {
    Q_OBJECT
private slots:
    void saveAndReloadRoundTripsThreeDModelFields() {
        Project project;
        vw::VariogramModel model;
        vw::NestedStructure s{vw::ModelType::Spherical, 3.0, 100.0, 50.0, 20.0};
        s.rangeVert = 65.0;
        s.ang2 = 12.5;
        s.ang3 = 40.0;
        model.addStructure(s);
        project.setModel(model);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("session_3d_model.vwproj");
        QVERIFY(project.saveToFile(path));

        Project reloaded;
        QVERIFY(reloaded.loadFromFile(path));
        QVERIFY(reloaded.hasModel());
        const auto& reloadedStructure = reloaded.model()->structures()[0];
        QCOMPARE(reloadedStructure.rangeVert, 65.0);
        QCOMPARE(reloadedStructure.ang2, 12.5);
        QCOMPARE(reloadedStructure.ang3, 40.0);
    }

    void loadFromFileDefaultsThreeDModelFieldsWhenKeysAreAbsent() {
        QJsonObject root;
        root["formatVersion"] = 1;

        QJsonObject structureObj;
        structureObj["type"] = "spherical";
        structureObj["sill"] = 3.0;
        structureObj["rangeMajor"] = 100.0;
        structureObj["rangeMinor"] = 50.0;
        structureObj["angleDeg"] = 20.0;
        // rangeVert/ang2/ang3 deliberately omitted -- simulates a pre-Phase-2 file.

        QJsonObject modelObj;
        modelObj["nugget"] = 0.5;
        QJsonArray structures;
        structures.append(structureObj);
        modelObj["structures"] = structures;
        root["model"] = modelObj;

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("pre_phase2_model.vwproj");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        file.write(QJsonDocument(root).toJson());
        file.close();

        Project project;
        QVERIFY(project.loadFromFile(path));
        QVERIFY(project.hasModel());
        const auto& structure = project.model()->structures()[0];
        QCOMPARE(structure.rangeVert, 100.0); // defaults to rangeMajor, same as NestedStructure's own default
        QCOMPARE(structure.ang2, 0.0);
        QCOMPARE(structure.ang3, 0.0);
    }

    void saveAndReloadRoundTripsDirectionDipDeg() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));
        vw::variogram::ComputeParams params;
        params.lagSpacing = 50.0;
        params.numLags = 5;
        vw::variogram::DirectionalParams dp{0.0, 22.5};
        dp.dipDeg = 15.0;
        params.directions = {dp};
        QVERIFY(project.computeVariogram(params));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("session_dip.vwproj");
        QVERIFY(project.saveToFile(path));

        Project reloaded;
        QVERIFY(reloaded.loadFromFile(path));
        QVERIFY(reloaded.lastComputeParams());
        QVERIFY(reloaded.lastComputeParams()->directions[0].dipDeg.has_value());
        QCOMPARE(reloaded.lastComputeParams()->directions[0].dipDeg.value(), 15.0);
    }

    void loadFromFileLeavesDipDegUnsetWhenKeyIsAbsent() {
        QJsonObject dirObj;
        dirObj["directionDeg"] = 45.0;
        dirObj["angleToleranceDeg"] = 10.0;
        // dipDeg deliberately omitted -- simulates a pre-Phase-2 file (or a
        // genuinely 2D direction saved by this plan's own code).

        QJsonObject variogramObj;
        variogramObj["lagSpacing"] = 50.0;
        variogramObj["lagTolerance"] = -1.0;
        variogramObj["numLags"] = 5;
        QJsonArray dirs;
        dirs.append(dirObj);
        variogramObj["directions"] = dirs;

        QJsonObject datasetObj;
        datasetObj["sourcePath"] = QString("fixtures/GOSSAN.DAT");
        datasetObj["loader"] = "geoeas";
        QJsonObject cols;
        cols["x"] = 1;
        cols["y"] = 2;
        cols["value"] = 5;
        datasetObj["geoEasColumns"] = cols;

        QJsonObject root;
        root["formatVersion"] = 1;
        root["dataset"] = datasetObj;
        root["variogram"] = variogramObj;

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("pre_phase2_dip.vwproj");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        file.write(QJsonDocument(root).toJson());
        file.close();

        Project project;
        QVERIFY(project.loadFromFile(path));
        QVERIFY(project.lastComputeParams());
        QVERIFY(!project.lastComputeParams()->directions[0].dipDeg.has_value());
    }

    void saveAndReloadRoundTripsAnisotropyZ() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));
        vw::geometry::CellDeclusterParams params;
        params.numCellSizes = 5;
        params.minCellSize = 2.0;
        params.maxCellSize = 8.0;
        params.numOffsets = 2;
        params.anisotropyZ = 4.0;
        QVERIFY(project.declusterCell(params));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("session_anisoz.vwproj");
        QVERIFY(project.saveToFile(path));

        Project reloaded;
        QVERIFY(reloaded.loadFromFile(path));
        QVERIFY(reloaded.lastCellDeclusterParams());
        QCOMPARE(reloaded.lastCellDeclusterParams()->anisotropyZ, 4.0);
    }

    void loadFromFileDefaultsAnisotropyZWhenKeyIsAbsent() {
        QJsonObject cellObj;
        cellObj["numCellSizes"] = 5;
        cellObj["minCellSize"] = 2.0;
        cellObj["maxCellSize"] = 8.0;
        cellObj["numOffsets"] = 2;
        cellObj["anisotropyY"] = 1.0;
        cellObj["minimize"] = true;
        // anisotropyZ deliberately omitted -- simulates a pre-Phase-2 file.

        QJsonObject declusterObj;
        declusterObj["method"] = "cell";
        declusterObj["cellParams"] = cellObj;

        QJsonObject datasetObj;
        datasetObj["sourcePath"] = QString("fixtures/GOSSAN.DAT");
        datasetObj["loader"] = "geoeas";
        QJsonObject cols;
        cols["x"] = 1;
        cols["y"] = 2;
        cols["value"] = 5;
        datasetObj["geoEasColumns"] = cols;

        QJsonObject root;
        root["formatVersion"] = 1;
        root["dataset"] = datasetObj;
        root["decluster"] = declusterObj;

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("pre_phase2_anisoz.vwproj");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        file.write(QJsonDocument(root).toJson());
        file.close();

        Project project;
        QVERIFY(project.loadFromFile(path));
        QVERIFY(project.lastCellDeclusterParams());
        QCOMPARE(project.lastCellDeclusterParams()->anisotropyZ, 1.0);
    }

    void startsEmpty() {
        Project project;
        QVERIFY(!project.hasDataset());
        QVERIFY(!project.hasDeclusterResult());
        QVERIFY(!project.hasVariogram());
    }

    void loadGeoEasPopulatesDatasetAndEmitsSignal() {
        Project project;
        QSignalSpy spy(&project, &Project::datasetChanged);

        // GOSSAN.DAT columns: 0=sample,1=easting,2=northing,3=elevation,4=length,5=gold,6=silver
        const bool ok = project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5);

        QVERIFY(ok);
        QVERIFY(project.hasDataset());
        QCOMPARE(project.dataset()->pointCount(), std::size_t(546));
        QCOMPARE(spy.count(), 1);
    }

    void loadGeoEasFailsGracefullyOnBadPath() {
        Project project;
        QString error;
        const bool ok = project.loadGeoEas("fixtures/DOES_NOT_EXIST.DAT", 0, 1, 2, -1, &error);

        QVERIFY(!ok);
        QVERIFY(!project.hasDataset());
        QVERIFY(!error.isEmpty());
    }

    void loadGeoEasWithZColumnMarksDatasetAs3D() {
        Project project;
        // GOSSAN.DAT columns: sample(0), easting(1), northing(2),
        // elevation(3), length(4), gold(5), silver(6) -- elevation is a
        // real column already present in this fixture, giving a genuine
        // ground-truth Z source rather than a synthetic one.
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));
        QVERIFY(project.dataset()->is3D());
        QCOMPARE(project.geoEasZColumn(), 3);
        QVERIFY(qAbs(project.dataset()->points()[0].z.value() - 458.7) < 1e-9);
    }

    void loadGeoEasWithoutZColumnStaysDefaultUnchanged2D() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        QVERIFY(!project.dataset()->is3D());
        QCOMPARE(project.geoEasZColumn(), -1);
    }

    void saveAndReloadPreservesZColumnSelection() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("session_3d.vwproj");
        QVERIFY(project.saveToFile(path));

        Project reloaded;
        QVERIFY(reloaded.loadFromFile(path));
        QVERIFY(reloaded.dataset()->is3D());
        QCOMPARE(reloaded.geoEasZColumn(), 3);
    }

    // Regression test for the reviewer finding on Task 2 of the 3D Core plan:
    // saveToFile() now always writes a "z" key into geoEasColumns (the
    // chosen Z column, or -1 if none), so every save/reload test in this
    // file exercises loadFromFile()'s cols.value("z").toInt(-1) read with
    // the key actually PRESENT. That default-applying read exists
    // specifically to load .vwproj files saved by an OLDER version of this
    // app, before "z" was ever written -- a case none of those tests can
    // reach because they all go through saveToFile(). Hand-build a
    // .vwproj-shaped JSON whose geoEasColumns has x/y/value but genuinely NO
    // "z" key (not "z": -1, not "z": null -- the key itself absent) to
    // simulate a real pre-3D-plan file and prove the default path loads it
    // as a 2D dataset.
    void loadFromFileDefaultsToNoZColumnWhenZKeyIsAbsent() {
        QJsonObject root;
        root["formatVersion"] = 1;

        QJsonObject cols;
        // GOSSAN.DAT columns: easting(1), northing(2), gold(5) -- matches
        // the x/y/value columns used elsewhere in this file. "z" deliberately
        // omitted.
        cols["x"] = 1;
        cols["y"] = 2;
        cols["value"] = 5;

        QJsonObject datasetObj;
        datasetObj["sourcePath"] = QString("fixtures/GOSSAN.DAT");
        datasetObj["loader"] = "geoeas";
        datasetObj["geoEasColumns"] = cols;
        root["dataset"] = datasetObj;

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString projectPath = dir.filePath("pre_3d.vwproj");
        QFile file(projectPath);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        file.write(QJsonDocument(root).toJson());
        file.close();

        Project project;
        QString error;
        const bool ok = project.loadFromFile(projectPath, &error);

        QVERIFY(ok);
        QVERIFY(error.isEmpty());
        QVERIFY(project.hasDataset());
        QVERIFY(!project.dataset()->is3D());
        QCOMPARE(project.geoEasZColumn(), -1);
    }

    void declusterRequiresDatasetFirst() {
        Project project;
        vw::geometry::CellDeclusterParams params;
        QVERIFY(!project.declusterCell(params));
        QVERIFY(!project.hasDeclusterResult());
    }

    void declusterCellPopulatesResultAndEmitsSignal() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        QSignalSpy spy(&project, &Project::declusterChanged);
        vw::geometry::CellDeclusterParams params;
        params.numCellSizes = 3;
        params.minCellSize = 50.0;
        params.maxCellSize = 500.0;
        params.numOffsets = 2;

        const bool ok = project.declusterCell(params);

        QVERIFY(ok);
        QVERIFY(project.hasDeclusterResult());
        QCOMPARE(project.declusterResult()->weights.size(), std::size_t(546));
        QCOMPARE(spy.count(), 1);
    }

    void declusterPolygonRequiresDatasetFirst() {
        Project project;
        QVERIFY(!project.declusterPolygon());
    }

    void declusterPolygonAppliesWeightsAndEmitsSignal() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        QSignalSpy spy(&project, &Project::declusterChanged);
        const bool ok = project.declusterPolygon();

        QVERIFY(ok);
        QCOMPARE(spy.count(), 1);
        // Weights were actually applied to the dataset (not left at the
        // default 1.0 for every point) -- at least one weight should differ
        // from another, since GOSSAN.DAT's 546 points are not on a perfect
        // symmetric lattice.
        const auto& pts = project.dataset()->points();
        QVERIFY(pts[0].weight != pts[1].weight);
    }

    void computeVariogramRequiresDatasetFirst() {
        Project project;
        vw::variogram::ComputeParams params;
        QVERIFY(!project.computeVariogram(params));
        QVERIFY(!project.hasVariogram());
    }

    void computeVariogramPopulatesResultAndEmitsSignal() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        QSignalSpy spy(&project, &Project::variogramChanged);
        vw::variogram::ComputeParams params;
        params.lagSpacing = 300.0;
        params.numLags = 5;
        params.directions = {vw::variogram::DirectionalParams{0.0, 22.5}};

        const bool ok = project.computeVariogram(params);

        QVERIFY(ok);
        QVERIFY(project.hasVariogram());
        QCOMPARE(project.variogram()->directions().size(), std::size_t(1));
        QCOMPARE(spy.count(), 1);
    }

    // Regression test for the fable review finding on Task 3 of the 3D Core
    // plan: a 3D dataset is loadable via Task 2's Z-column picker one task
    // before any 3D-aware direction-picker UI exists. Today's Variogram tab
    // always builds 2D-only DirectionalParams (no dipDeg set), so computing
    // against a 3D dataset now throws std::invalid_argument deep inside
    // computeExperimentalVariogram. Project::computeVariogram must catch
    // that and fail cleanly (return false) instead of letting it propagate
    // and crash the app. No try/catch of our own here -- an uncaught throw
    // must fail this test via QtTest's own uncaught-exception handling.
    void computeVariogramReturnsFalseInsteadOfThrowingFor3DDatasetWith2DOnlyDirections() {
        Project project;
        // GOSSAN.DAT columns: sample(0), easting(1), northing(2),
        // elevation(3), length(4), gold(5), silver(6) -- elevation(3) as Z
        // gives a genuine 3D dataset.
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5, 3));
        QVERIFY(project.dataset()->is3D());

        vw::variogram::ComputeParams params;
        params.lagSpacing = 300.0;
        params.numLags = 5;
        // Exactly what today's VariogramTabWidget builds: no dipDeg set.
        params.directions = {vw::variogram::DirectionalParams{0.0, 22.5}};

        const bool ok = project.computeVariogram(params);

        QVERIFY(!ok);
        QVERIFY(!project.hasVariogram());
    }

    void loadingNewDatasetInvalidatesDownstreamResults() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 300.0;
        vparams.numLags = 5;
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5}};
        QVERIFY(project.computeVariogram(vparams));
        QVERIFY(project.hasVariogram());

        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 6)); // reload, different value column
        QVERIFY(!project.hasVariogram()); // stale result must be cleared
    }

    void peekReturnsVariableNamesWithoutLoadingData() {
        auto names = peekGeoEasVariableNames("fixtures/GOSSAN.DAT");
        QCOMPARE(names.size(), 7);
        QCOMPARE(names[0], QString("sample"));
    }

    void loadVectorFileLoadsCsvPoints() {
        Project project;
        const bool ok = project.loadVectorFile("fixtures/points.csv");
        QVERIFY(ok);
        QVERIFY(project.hasDataset());
        QCOMPARE(project.dataset()->pointCount(), std::size_t(4));
        // The loaded variable must be "value", not the X coordinate --
        // regression coverage for the KEEP_GEOM_COLUMNS bug caught in review.
        QCOMPARE(QString::fromStdString(project.dataset()->variableNames()[0]), QString("value"));
        QVERIFY(qAbs(project.dataset()->points()[0].values[0] - 10.5) < 1e-9);
    }

    void loadVectorFileFailsGracefullyOnBadPath() {
        Project project;
        QString error;
        QVERIFY(!project.loadVectorFile("fixtures/DOES_NOT_EXIST.csv", QString(), &error));
        QVERIFY(!error.isEmpty());
    }

    void loadVectorFileFailsWhenMultipleNumericFieldsAndNoneChosen() {
        Project project;
        QString error;
        QVERIFY(!project.loadVectorFile("fixtures/points_multi_value.csv", QString(), &error));
        QVERIFY(!project.hasDataset());
        QVERIFY(error.contains("2"));
        QVERIFY(error.contains("numeric field"));
    }

    void loadVectorFileLoadsExplicitlyChosenFieldAmongMultiple() {
        Project project;
        QVERIFY(project.loadVectorFile("fixtures/points_multi_value.csv", "silver"));

        QVERIFY(project.hasDataset());
        QCOMPARE(project.dataset()->pointCount(), std::size_t(4));
        QCOMPARE(QString::fromStdString(project.dataset()->variableNames()[0]), QString("silver"));
        QVERIFY(qAbs(project.dataset()->points()[0].values[0] - 5.5) < 1e-9);
        QCOMPARE(project.vectorValueField(), QString("silver"));
    }

    void loadVectorFileFailsOnUnknownFieldName() {
        Project project;
        QString error;
        QVERIFY(!project.loadVectorFile("fixtures/points_multi_value.csv", "platinum", &error));
        QVERIFY(!project.hasDataset());
        QVERIFY(error.contains("platinum"));
    }

    void loadVectorFileSingleFieldStillAutoSelectsWithoutAChoice() {
        // Unchanged behavior for the common case: a file with exactly one
        // numeric field loads immediately with no valueField needed.
        Project project;
        QVERIFY(project.loadVectorFile("fixtures/points.csv"));
        QCOMPARE(project.vectorValueField(), QString("value"));
    }

    void peekVectorFieldNamesListsAllNumericFieldsInOrder() {
        auto names = peekVectorFieldNames("fixtures/points_multi_value.csv");
        QCOMPARE(names.size(), 2);
        QCOMPARE(names[0], QString("gold"));
        QCOMPARE(names[1], QString("silver"));
    }

    void peekVectorFieldNamesFailsGracefullyOnBadPath() {
        QString error;
        auto names = peekVectorFieldNames("fixtures/DOES_NOT_EXIST.csv", &error);
        QVERIFY(names.isEmpty());
        QVERIFY(!error.isEmpty());
    }

    void startsWithNoModel() {
        Project project;
        QVERIFY(!project.hasModel());
    }

    void setModelStoresItAndEmitsSignal() {
        Project project;
        QSignalSpy spy(&project, &Project::modelChanged);

        vw::VariogramModel model;
        model.setNugget(0.5);
        model.addStructure(vw::NestedStructure{vw::ModelType::Spherical, 2.0, 100.0, 100.0, 0.0});
        project.setModel(model);

        QVERIFY(project.hasModel());
        QCOMPARE(project.model()->nugget(), 0.5);
        QCOMPARE(project.model()->structures().size(), std::size_t(1));
        QCOMPARE(spy.count(), 1);
    }

    void tracksGeoEasSourceRecipeAfterLoad() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        QCOMPARE(project.datasetSourceKind(), Project::DatasetSourceKind::GeoEas);
        QCOMPARE(project.datasetSourcePath(), QString("fixtures/GOSSAN.DAT"));
        QCOMPARE(project.geoEasXColumn(), 1);
        QCOMPARE(project.geoEasYColumn(), 2);
        QCOMPARE(project.geoEasValueColumn(), 5);
    }

    void tracksVectorSourceRecipeAfterLoad() {
        Project project;
        QVERIFY(project.loadVectorFile("fixtures/points.csv"));

        QCOMPARE(project.datasetSourceKind(), Project::DatasetSourceKind::Vector);
        QCOMPARE(project.datasetSourcePath(), QString("fixtures/points.csv"));
    }

    void tracksCellDeclusterRecipeAfterDecluster() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        vw::geometry::CellDeclusterParams params;
        params.numCellSizes = 3;
        params.minCellSize = 50.0;
        params.maxCellSize = 500.0;
        params.numOffsets = 2;
        QVERIFY(project.declusterCell(params));

        QCOMPARE(project.declusterMethod(), Project::DeclusterMethod::Cell);
        const auto* recorded = project.lastCellDeclusterParams();
        QVERIFY(recorded != nullptr);
        QCOMPARE(recorded->numCellSizes, 3);
        QCOMPARE(recorded->minCellSize, 50.0);
        QCOMPARE(recorded->maxCellSize, 500.0);
        QCOMPARE(recorded->numOffsets, 2);
    }

    void tracksPolygonalDeclusterRecipeAfterDecluster() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        QVERIFY(project.declusterPolygon());

        QCOMPARE(project.declusterMethod(), Project::DeclusterMethod::Polygonal);
        QVERIFY(project.lastCellDeclusterParams() == nullptr);
    }

    void tracksComputeParamsAfterVariogramCompute() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        vw::variogram::ComputeParams params;
        params.lagSpacing = 300.0;
        params.numLags = 5;
        params.directions = {vw::variogram::DirectionalParams{0.0, 22.5}};
        QVERIFY(project.computeVariogram(params));

        const auto* recorded = project.lastComputeParams();
        QVERIFY(recorded != nullptr);
        QCOMPARE(recorded->lagSpacing, 300.0);
        QCOMPARE(recorded->numLags, 5);
        QCOMPARE(recorded->directions.size(), std::size_t(1));
        QCOMPARE(recorded->directions[0].directionDeg, 0.0);
    }

    void reloadingDatasetResetsRecipeState() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        QVERIFY(project.declusterPolygon());
        vw::variogram::ComputeParams params;
        params.lagSpacing = 300.0;
        params.numLags = 5;
        params.directions = {vw::variogram::DirectionalParams{0.0, 22.5}};
        QVERIFY(project.computeVariogram(params));

        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 6)); // reload, different value column

        QCOMPARE(project.declusterMethod(), Project::DeclusterMethod::None);
        QVERIFY(project.lastCellDeclusterParams() == nullptr);
        QVERIFY(project.lastComputeParams() == nullptr);
    }

    void saveAndLoadRoundTripsAFullSession() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        vw::geometry::CellDeclusterParams cellParams;
        cellParams.numCellSizes = 3;
        cellParams.minCellSize = 50.0;
        cellParams.maxCellSize = 500.0;
        cellParams.numOffsets = 2;
        QVERIFY(project.declusterCell(cellParams));

        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 300.0;
        vparams.numLags = 5;
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5},
                               vw::variogram::DirectionalParams{90.0, 22.5}};
        QVERIFY(project.computeVariogram(vparams));

        vw::VariogramModel model;
        model.setNugget(0.4);
        model.addStructure(vw::NestedStructure{vw::ModelType::Spherical, 2.0, 800.0, 400.0, 30.0});
        project.setModel(model);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("session.vwproj");
        QString saveError;
        QVERIFY(project.saveToFile(path, &saveError));
        QVERIFY(saveError.isEmpty());

        Project reloaded;
        QString loadError;
        QVERIFY(reloaded.loadFromFile(path, &loadError));
        QVERIFY(loadError.isEmpty());

        QVERIFY(reloaded.hasDataset());
        QCOMPARE(reloaded.dataset()->pointCount(), project.dataset()->pointCount());
        QCOMPARE(reloaded.datasetSourceKind(), Project::DatasetSourceKind::GeoEas);
        QCOMPARE(reloaded.geoEasValueColumn(), 5);

        QCOMPARE(reloaded.declusterMethod(), Project::DeclusterMethod::Cell);
        QVERIFY(reloaded.hasDeclusterResult());

        QVERIFY(reloaded.hasVariogram());
        QCOMPARE(reloaded.variogram()->directions().size(), std::size_t(2));

        QVERIFY(reloaded.hasModel());
        QCOMPARE(reloaded.model()->nugget(), 0.4);
        QCOMPARE(reloaded.model()->structures().size(), std::size_t(1));
        QCOMPARE(reloaded.model()->structures()[0].sill, 2.0);
        QCOMPARE(reloaded.model()->structures()[0].rangeMajor, 800.0);
        QCOMPARE(reloaded.model()->structures()[0].rangeMinor, 400.0);
        QCOMPARE(reloaded.model()->structures()[0].angleDeg, 30.0);
    }

    void saveAndLoadRoundTripsVectorAndPolygonalPath() {
        Project project;
        QVERIFY(project.loadVectorFile("fixtures/points.csv"));
        QVERIFY(project.declusterPolygon());

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("vector_session.vwproj");
        QVERIFY(project.saveToFile(path));

        Project reloaded;
        QVERIFY(reloaded.loadFromFile(path));

        QCOMPARE(reloaded.datasetSourceKind(), Project::DatasetSourceKind::Vector);
        QCOMPARE(reloaded.declusterMethod(), Project::DeclusterMethod::Polygonal);
        QVERIFY(!reloaded.hasVariogram());
        QVERIFY(!reloaded.hasModel());
    }

    void loadFromFileFailsGracefullyWhenOriginalDataIsMissing() {
        Project project;
        QVERIFY(project.loadVectorFile("fixtures/points.csv"));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString dataCopyPath = dir.filePath("points_copy.csv");
        QVERIFY(QFile::copy("fixtures/points.csv", dataCopyPath));

        Project toSave;
        QVERIFY(toSave.loadVectorFile(dataCopyPath));
        const QString projectPath = dir.filePath("session.vwproj");
        QVERIFY(toSave.saveToFile(projectPath));

        QVERIFY(QFile::remove(dataCopyPath)); // simulate the data file having moved/been deleted

        Project reloaded;
        QString error;
        QVERIFY(!reloaded.loadFromFile(projectPath, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!reloaded.hasDataset());
    }

    void saveAndReloadPreservesVectorValueFieldChoice() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        Project toSave;
        QVERIFY(toSave.loadVectorFile("fixtures/points_multi_value.csv", "silver"));
        const QString projectPath = dir.filePath("multi_value_session.vwproj");
        QVERIFY(toSave.saveToFile(projectPath));

        Project reloaded;
        QString error;
        QVERIFY(reloaded.loadFromFile(projectPath, &error));
        QVERIFY(error.isEmpty());
        QCOMPARE(reloaded.vectorValueField(), QString("silver"));
        QVERIFY(qAbs(reloaded.dataset()->points()[0].values[0] - 5.5) < 1e-9);
    }

    void loadFromFileFailsGracefullyOnMalformedJson() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("bad.vwproj");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{ this is not valid json");
        file.close();

        Project project;
        QString error;
        QVERIFY(!project.loadFromFile(path, &error));
        QVERIFY(!error.isEmpty());
    }

    void loadFromFileFailsGracefullyOnMissingProjectFile() {
        Project project;
        QString error;
        QVERIFY(!project.loadFromFile("fixtures/DOES_NOT_EXIST.vwproj", &error));
        QVERIFY(!error.isEmpty());
    }

    // Regression test for the reviewer finding on Task 3: loadFromFile()
    // replays a saved recipe through Project's own mutating methods
    // (dataset, then decluster, then variogram, then model), and a later
    // stage can throw (e.g. vw::variogram::computeExperimentalVariogram
    // internally sizes std::vector buffers from ComputeParams::numLags --
    // casting a corrupt/negative numLags to std::size_t yields an enormous
    // buffer size, and the vector constructor throws std::length_error).
    // Before the fix, that exception propagated straight out of
    // loadFromFile() uncaught. Hand-build a .vwproj whose dataset section is
    // valid (so the dataset-load stage succeeds and mutates Project) but
    // whose variogram section is degenerate, to exercise exactly that
    // partial-replay failure path.
    void loadFromFileCatchesExceptionDuringVariogramReplayInsteadOfCrashing() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString dataCopyPath = dir.filePath("points_copy.csv");
        QVERIFY(QFile::copy("fixtures/points.csv", dataCopyPath));

        QJsonObject root;
        root["formatVersion"] = 1;

        QJsonObject datasetObj;
        datasetObj["sourcePath"] = dataCopyPath;
        datasetObj["loader"] = "vector";
        root["dataset"] = datasetObj;

        QJsonObject variogramObj;
        variogramObj["lagSpacing"] = 1.0;
        variogramObj["lagTolerance"] = -1.0;
        variogramObj["numLags"] = -1; // degenerate: casts to a huge std::size_t downstream
        QJsonArray dirs;
        QJsonObject dir0;
        dir0["directionDeg"] = 0.0;
        dir0["angleToleranceDeg"] = 22.5;
        dirs.append(dir0);
        variogramObj["directions"] = dirs;
        root["variogram"] = variogramObj;

        const QString projectPath = dir.filePath("corrupt.vwproj");
        QFile file(projectPath);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        file.write(QJsonDocument(root).toJson());
        file.close();

        Project project;
        QString error;
        const bool ok = project.loadFromFile(projectPath, &error);

        // Must return false with a descriptive error, not throw out of this
        // call (an uncaught exception here would abort the test process
        // instead of reaching these assertions at all).
        QVERIFY(!ok);
        QVERIFY(!error.isEmpty());

        // Documents the partial-mutation behavior the fix accepts rather
        // than hides: the dataset stage ran (and succeeded) before the
        // variogram stage failed, so Project is left with a dataset loaded
        // even though loadFromFile() overall reports failure -- this is
        // exactly why callers (MainWindow::openProject()) must always
        // refresh their tabs after a loadFromFile() call, not only on
        // success.
        QVERIFY(project.hasDataset());
        QVERIFY(!project.hasVariogram());
    }

    void appliesLogTransformInPlaceAndTracksRecipe() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        const double originalFirstValue = project.dataset()->points()[0].values[0];

        QSignalSpy datasetSpy(&project, &Project::datasetChanged);
        QVERIFY(project.applyTransform(vw::transform::TransformKind::Log, 0.0));
        QCOMPARE(datasetSpy.count(), 1);

        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::Log);
        QCOMPARE(project.dataTransformLogShift(), 0.0);
        QVERIFY(std::abs(project.dataset()->points()[0].values[0] - std::log(originalFirstValue)) <
                1e-9);
    }

    void logTransformGuardFailureLeavesDatasetUntouched() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        const double originalFirstValue = project.dataset()->points()[0].values[0];

        QString error;
        QVERIFY(!project.applyTransform(vw::transform::TransformKind::Log, -1000.0, &error));
        QVERIFY(!error.isEmpty());
        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::None);
        QCOMPARE(project.dataset()->points()[0].values[0], originalFirstValue);
    }

    void switchingTransformsAlwaysRederivesFromOriginalValues() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        const double originalFirstValue = project.dataset()->points()[0].values[0];

        QVERIFY(project.applyTransform(vw::transform::TransformKind::Log, 0.0));
        QVERIFY(project.applyTransform(vw::transform::TransformKind::None));
        QCOMPARE(project.dataset()->points()[0].values[0], originalFirstValue);

        QVERIFY(project.applyTransform(vw::transform::TransformKind::NormalScore));
        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::NormalScore);
        QVERIFY(!project.normalScoreLookupTable().empty());

        // Re-deriving Log from originalValues_, NOT from the NormalScore-
        // transformed values sitting in the dataset a moment ago.
        QVERIFY(project.applyTransform(vw::transform::TransformKind::Log, 0.0));
        QVERIFY(std::abs(project.dataset()->points()[0].values[0] - std::log(originalFirstValue)) <
                1e-9);
    }

    void redeclusteringResetsDataTransform() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        const double originalFirstValue = project.dataset()->points()[0].values[0];

        QVERIFY(project.applyTransform(vw::transform::TransformKind::NormalScore));
        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::NormalScore);
        // Sanity check that the transform actually changed the value in
        // place, so the restoration assertion below is meaningful and not
        // vacuously true.
        QVERIFY(project.dataset()->points()[0].values[0] != originalFirstValue);

        QVERIFY(project.declusterPolygon());

        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::None);
        QVERIFY(project.normalScoreLookupTable().empty());
        // Not just the state flag: the dataset's VALUES must actually be
        // restored to their original untransformed state, not left holding
        // stale normal-score output under a flag that merely says "None".
        QCOMPARE(project.dataset()->points()[0].values[0], originalFirstValue);
    }

    // Regression test for the reviewer finding on Task 2: applyTransform's
    // NormalScore branch called vw::transform::applyNormalScoreTransform
    // unguarded, while the adjacent Log branch already wrapped its call in a
    // try/catch. applyNormalScoreTransform throws std::invalid_argument if
    // any point's weight is <= 0 -- reachable in principle from
    // declusterPolygon's per-point weight formula (weights[i] = (areas[i] /
    // sumAreas) * n), which is only guarded in aggregate (sumAreas <= 0)
    // and not per-point, so one point landing on a degenerate zero-area
    // clipped Voronoi cell could produce weights[i] == 0.0 for that point
    // alone. Before the fix, that exception propagated straight out of
    // applyTransform() uncaught -- exactly the failure class Plan 12's
    // loadFromFile() fix addressed for a different call site.
    //
    // A genuine end-to-end trigger (real GOSSAN.DAT/points.csv coordinates
    // run through the real declusterPolygon Voronoi/GEOS pipeline) was tried
    // first, per this fix's review guidance, by direct experiment: sweeping
    // points collinear on a convex-hull edge at shrinking offsets to squeeze
    // one point's clipped-cell area toward zero. The area does shrink
    // continuously with the offset, but GEOS's own robustness/precision
    // guard (a TopologyException on near-duplicate input coordinates) always
    // triggers first, well before the computed area underflows to an exact
    // 0.0 -- so no real coordinate set was found that reaches weights[i] ==
    // 0.0 without GEOS itself already refusing the input. That makes a
    // geometry-driven trigger numerically unreliable (GEOS-version/platform
    // dependent) for a deterministic regression test, so this test instead
    // uses the friend-only access documented on Project (see
    // Project::TestProject) to set one point's weight to exactly 0.0
    // directly -- exercising precisely the same applyNormalScoreTransform
    // throw path, just without depending on luck to reach it via geometry.
    void normalScoreGuardFailureLeavesDatasetUntouched() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        const double originalFirstValue = project.dataset()->points()[0].values[0];

        // Engineer the degenerate weight applyNormalScoreTransform rejects.
        project.dataset_->points()[0].weight = 0.0;

        QString error;
        QVERIFY(!project.applyTransform(vw::transform::TransformKind::NormalScore, 0.0, &error));
        QVERIFY(!error.isEmpty());

        // Must return false cleanly (not throw out of this call -- an
        // uncaught exception here would abort the test process instead of
        // reaching these assertions at all), and leave Project's
        // dataset/transform state untouched.
        QCOMPARE(project.dataTransform(), vw::transform::TransformKind::None);
        QVERIFY(project.normalScoreLookupTable().empty());
        QCOMPARE(project.dataset()->points()[0].values[0], originalFirstValue);
    }

    void applyTransformFailsWithoutADataset() {
        Project project;
        QVERIFY(!project.applyTransform(vw::transform::TransformKind::Log, 0.0));
    }

    void saveAndLoadRoundTripsDataTransform() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        QVERIFY(project.applyTransform(vw::transform::TransformKind::Log, 2.5));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("transform_session.vwproj");
        QVERIFY(project.saveToFile(path));

        Project reloaded;
        QVERIFY(reloaded.loadFromFile(path));

        QCOMPARE(reloaded.dataTransform(), vw::transform::TransformKind::Log);
        QCOMPARE(reloaded.dataTransformLogShift(), 2.5);
        QCOMPARE(reloaded.dataset()->points()[0].values[0], project.dataset()->points()[0].values[0]);
    }

    void saveAndLoadOmitsTransformSectionWhenNoneApplied() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("no_transform_session.vwproj");
        QVERIFY(project.saveToFile(path));

        Project reloaded;
        QVERIFY(reloaded.loadFromFile(path));
        QCOMPARE(reloaded.dataTransform(), vw::transform::TransformKind::None);
    }
};

QTEST_MAIN(TestProject)
#include "test_project.moc"
