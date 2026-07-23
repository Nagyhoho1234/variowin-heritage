// VarioWinReborn/tests/test_project.cpp
#include <QtTest>
#include <QSignalSpy>

#include "Project.hpp"
#include "vw/geometry/cell_declustering.hpp"
#include "vw/types/variogram_model.hpp"
#include "vw/variogram/experimental_variogram.hpp"

class TestProject : public QObject {
    Q_OBJECT
private slots:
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
        const bool ok = project.loadGeoEas("fixtures/DOES_NOT_EXIST.DAT", 0, 1, 2, &error);

        QVERIFY(!ok);
        QVERIFY(!project.hasDataset());
        QVERIFY(!error.isEmpty());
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
        QVERIFY(!project.loadVectorFile("fixtures/DOES_NOT_EXIST.csv", &error));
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
};

QTEST_MAIN(TestProject)
#include "test_project.moc"
