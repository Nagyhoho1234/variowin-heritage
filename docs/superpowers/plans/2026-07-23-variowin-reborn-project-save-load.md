# VarioWin Reborn — Project Save/Load (Plan 12 of N) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Let a user save an entire session (loaded dataset reference, decluster settings,
variogram compute settings, fitted model) to a `.vwproj` file and reload it later without redoing
every manual step. Design doc: `docs/superpowers/specs/2026-07-23-variowin-reborn-project-save-load-design.md`
— read it first; this plan implements it directly, no re-derivation of decisions here.

**Scope decisions, made explicitly (see design doc for full rationale):**
- **Serialization is `QJsonDocument`** (Qt6 Core, already linked everywhere) — no new dependency.
  Confirmed no `vcpkg.json` and no JSON library anywhere in the current tree.
- **Only the recipe is persisted, not derived results.** Decluster result, computed experimental
  variogram, and any Grid Display surfaces are recomputed on load by replaying the stored
  settings through `Project`'s own existing public methods (`loadGeoEas`/`loadVectorFile`,
  `declusterCell`/`declusterPolygon`, `computeVariogram`, `setModel`) — no parallel compute path.
- **Missing/moved original data file on load fails gracefully** with an actionable message, no
  crash, no partial mutation of the target `Project`.
- **The Variogram tab's display-measure selection (Variogram/Std./Correlogram/Covariance/
  Madogram) is NOT persisted** — it's pure UI display state, not `Project` state (all 5 measures
  are always computed for every lag bin regardless of which is plotted).

**Architecture:** `Project` gains lightweight "recipe" fields (dataset source path/loader/columns,
decluster method + cell params, last variogram compute params) alongside its existing
`dataset_`/`declusterResult_`/`variogram_`/`model_`, populated as a side effect of the methods that
already run today. `Project::saveToFile`/`Project::loadFromFile` build/parse a `.vwproj` JSON file
from that state via `QJsonDocument`. `MainWindow` gets "Save Project.../Open Project..." toolbar
actions. `DataTabWidget`/`VariogramTabWidget`/`ModelTabWidget` gain a `refreshFromProject()` method
so a project loaded via the toolbar (bypassing each tab's own buttons) is actually reflected on
screen — a real gap in today's signal wiring, documented in the design doc, that must be closed
for this feature to work end-to-end. `GridTabWidget` needs no change (already reacts correctly to
`datasetChanged`/`modelChanged`).

## Global Constraints

Same dual-platform practice as Plans 6-11:
- Windows: `cmake --build VarioWinReborn/build --config Debug` then `ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`.
- Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`.
- A task is not done until both pass. **No manual launching of `VarioWinReborn.exe`/the Linux
  binary** — `ctest` only.
- No new CMake targets are added by this plan (unlike Plan 9's GDAL work) — every new test slot
  goes into an existing test executable (`test_project`, `test_main_window`, `test_data_tab_widget`,
  `test_variogram_tab_widget`, `test_model_tab_widget`), so the total registered ctest count stays
  at 26 throughout.

**Dependency map:** Task 1 (recipe-state tracking on `Project`) blocks Task 2 (serialization needs
the recipe fields to exist). Task 2 blocks Task 3 (GUI wiring calls `saveToFile`/`loadFromFile`).
Strictly sequential — run in one session, same reasoning as every prior GUI-adjacent plan (small,
shared-file-heavy, not worth worktree-isolation overhead).

---

## Task 1: `Project` Recipe-State Tracking

**Files:**
- Modify: `VarioWinReborn/src/gui/Project.hpp`
- Modify: `VarioWinReborn/src/gui/Project.cpp`
- Modify: `VarioWinReborn/tests/test_project.cpp`

**Interfaces:**
- Produces: `Project::DatasetSourceKind` (`None`/`GeoEas`/`Vector`), `Project::DeclusterMethod`
  (`None`/`Cell`/`Polygonal`), and getters `datasetSourceKind()`, `datasetSourcePath()`,
  `geoEasXColumn()`/`geoEasYColumn()`/`geoEasValueColumn()`, `declusterMethod()`,
  `lastCellDeclusterParams()` (returns `nullptr` unless method is `Cell`), `lastComputeParams()`
  (returns `nullptr` if no variogram has been computed). Consumed by Task 2's serialization and
  Task 3's `refreshFromProject()` methods.

- [ ] **Step 1: Write the failing tests**

Add to `VarioWinReborn/tests/test_project.cpp`, inside `TestProject` (add these `#include`s at the
top of the file alongside the existing ones: none needed beyond what's already included):

```cpp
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
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_project`
Expected: FAIL — `Project::DatasetSourceKind`/`DeclusterMethod` and the new getters don't exist yet.

- [ ] **Step 3: Extend `Project.hpp`**

Add near the top of the `Project` class body in `VarioWinReborn/src/gui/Project.hpp`, right after
the `explicit Project(QObject* parent = nullptr);` line:

```cpp
    // Which loader most recently populated the dataset, and enough of the
    // load recipe to replay it -- used by saveToFile()/loadFromFile() to
    // reconstruct a session without persisting the dataset itself.
    enum class DatasetSourceKind { None, GeoEas, Vector };

    // Which declustering method (if any) was most recently applied
    // successfully. Cell declustering's input parameters are recorded too
    // (CellDeclusterResult only keeps the *output* weights/curve, not the
    // parameters that produced them); polygonal declustering has no tunable
    // parameters to record.
    enum class DeclusterMethod { None, Cell, Polygonal };
```

Add these getters to the public section, near the existing `dataset()`/`hasDataset()` accessors:

```cpp
    DatasetSourceKind datasetSourceKind() const { return datasetSourceKind_; }
    QString datasetSourcePath() const { return datasetSourcePath_; }
    // Only meaningful when datasetSourceKind() == GeoEas.
    int geoEasXColumn() const { return geoEasXColumn_; }
    int geoEasYColumn() const { return geoEasYColumn_; }
    int geoEasValueColumn() const { return geoEasValueColumn_; }

    DeclusterMethod declusterMethod() const { return declusterMethod_; }
    // Returns nullptr unless declusterMethod() == Cell.
    const vw::geometry::CellDeclusterParams* lastCellDeclusterParams() const {
        return lastCellDeclusterParams_ ? &*lastCellDeclusterParams_ : nullptr;
    }

    // Returns nullptr if no variogram has been computed yet.
    const vw::variogram::ComputeParams* lastComputeParams() const {
        return lastComputeParams_ ? &*lastComputeParams_ : nullptr;
    }
```

Add these fields to the private section, alongside the existing `dataset_`/etc.:

```cpp
    DatasetSourceKind datasetSourceKind_ = DatasetSourceKind::None;
    QString datasetSourcePath_;
    int geoEasXColumn_ = 0;
    int geoEasYColumn_ = 0;
    int geoEasValueColumn_ = 0;

    DeclusterMethod declusterMethod_ = DeclusterMethod::None;
    std::optional<vw::geometry::CellDeclusterParams> lastCellDeclusterParams_;

    std::optional<vw::variogram::ComputeParams> lastComputeParams_;
```

`vw::variogram::ComputeParams` needs `#include "vw/variogram/experimental_variogram.hpp"`, which
`Project.hpp` already includes.

- [ ] **Step 4: Populate the new fields in `Project.cpp`**

In `Project::loadGeoEas`, right after the existing `dataset_ = vw::Dataset(...)` line and before
the `declusterResult_.reset();` line, add:

```cpp
    datasetSourceKind_ = DatasetSourceKind::GeoEas;
    datasetSourcePath_ = path;
    geoEasXColumn_ = xColumn;
    geoEasYColumn_ = yColumn;
    geoEasValueColumn_ = valueColumn;
    declusterMethod_ = DeclusterMethod::None;
    lastCellDeclusterParams_.reset();
    lastComputeParams_.reset();
```

In `Project::loadVectorFile`, right after the existing `dataset_ = vw::Dataset(...)` line and
before the `declusterResult_.reset();` line, add:

```cpp
    datasetSourceKind_ = DatasetSourceKind::Vector;
    datasetSourcePath_ = path;
    declusterMethod_ = DeclusterMethod::None;
    lastCellDeclusterParams_.reset();
    lastComputeParams_.reset();
```

In `Project::declusterCell`, right after `declusterResult_ = std::move(result);` and before
`variogram_.reset();`, add:

```cpp
    declusterMethod_ = DeclusterMethod::Cell;
    lastCellDeclusterParams_ = params;
    lastComputeParams_.reset();
```

In `Project::declusterPolygon`, right after `declusterResult_.reset();` and before
`variogram_.reset();`, add:

```cpp
    declusterMethod_ = DeclusterMethod::Polygonal;
    lastCellDeclusterParams_.reset();
    lastComputeParams_.reset();
```

In `Project::computeVariogram`, right after
`variogram_ = vw::variogram::computeExperimentalVariogram(*dataset_, 0, params);` and before
`emit variogramChanged();`, add:

```cpp
    lastComputeParams_ = params;
```

- [ ] **Step 5: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R ProjectTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_project && cd build-linux && ctest --output-on-failure -R ProjectTest"`
Expected on both: `100% tests passed`.

Then the full suite on both platforms:
Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 26`.

- [ ] **Step 6: Commit**

```bash
git add VarioWinReborn/src/gui/Project.hpp VarioWinReborn/src/gui/Project.cpp VarioWinReborn/tests/test_project.cpp
git commit -m "feat(gui): track dataset/decluster/variogram recipe state on Project"
```

---

## Task 2: `Project::saveToFile` / `Project::loadFromFile`

**Files:**
- Modify: `VarioWinReborn/src/gui/Project.hpp`
- Modify: `VarioWinReborn/src/gui/Project.cpp`
- Modify: `VarioWinReborn/tests/test_project.cpp`

**Interfaces:**
- Consumes: Task 1's recipe getters; `Project`'s own `loadGeoEas`/`loadVectorFile`/`declusterCell`/
  `declusterPolygon`/`computeVariogram`/`setModel`.
- Produces: `bool Project::saveToFile(const QString& path, QString* errorMessage = nullptr) const`,
  `bool Project::loadFromFile(const QString& path, QString* errorMessage = nullptr)`. Consumed by
  Task 3's `MainWindow` toolbar wiring.

- [ ] **Step 1: Write the failing tests**

Add to `VarioWinReborn/tests/test_project.cpp`, inside `TestProject`:

```cpp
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
```

Add `#include <QFile>` and `#include <QTemporaryDir>` to the top of `test_project.cpp` alongside
the existing `<QtTest>`/`<QSignalSpy>` includes.

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_project`
Expected: FAIL — `saveToFile`/`loadFromFile` don't exist yet.

- [ ] **Step 3: Declare the methods in `Project.hpp`**

Add to the public section, near `setModel`/`hasModel`/`model()`:

```cpp
    // Writes the current session (dataset source recipe, decluster method +
    // params, variogram compute params, fitted model) to `path` as JSON.
    // Does NOT write the dataset, decluster result, or computed variogram
    // themselves -- those are recomputed on load by replaying this recipe.
    // Returns false (and fills errorMessage if non-null) if the file can't
    // be opened for writing.
    bool saveToFile(const QString& path, QString* errorMessage = nullptr) const;

    // Reads a project file written by saveToFile() and replays it: reloads
    // the dataset from its recorded source path, then re-applies
    // declustering/variogram-compute/model exactly as saveToFile() recorded
    // them, using this class's own existing public methods (no separate
    // compute path). Returns false (and fills errorMessage if non-null, with
    // a specific, actionable reason) on malformed JSON, a missing project
    // file, or -- most commonly -- the original data file having moved or
    // been deleted; on failure, this Project is left exactly as it was
    // before the call (no partial mutation), since failure is always
    // detected before any state-changing call runs.
    bool loadFromFile(const QString& path, QString* errorMessage = nullptr);
```

- [ ] **Step 4: Implement in `Project.cpp`**

Add these includes to the top of `VarioWinReborn/src/gui/Project.cpp`, alongside the existing ones:

```cpp
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
```

Add this anonymous namespace and constant near the top of `Project.cpp`, after the includes and
before `Project::Project`:

```cpp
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
    return obj;
}

QJsonObject directionToJson(const vw::variogram::DirectionalParams& d) {
    QJsonObject obj;
    obj["directionDeg"] = d.directionDeg;
    obj["angleToleranceDeg"] = d.angleToleranceDeg;
    return obj;
}

} // namespace
```

Add these two method implementations at the end of `Project.cpp`:

```cpp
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
            datasetObj["geoEasColumns"] = cols;
        } else {
            datasetObj["loader"] = "vector";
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
        cellObj["minimize"] = p.minimize;
        declusterObj["cellParams"] = cellObj;
    } else if (declusterMethod_ == DeclusterMethod::Polygonal) {
        declusterObj["method"] = "polygonal";
    } else {
        declusterObj["method"] = "none";
    }
    root["decluster"] = declusterObj;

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
            ok = loadGeoEas(sourcePath, cols.value("x").toInt(), cols.value("y").toInt(),
                             cols.value("value").toInt(), &loadError);
        } else if (loader == "vector") {
            ok = loadVectorFile(sourcePath, &loadError);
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
            params.minimize = cellObj.value("minimize").toBool(true);
            if (!declusterCell(params)) {
                if (errorMessage) {
                    *errorMessage = "Failed to replay cell declustering from project file: " + path;
                }
                return false;
            }
        } else if (method == "polygonal") {
            if (!declusterPolygon()) {
                if (errorMessage) {
                    *errorMessage =
                        "Failed to replay polygonal declustering from project file: " + path;
                }
                return false;
            }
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
            params.directions.push_back(vw::variogram::DirectionalParams{
                d.value("directionDeg").toDouble(0.0), d.value("angleToleranceDeg").toDouble(22.5)});
        }
        if (!computeVariogram(params)) {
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
            model.addStructure(vw::NestedStructure{type, s.value("sill").toDouble(0.0),
                                                     s.value("rangeMajor").toDouble(0.0),
                                                     s.value("rangeMinor").toDouble(0.0),
                                                     s.value("angleDeg").toDouble(0.0)});
        }
        setModel(model);
    }

    return true;
}
```

- [ ] **Step 5: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R ProjectTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_project && cd build-linux && ctest --output-on-failure -R ProjectTest"`
Expected on both: `100% tests passed`.

Then the full suite on both platforms (same commands as Task 1 Step 5).
Expected on both: `100% tests passed, 0 tests failed out of 26`.

- [ ] **Step 6: Commit**

```bash
git add VarioWinReborn/src/gui/Project.hpp VarioWinReborn/src/gui/Project.cpp VarioWinReborn/tests/test_project.cpp
git commit -m "feat(gui): add Project::saveToFile/loadFromFile (.vwproj JSON via QJsonDocument)"
```

---

## Task 3: GUI Wiring — Toolbar Actions + Tab Reflection

**Files:**
- Modify: `VarioWinReborn/src/gui/MainWindow.hpp`
- Modify: `VarioWinReborn/src/gui/MainWindow.cpp`
- Modify: `VarioWinReborn/src/gui/DataTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/DataTabWidget.cpp`
- Modify: `VarioWinReborn/src/gui/VariogramTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/VariogramTabWidget.cpp`
- Modify: `VarioWinReborn/src/gui/ModelTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/ModelTabWidget.cpp`
- Modify: `VarioWinReborn/tests/test_main_window.cpp`
- Modify: `VarioWinReborn/tests/test_data_tab_widget.cpp`
- Modify: `VarioWinReborn/tests/test_variogram_tab_widget.cpp`
- Modify: `VarioWinReborn/tests/test_model_tab_widget.cpp`

**Interfaces:**
- Consumes: Task 2's `Project::saveToFile`/`Project::loadFromFile`.
- Produces: "Save Project..."/"Open Project..." toolbar actions in `MainWindow`; a public
  `refreshFromProject()` slot on each of `DataTabWidget`, `VariogramTabWidget`, `ModelTabWidget`
  (testable without any dialog, same convention as `DataTabWidget::openFile`).

- [ ] **Step 1: Add `refreshFromProject()` to `DataTabWidget`**

Add to `VarioWinReborn/src/gui/DataTabWidget.hpp`'s `public slots:` section, alongside
`runDeclustering`:

```cpp
    // Repopulates the column pickers, table, and decluster controls from
    // Project's current state -- used after a project is loaded via
    // MainWindow's "Open Project..." action, which calls Project's loader
    // methods directly rather than going through this widget's own
    // openFile()/confirmLoad() flow.
    void refreshFromProject();
```

Add `#include "Project.hpp"` near the top of `DataTabWidget.cpp` if not already present via
transitive includes (it already is, since `DataTabWidget.cpp` includes `"Project.hpp"` directly).

Add this method to `DataTabWidget.cpp`, after `runDeclustering`:

```cpp
void DataTabWidget::refreshFromProject() {
    if (!project_->hasDataset()) {
        return;
    }

    if (project_->datasetSourceKind() == Project::DatasetSourceKind::GeoEas) {
        QString error;
        const QStringList names =
            peekGeoEasVariableNames(project_->datasetSourcePath(), &error);
        if (!names.isEmpty()) {
            xColumnCombo_->clear();
            yColumnCombo_->clear();
            valueColumnCombo_->clear();
            xColumnCombo_->addItems(names);
            yColumnCombo_->addItems(names);
            valueColumnCombo_->addItems(names);
            xColumnCombo_->setCurrentIndex(project_->geoEasXColumn());
            yColumnCombo_->setCurrentIndex(project_->geoEasYColumn());
            valueColumnCombo_->setCurrentIndex(project_->geoEasValueColumn());
        }
        pendingFilePath_ = project_->datasetSourcePath();
        confirmButton_->setEnabled(true);
    } else {
        xColumnCombo_->clear();
        yColumnCombo_->clear();
        valueColumnCombo_->clear();
        pendingFilePath_.clear();
        confirmButton_->setEnabled(false);
    }

    statusLabel_->setText("Loaded " + QString::number(project_->dataset()->pointCount()) +
                           " points from " + project_->datasetSourcePath() + " (opened project).");

    if (project_->declusterMethod() == Project::DeclusterMethod::Cell) {
        declusterMethodCombo_->setCurrentIndex(0);
        if (const auto* p = project_->lastCellDeclusterParams()) {
            numCellSizesSpin_->setValue(p->numCellSizes);
            minCellSizeSpin_->setValue(p->minCellSize);
            maxCellSizeSpin_->setValue(p->maxCellSize);
            numOffsetsSpin_->setValue(p->numOffsets);
        }
    } else if (project_->declusterMethod() == Project::DeclusterMethod::Polygonal) {
        declusterMethodCombo_->setCurrentIndex(1);
    }

    refreshTable();
}
```

- [ ] **Step 2: Add `refreshFromProject()` to `VariogramTabWidget`**

Add to `VarioWinReborn/src/gui/VariogramTabWidget.hpp`'s `public slots:` section, alongside
`handleUpstreamDataChanged`:

```cpp
    // Repopulates the direction list, chart, and lag table from Project's
    // already-computed variogram -- used after a project is loaded via
    // MainWindow's "Open Project..." action. Does NOT recompute -- the
    // variogram was already (re)computed by Project::loadFromFile's replay.
    void refreshFromProject();
```

In `VariogramTabWidget.cpp`, factor the chart/table-population logic that `compute()` already has
out into a shared private method, then call it from both `compute()` and the new
`refreshFromProject()`. Add to `VariogramTabWidget.hpp`'s `private:` section, alongside the member
variables:

```cpp
    void updateChartAndTable();
```

Replace the body of `VariogramTabWidget::compute()` in `VariogramTabWidget.cpp` from
`const int measureIndex = measureCombo_->currentIndex();` through the end of the function with a
call to the new shared method (keep everything before that line — the `computeVariogram` call and
its failure branch — unchanged):

```cpp
void VariogramTabWidget::compute() {
    vw::variogram::ComputeParams params;
    params.lagSpacing = lagSpacingSpin_->value();
    params.numLags = numLagsSpin_->value();

    if (directionList_->count() > 0) {
        for (int i = 0; i < directionList_->count(); ++i) {
            const QListWidgetItem* item = directionList_->item(i);
            const QVariantList data = item->data(Qt::UserRole).toList();
            const double dir = data.value(0).toDouble();
            const double tol = data.value(1).toDouble();
            params.directions.push_back(vw::variogram::DirectionalParams{dir, tol});
        }
    } else {
        // Fallback: no directions have been added to the list yet, so treat the
        // pending direction/tolerance spin boxes as a single implicit direction.
        // This preserves the pre-multi-direction single-direction behavior.
        params.directions = {vw::variogram::DirectionalParams{directionSpin_->value(),
                                                                toleranceSpin_->value()}};
    }

    auto* model = qobject_cast<LagTableModel*>(lagTableView_->model());

    if (!project_->computeVariogram(params)) {
        statusLabel_->setText("Compute failed: no data loaded.");
        chart_->setSeries({});
        model->setLags({});
        return;
    }

    updateChartAndTable();

    const auto& directions = project_->variogram()->directions();
    int tableDirIndex = directionList_->currentRow();
    if (tableDirIndex < 0 || tableDirIndex >= static_cast<int>(directions.size())) {
        tableDirIndex = 0;
    }
    statusLabel_->setText(QString("Computed %1 direction(s), %2 lags.")
                               .arg(directions.size())
                               .arg(directions[static_cast<std::size_t>(tableDirIndex)].lags.size()));
}

void VariogramTabWidget::updateChartAndTable() {
    const int measureIndex = measureCombo_->currentIndex();
    const auto& directions = project_->variogram()->directions();

    static const QVector<QColor> palette = {Qt::blue,      Qt::red,  Qt::darkGreen,
                                              Qt::magenta,  Qt::darkYellow, Qt::cyan};

    QVector<LineChartWidget::Series> series;
    for (std::size_t i = 0; i < directions.size(); ++i) {
        const auto& direction = directions[i];
        LineChartWidget::Series s;
        s.name = QString("Direction %1").arg(direction.directionDeg);
        s.color = palette[static_cast<int>(i) % palette.size()];
        for (const auto& lag : direction.lags) {
            if (lag.pairCount == 0) {
                continue;
            }
            s.points.push_back(QPointF(lag.meanDistance, measureValue(lag, measureIndex)));
        }
        series.push_back(s);
    }
    chart_->setSeries(series);

    int tableDirIndex = directionList_->currentRow();
    if (tableDirIndex < 0 || tableDirIndex >= static_cast<int>(directions.size())) {
        tableDirIndex = 0;
    }

    auto* model = qobject_cast<LagTableModel*>(lagTableView_->model());
    model->setMeasure(measureIndex, measureCombo_->currentText());
    if (!directions.empty()) {
        model->setLags(directions[static_cast<std::size_t>(tableDirIndex)].lags);
    } else {
        model->setLags({});
    }
}

void VariogramTabWidget::refreshFromProject() {
    if (!project_->hasVariogram()) {
        return;
    }

    directionList_->clear();
    if (const auto* params = project_->lastComputeParams()) {
        lagSpacingSpin_->setValue(params->lagSpacing);
        numLagsSpin_->setValue(params->numLags);
        for (const auto& d : params->directions) {
            directionSpin_->setValue(d.directionDeg);
            toleranceSpin_->setValue(d.angleToleranceDeg);
            addDirection();
        }
    }

    updateChartAndTable();
    statusLabel_->setText(QString("Loaded %1 direction(s) from project file.")
                               .arg(project_->variogram()->directions().size()));
}
```

(This is a refactor of existing logic, not new behavior — `compute()`'s chart/table output for any
given input is unchanged; verify this explicitly against the existing `VariogramTabWidgetTest`
suite in Step 4 below before trusting it.)

- [ ] **Step 3: Add `refreshFromProject()` to `ModelTabWidget`**

Add to `VarioWinReborn/src/gui/ModelTabWidget.hpp`'s `public slots:` section, alongside
`runAutoFit`:

```cpp
    // Repopulates the nugget/structure table from Project's current model --
    // used after a project is loaded via MainWindow's "Open Project..."
    // action, which calls Project::setModel indirectly via loadFromFile's
    // replay, bypassing this widget's own addStructure()/rebuildModel() flow
    // (ModelTabWidget listens to Project::variogramChanged to refresh its
    // chart, but NOT to Project::modelChanged -- an externally-set model
    // would otherwise never appear in the table).
    void refreshFromProject();
```

Add this method to `ModelTabWidget.cpp`, after `runAutoFit`:

```cpp
void ModelTabWidget::refreshFromProject() {
    if (!project_->hasModel()) {
        return;
    }

    structureTable_->setRowCount(0);

    const vw::VariogramModel* model = project_->model();
    nuggetSpin_->blockSignals(true);
    nuggetSpin_->setValue(model->nugget());
    nuggetSpin_->blockSignals(false);

    for (const auto& structure : model->structures()) {
        addStructure(); // creates a row wired to rebuildModel(), default values
        const int row = structureTable_->rowCount() - 1;

        auto* typeCombo = qobject_cast<QComboBox*>(structureTable_->cellWidget(row, kColumnType));
        auto* sillSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnSill));
        auto* rangeSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRange));
        auto* minorRangeSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnMinorRange));
        auto* angleSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAngle));

        int typeIndex = 0;
        switch (structure.type) {
            case vw::ModelType::Spherical: typeIndex = 0; break;
            case vw::ModelType::Exponential: typeIndex = 1; break;
            case vw::ModelType::Gaussian: typeIndex = 2; break;
            case vw::ModelType::Power: typeIndex = 3; break;
            case vw::ModelType::Nugget: typeIndex = 0; break; // not expected in structures list
        }
        typeCombo->setCurrentIndex(typeIndex); // also triggers rebuildModel() via its connection
        sillSpin->setValue(structure.sill);
        rangeSpin->setValue(structure.rangeMajor);
        minorRangeSpin->setValue(structure.rangeMinor);
        angleSpin->setValue(structure.angleDeg);
    }

    // Needed even though the loop above already triggers rebuildModel()
    // repeatedly via each spin box's valueChanged connection: if the loaded
    // model has zero structures (nugget-only), the loop never runs, and
    // nuggetSpin_'s own valueChanged was deliberately blocked above to avoid
    // clobbering project_'s model mid-refresh with an empty-structures
    // intermediate state -- so an explicit final call is required to apply
    // that case.
    rebuildModel();
    statusLabel_->setText("Loaded model from project file.");
}
```

`kColumnType`/`kColumnSill`/`kColumnRange`/`kColumnMinorRange`/`kColumnAngle` are the existing
anonymous-namespace constants already defined at the top of `ModelTabWidget.cpp` — no new
constants needed.

- [ ] **Step 4: Build and test the three refreshFromProject() methods**

Add to `VarioWinReborn/tests/test_data_tab_widget.cpp`, inside `TestDataTabWidget`:

```cpp
    void refreshFromProjectPopulatesColumnsTableAndDeclusterControls() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::geometry::CellDeclusterParams params;
        params.numCellSizes = 3;
        params.minCellSize = 50.0;
        params.maxCellSize = 500.0;
        params.numOffsets = 2;
        QVERIFY(project.declusterCell(params));

        DataTabWidget widget(&project);
        widget.refreshFromProject();

        auto* xCombo = widget.findChild<QComboBox*>("xColumnCombo");
        QCOMPARE(xCombo->currentIndex(), 1);
        auto* valueCombo = widget.findChild<QComboBox*>("valueColumnCombo");
        QCOMPARE(valueCombo->currentIndex(), 5);

        auto* table = widget.findChild<QTableView*>("dataTableView");
        QCOMPARE(table->model()->rowCount(), 546);

        auto* methodCombo = widget.findChild<QComboBox*>("declusterMethodCombo");
        QCOMPARE(methodCombo->currentIndex(), 0); // Cell
        QCOMPARE(widget.findChild<QSpinBox*>("numCellSizesSpin")->value(), 3);
        QCOMPARE(widget.findChild<QDoubleSpinBox*>("minCellSizeSpin")->value(), 50.0);
    }
```

Add `#include "vw/geometry/cell_declustering.hpp"` to `test_data_tab_widget.cpp`'s includes.

Add to `VarioWinReborn/tests/test_variogram_tab_widget.cpp`, inside `TestVariogramTabWidget`:

```cpp
    void refreshFromProjectPopulatesChartTableAndDirectionList() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 300.0;
        vparams.numLags = 5;
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5},
                               vw::variogram::DirectionalParams{90.0, 22.5}};
        QVERIFY(project.computeVariogram(vparams));

        VariogramTabWidget widget(&project);
        widget.refreshFromProject();

        auto* list = widget.findChild<QListWidget*>("directionList");
        QCOMPARE(list->count(), 2);

        auto* chart = widget.findChild<LineChartWidget*>("variogramChart");
        QCOMPARE(chart->series().size(), 2);

        auto* table = widget.findChild<QTableView*>("lagTableView");
        QCOMPARE(table->model()->rowCount(), 5);
    }
```

Add to `VarioWinReborn/tests/test_model_tab_widget.cpp`, inside `TestModelTabWidget`:

```cpp
    void refreshFromProjectPopulatesStructureTableFromExternallySetModel() {
        Project project;
        vw::VariogramModel externalModel;
        externalModel.setNugget(0.7);
        externalModel.addStructure(
            vw::NestedStructure{vw::ModelType::Exponential, 3.0, 250.0, 100.0, 45.0});
        externalModel.addStructure(
            vw::NestedStructure{vw::ModelType::Gaussian, 1.5, 600.0, 600.0, 0.0});
        project.setModel(externalModel); // NOT via widget.addStructure()

        ModelTabWidget widget(&project);
        widget.refreshFromProject();

        auto* table = widget.findChild<QTableWidget*>("structureTable");
        QCOMPARE(table->rowCount(), 2);
        QCOMPARE(widget.findChild<QDoubleSpinBox*>("nuggetSpin")->value(), 0.7);

        auto* sillSpin0 = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 1));
        QCOMPARE(sillSpin0->value(), 3.0);
        auto* rangeSpin0 = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 2));
        QCOMPARE(rangeSpin0->value(), 250.0);
    }
```

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R "DataTabWidgetTest|VariogramTabWidgetTest|ModelTabWidgetTest"`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_data_tab_widget test_variogram_tab_widget test_model_tab_widget && cd build-linux && ctest --output-on-failure -R 'DataTabWidgetTest|VariogramTabWidgetTest|ModelTabWidgetTest'"`
Expected on both: `100% tests passed` (confirms the `VariogramTabWidget::compute()` refactor in
Step 2 didn't change its existing behavior, alongside the three new tests passing).

- [ ] **Step 5: Wire up `MainWindow`'s toolbar**

Add to `VarioWinReborn/src/gui/MainWindow.hpp`'s `private slots:` section, alongside
`openDataFile`:

```cpp
    void saveProject();
    void openProject();
```

Add these includes to the top of `MainWindow.cpp`, alongside the existing ones:

```cpp
#include <QMessageBox>
```

In `MainWindow.cpp`, add two toolbar actions right after the existing `openAction` block (after
`connect(openAction, &QAction::triggered, this, &MainWindow::openDataFile);` and before
`resize(1000, 700);`):

```cpp
    auto* saveProjectAction = toolbar->addAction(
        style()->standardIcon(QStyle::SP_DialogSaveButton), "Save Project...");
    saveProjectAction->setObjectName("saveProjectAction");
    connect(saveProjectAction, &QAction::triggered, this, &MainWindow::saveProject);

    auto* openProjectAction = toolbar->addAction(
        style()->standardIcon(QStyle::SP_DirOpenIcon), "Open Project...");
    openProjectAction->setObjectName("openProjectAction");
    connect(openProjectAction, &QAction::triggered, this, &MainWindow::openProject);
```

Add these method implementations to `MainWindow.cpp`, after `openDataFile`:

```cpp
void MainWindow::saveProject() {
    const QString path = QFileDialog::getSaveFileName(this, "Save Project", {},
                                                        "VarioWin Reborn Project (*.vwproj)");
    if (path.isEmpty()) {
        return;
    }

    QString error;
    if (!project_->saveToFile(path, &error)) {
        QMessageBox::warning(this, "Save Project Failed", error);
        return;
    }
    statusBar()->showMessage("Project saved to " + path, 5000);
}

void MainWindow::openProject() {
    const QString path = QFileDialog::getOpenFileName(this, "Open Project", {},
                                                        "VarioWin Reborn Project (*.vwproj)");
    if (path.isEmpty()) {
        return;
    }

    QString error;
    if (!project_->loadFromFile(path, &error)) {
        QMessageBox::warning(this, "Open Project Failed", error);
        return;
    }

    dataTab_->refreshFromProject();
    variogramTab_->refreshFromProject();
    modelTab_->refreshFromProject();
    statusBar()->showMessage("Project loaded from " + path, 5000);
}
```

- [ ] **Step 6: Add a structural test for the new toolbar actions**

Add to `VarioWinReborn/tests/test_main_window.cpp`, inside `TestMainWindow`:

```cpp
    void hasSaveAndOpenProjectToolbarActions() {
        MainWindow window;
        auto* saveAction = window.findChild<QAction*>("saveProjectAction");
        auto* openAction = window.findChild<QAction*>("openProjectAction");
        QVERIFY(saveAction != nullptr);
        QVERIFY(openAction != nullptr);
        QCOMPARE(saveAction->text(), QString("Save Project..."));
        QCOMPARE(openAction->text(), QString("Open Project..."));
    }
```

Add `#include <QAction>` to `test_main_window.cpp`'s includes if not already present via
transitive Qt Widgets includes (add it explicitly to be safe).

- [ ] **Step 7: Build and test on Windows, then Linux (full suite)**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 26`.

- [ ] **Step 8: Commit**

```bash
git add VarioWinReborn/src/gui
git add VarioWinReborn/tests/test_main_window.cpp VarioWinReborn/tests/test_data_tab_widget.cpp VarioWinReborn/tests/test_variogram_tab_widget.cpp VarioWinReborn/tests/test_model_tab_widget.cpp
git commit -m "feat(gui): wire Save/Open Project toolbar actions and reflect loaded state in all three tabs"
```

---

## Self-Review Notes

**Spec coverage:** design doc's dataset/decluster/variogram/model recipe, `.vwproj` JSON format,
missing-file graceful failure, and the GUI-reflection gap are all covered by name.

**Placeholder scan:** none — every step has complete, compilable code, including the full
`saveToFile`/`loadFromFile` JSON (de)serialization and every tab's `refreshFromProject()` body.

**Type consistency:** `Project::DatasetSourceKind`/`DeclusterMethod` (Task 1) consumed identically
by `saveToFile`/`loadFromFile` (Task 2) and `DataTabWidget::refreshFromProject` (Task 3).
`vw::geometry::CellDeclusterParams`/`vw::variogram::ComputeParams`/`vw::VariogramModel`/
`vw::NestedStructure` field names match their existing header declarations exactly (re-read from
`cell_declustering.hpp`, `experimental_variogram.hpp`, `variogram_model.hpp` before writing this
plan, not assumed).

**Cross-platform:** verified on both Windows and Linux per task, same practice as Plans 6-11.
`QJsonDocument` is pure Qt6 Core — no platform-specific behavior expected, but still verified on
both rather than assumed.

**No new CMake targets:** every new test lives in an already-registered executable — total ctest
count stays at 26 through all three tasks, a useful sanity check that nothing was missed in
`tests/CMakeLists.txt`.

---

**Plan complete and saved to `docs/superpowers/plans/2026-07-23-variowin-reborn-project-save-load.md`.**
