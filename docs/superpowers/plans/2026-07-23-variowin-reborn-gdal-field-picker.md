# VarioWin Reborn — GDAL Vector Field-Picker UI (Plan 16 of N) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Let a user pick which numeric field becomes the value column when loading a GDAL vector
file (SHP/GeoPackage/CSV) with more than one numeric field, instead of `Project::loadVectorFile`
silently using whichever field happens to come first. Design doc:
`docs/superpowers/specs/2026-07-23-variowin-reborn-gdal-field-picker-design.md` — read it first; this
plan implements it directly, no re-derivation of decisions here.

**Gap confirmed against current code (see design doc's "Gap verification" section for the full
trace):** `VarioWinReborn/src/gui/Project.cpp`'s `loadVectorFile` currently reads
`const std::string valueFieldName = table.points[0].attributes[0].first;` — the first attribute of
the first point, unconditionally, with no field-count check and no user choice. `VectorTable`
(`VarioWinReborn/src/io/gdal/include/vw/io/gdal/vector_reader.hpp`) already exposes the full ordered
`fieldNames` list; `Project::loadVectorFile` ignores it. This is a real, verified gap, not assumed.

**Scope decisions, made explicitly (see design doc for full rationale):**
- `Project::loadVectorFile` gains a `const QString& valueField = QString()` parameter, positioned
  between `path` and `errorMessage` — matching `loadGeoEas(path, xColumn, yColumn, valueColumn,
  errorMessage)`'s existing selection-params-before-errorMessage convention. Empty + exactly one
  numeric field in the file → auto-select (today's behavior, unchanged). Empty + 2+ numeric fields →
  **fail** with a clear "specify which field" error — this is the actual bug fix, replacing silent
  first-field guessing.
- **Field name, not index, is persisted** in the `.vwproj` recipe (`dataset.vectorValueField`) —
  unlike GeoEAS's index-based `geoEasColumns`, a GDAL vector file's field order is not a
  codebase-controlled guarantee the way GeoEAS's fixed-header column order is; the name is the
  stable, human-meaningful identity the user actually picked, and gives a much clearer replay error
  if the source file's shape changes.
- **Inline combo box in the Data tab, not a modal dialog** — matches this app's one existing
  column-picker convention (GeoEAS's `xColumnCombo_`/`yColumnCombo_`/`valueColumnCombo_` +
  `confirmButton_`, populated by a "peek" call, confirmed by an explicit button click) rather than
  introducing a second, inconsistent UI pattern.
- **Single-numeric-field files skip the picker entirely** (immediate load, zero extra clicks) — only
  a genuine 2+-field choice shows the picker.
- **One real backward-compatibility fix required:** `tests/test_project.cpp`'s
  `loadVectorFileFailsGracefullyOnBadPath` calls `project.loadVectorFile("fixtures/DOES_NOT_EXIST.csv",
  &error)`, relying on the *old* 2-argument overload where the second positional parameter is
  `errorMessage`. Under the new 3-parameter order that call would try to bind a `QString*` to
  `const QString& valueField` and fail to compile. Found via `Grep` across the whole tree (7 call
  sites total; this is the only one needing a mechanical fix — the other 6 either pass only `path`
  or are rewritten by this plan anyway).
- **Migration note (deliberate, disclosed behavior change):** a pre-existing `.vwproj` whose vector
  source has 2+ numeric fields will, on next open, get a clear "specify which field" error instead of
  the old silent (possibly wrong) auto-pick — strictly better, but a real behavior change for that one
  edge case, not silently glossed over.

**Architecture:** `Project::loadVectorFile`'s signature changes; a new `peekVectorFieldNames(path)`
free function is added next to the existing `peekGeoEasVariableNames`; a new `vectorValueField_`
member + `vectorValueField()` getter is added to `Project`, persisted through `saveToFile`/
`loadFromFile` exactly like `geoEasXColumn_`/etc. `DataTabWidget` gains an inline "Value field:"
combo box + confirm button, following the exact `openFile()`/`confirmLoad()` testable-slot split
GeoEAS's picker already uses.

## Global Constraints

Same dual-platform practice as Plans 6-15:
- Windows: `cmake --build VarioWinReborn/build --config Debug` then `ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`.
- Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`.
- A task is not done until both pass. **No manual launching of `VarioWinReborn.exe`/the Linux
  binary** — `ctest` only.
- Starting ctest count is 29 (confirmed directly via `grep -c "^add_test" VarioWinReborn/tests/CMakeLists.txt`
  against the current tree, not taken from a possibly-stale ledger note). This plan adds test *cases*
  to two already-registered executables (`test_project`/`ProjectTest` and
  `test_data_tab_widget`/`DataTabWidgetTest`) — **no new CMake test target**, so the total stays 29
  throughout both tasks.
- New test fixture: `VarioWinReborn/tests/fixtures/points_multi_value.csv` (two numeric fields,
  `gold`/`silver`, matching `GOSSAN.DAT`'s own gold/silver naming convention), created in Task 1,
  reused by Task 2 — small, in-repo, no external data dependency.

**Dependency map:** Task 1 (`Project` core: signature change, `peekVectorFieldNames`, persistence)
blocks Task 2 (GUI wiring calls both). Strictly sequential — small, shared-file work, same reasoning
as every prior small/sequential plan (e.g. Plan 12, Plan 13).

---

## Task 1: `Project::loadVectorFile` Field Selection + Persistence

**Files:**
- Modify: `VarioWinReborn/src/gui/Project.hpp`
- Modify: `VarioWinReborn/src/gui/Project.cpp`
- Create: `VarioWinReborn/tests/fixtures/points_multi_value.csv`
- Modify: `VarioWinReborn/tests/test_project.cpp`

**Interfaces:**
- Produces: `Project::loadVectorFile(path, valueField = QString(), errorMessage = nullptr)` (changed
  signature), `Project::vectorValueField() const`, free function
  `peekVectorFieldNames(path, errorMessage = nullptr)`. Consumed by Task 2's `DataTabWidget`.

- [ ] **Step 1: Create the multi-field test fixture**

Create `VarioWinReborn/tests/fixtures/points_multi_value.csv`:

```
X,Y,gold,silver
0.0,0.0,1.2,5.5
10.0,0.0,2.3,6.6
0.0,10.0,3.4,7.7
10.0,10.0,4.5,8.8
```

(Same `X,Y,<field>` shape as the existing `fixtures/points.csv`, which the GDAL CSV driver's
`X_POSSIBLE_NAMES=X`/`Y_POSSIBLE_NAMES=Y`/`KEEP_GEOM_COLUMNS=NO` open options — already wired in
`vw::io::gdal::readVectorPoints`, unchanged by this plan — turn into point geometry plus exactly two
numeric attribute fields, `gold` and `silver`, in that order.)

- [ ] **Step 2: Write the failing tests**

Add to `VarioWinReborn/tests/test_project.cpp`, right after the existing
`loadVectorFileFailsGracefullyOnBadPath` test (before `startsWithNoModel`):

```cpp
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
```

Fix the one existing call site that breaks under the new parameter order — change:

```cpp
    void loadVectorFileFailsGracefullyOnBadPath() {
        Project project;
        QString error;
        QVERIFY(!project.loadVectorFile("fixtures/DOES_NOT_EXIST.csv", &error));
        QVERIFY(!error.isEmpty());
    }
```

to:

```cpp
    void loadVectorFileFailsGracefullyOnBadPath() {
        Project project;
        QString error;
        QVERIFY(!project.loadVectorFile("fixtures/DOES_NOT_EXIST.csv", QString(), &error));
        QVERIFY(!error.isEmpty());
    }
```

Also add a persistence round-trip test — add right after the existing vector-related `.vwproj` test
(find the test that saves a vector-sourced project, e.g. the one building `dataCopyPath` around line
343-351; add this new test immediately after it):

```cpp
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
```

- [ ] **Step 3: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_project`
Expected: FAIL — either a compile error (old 2-arg `loadVectorFile(path, &error)` call sites not yet
fixed / `vectorValueField()` and `peekVectorFieldNames` not declared yet) or, once compiling, runtime
assertion failures against the still-old silent-first-field behavior.

- [ ] **Step 4: Extend `Project.hpp`**

Change the `loadVectorFile` declaration and its doc comment — from:

```cpp
    // Loads points from a GDAL/OGR-supported vector file (SHP, GeoPackage,
    // or CSV with auto-detected X/Y columns). The value column is the first
    // non-geometry attribute field found (no manual field picker in this
    // version). Returns false (and fills errorMessage if non-null) on
    // failure; on success, behaves exactly like loadGeoEas -- replaces the
    // dataset, resets declusterResult_/variogram_ (NOT model_ -- loadGeoEas
    // doesn't touch it either; a user may want to keep the same model shape
    // across a data reload, per Project.cpp's existing documented rationale).
    bool loadVectorFile(const QString& path, QString* errorMessage = nullptr);
```

to:

```cpp
    // Loads points from a GDAL/OGR-supported vector file (SHP, GeoPackage,
    // or CSV with auto-detected X/Y columns). `valueField` selects which
    // numeric attribute field becomes the dataset's value column; pass an
    // empty QString to auto-select when the file has exactly one numeric
    // field (matching this method's original single-numeric-field behavior
    // -- existing callers that never specify a field keep working
    // unchanged). If the file has MORE than one numeric field and
    // `valueField` is empty, this returns false with an errorMessage asking
    // the caller to specify one explicitly -- it no longer silently picks
    // the first field found (see
    // docs/superpowers/specs/2026-07-23-variowin-reborn-gdal-field-picker-design.md
    // for why: this was a real, verified bug). Use peekVectorFieldNames()
    // below to discover the available fields before calling this. Returns
    // false (and fills errorMessage if non-null) on any other failure
    // (unreadable file, no numeric fields at all, an unrecognized
    // valueField); on success, behaves exactly like loadGeoEas -- replaces
    // the dataset, resets declusterResult_/variogram_ (NOT model_ --
    // loadGeoEas doesn't touch it either; a user may want to keep the same
    // model shape across a data reload, per Project.cpp's existing
    // documented rationale).
    bool loadVectorFile(const QString& path, const QString& valueField = QString(),
                         QString* errorMessage = nullptr);
```

Add this getter right after the existing `geoEasValueColumn()` getter:

```cpp
    // Only meaningful when datasetSourceKind() == Vector: the numeric
    // attribute field name used as the value column, either auto-selected
    // (single-numeric-field file) or explicitly chosen via loadVectorFile's
    // valueField parameter.
    QString vectorValueField() const { return vectorValueField_; }
```

Add this member right after the existing `int geoEasValueColumn_ = 0;` member:

```cpp
    QString vectorValueField_;
```

Add this free function declaration right after the existing `peekGeoEasVariableNames` declaration at
the bottom of the file (after the class's closing `};`):

```cpp
// Reads just the numeric attribute field names of a GDAL/OGR-supported
// vector file, without building a full Dataset -- used to populate the
// value-field picker before a full load, mirroring
// peekGeoEasVariableNames()'s role for GeoEAS files. Returns an empty list
// (and fills errorMessage if non-null) on failure or if the file has no
// numeric fields.
QStringList peekVectorFieldNames(const QString& path, QString* errorMessage = nullptr);
```

- [ ] **Step 5: Rewrite `Project::loadVectorFile` in `Project.cpp`**

Add `#include <algorithm>` to the includes at the top of `Project.cpp`, alongside the existing
`#include <QFile>` etc.

Replace the entire existing `Project::loadVectorFile` function body with:

```cpp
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
```

- [ ] **Step 6: Wire `vectorValueField_` into `saveToFile`/`loadFromFile`**

In `Project::saveToFile`, change:

```cpp
        } else {
            datasetObj["loader"] = "vector";
        }
```

to:

```cpp
        } else {
            datasetObj["loader"] = "vector";
            datasetObj["vectorValueField"] = vectorValueField_;
        }
```

In `Project::loadFromFile`, change:

```cpp
        } else if (loader == "vector") {
            ok = loadVectorFile(sourcePath, &loadError);
        } else {
```

to:

```cpp
        } else if (loader == "vector") {
            ok = loadVectorFile(sourcePath, datasetObj.value("vectorValueField").toString(),
                                 &loadError);
        } else {
```

(`.toString()` on a missing/absent key returns an empty `QString`, so a `.vwproj` saved before this
plan -- which never wrote `vectorValueField` -- replays through the same empty-string
auto-select-if-single-field path as any other unspecified-field call; see the design doc's Migration
note for the one edge case where that now fails cleanly instead of silently guessing.)

- [ ] **Step 7: Add `peekVectorFieldNames` to `Project.cpp`**

Add this function at the bottom of `Project.cpp`, right after the existing
`peekGeoEasVariableNames` function:

```cpp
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
```

- [ ] **Step 8: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R ProjectTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_project && cd build-linux && ctest --output-on-failure -R ProjectTest"`
Expected on both: `100% tests passed`.

Then the full suite on both platforms:
Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 29`.

- [ ] **Step 9: Commit**

```bash
git add VarioWinReborn/src/gui/Project.hpp VarioWinReborn/src/gui/Project.cpp VarioWinReborn/tests/test_project.cpp VarioWinReborn/tests/fixtures/points_multi_value.csv
git commit -m "fix(gui): require explicit field choice when a vector file has multiple numeric fields"
```

---

## Task 2: Data Tab GUI — Inline Value-Field Picker

**Files:**
- Modify: `VarioWinReborn/src/gui/DataTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/DataTabWidget.cpp`
- Modify: `VarioWinReborn/tests/test_data_tab_widget.cpp`

**Interfaces:**
- Consumes: Task 1's `Project::loadVectorFile(path, valueField, errorMessage)`,
  `Project::vectorValueField()`, `peekVectorFieldNames(path, errorMessage)`.
- Produces: `DataTabWidget::openVectorFile(path)` and `DataTabWidget::confirmVectorLoad()` (new
  public slots, testable without a dialog, mirroring `openFile()`/`confirmLoad()`), a
  `vectorValueFieldCombo_` `QComboBox` and `vectorLoadButton_` `QPushButton`.

- [ ] **Step 1: Write the failing tests**

Add to `VarioWinReborn/tests/test_data_tab_widget.cpp`, right after the existing
`confirmLoadPopulatesTableAndProject` test:

```cpp
    void openVectorFileSingleFieldLoadsImmediatelyWithPickerDisabled() {
        Project project;
        DataTabWidget widget(&project);

        widget.openVectorFile("fixtures/points.csv");

        QVERIFY(project.hasDataset());
        QCOMPARE(project.dataset()->pointCount(), std::size_t(4));
        QCOMPARE(project.vectorValueField(), QString("value"));

        auto* combo = widget.findChild<QComboBox*>("vectorValueFieldCombo");
        QVERIFY(combo != nullptr);
        QCOMPARE(combo->count(), 1);
        auto* loadButton = widget.findChild<QPushButton*>("vectorLoadButton");
        QVERIFY(loadButton != nullptr);
        QVERIFY(!loadButton->isEnabled());
    }

    void openVectorFileMultipleFieldsRequiresExplicitConfirm() {
        Project project;
        DataTabWidget widget(&project);

        widget.openVectorFile("fixtures/points_multi_value.csv");

        // Nothing loaded yet -- the whole point of the picker.
        QVERIFY(!project.hasDataset());

        auto* combo = widget.findChild<QComboBox*>("vectorValueFieldCombo");
        QVERIFY(combo != nullptr);
        QCOMPARE(combo->count(), 2);
        QCOMPARE(combo->itemText(0), QString("gold"));
        QCOMPARE(combo->itemText(1), QString("silver"));
        auto* loadButton = widget.findChild<QPushButton*>("vectorLoadButton");
        QVERIFY(loadButton != nullptr);
        QVERIFY(loadButton->isEnabled());
    }

    void confirmVectorLoadUsesTheSelectedField() {
        Project project;
        DataTabWidget widget(&project);

        widget.openVectorFile("fixtures/points_multi_value.csv");
        widget.findChild<QComboBox*>("vectorValueFieldCombo")->setCurrentIndex(1); // "silver"
        widget.confirmVectorLoad();

        QVERIFY(project.hasDataset());
        QCOMPARE(project.vectorValueField(), QString("silver"));
        QVERIFY(qAbs(project.dataset()->points()[0].values[0] - 5.5) < 1e-9);

        auto* table = widget.findChild<QTableView*>("dataTableView");
        QCOMPARE(table->model()->rowCount(), 4);
    }

    void confirmLoadClearsStaleVectorPickerState() {
        // Regression coverage for the staleness fix folded into this task:
        // after loading a GeoEAS file, a previously-populated vector picker
        // must not be left claiming a field selection that no longer applies
        // to the now-active (GeoEAS) dataset -- the exact bug class this
        // codebase has hit before (browseAndLoadVectorFile already clears
        // the GeoEAS combos symmetrically; confirmLoad() did not clear the
        // vector combo until this fix).
        Project project;
        DataTabWidget widget(&project);

        widget.openVectorFile("fixtures/points_multi_value.csv");
        QVERIFY(widget.findChild<QPushButton*>("vectorLoadButton")->isEnabled());

        widget.openFile("fixtures/GOSSAN.DAT");
        widget.findChild<QComboBox*>("xColumnCombo")->setCurrentIndex(1);
        widget.findChild<QComboBox*>("yColumnCombo")->setCurrentIndex(2);
        widget.findChild<QComboBox*>("valueColumnCombo")->setCurrentIndex(5);
        widget.confirmLoad();

        QCOMPARE(project.datasetSourceKind(), Project::DatasetSourceKind::GeoEas);
        QVERIFY(!widget.findChild<QPushButton*>("vectorLoadButton")->isEnabled());
        QCOMPARE(widget.findChild<QComboBox*>("vectorValueFieldCombo")->count(), 0);
    }

    void refreshFromProjectRestoresVectorFieldSelection() {
        Project project;
        QVERIFY(project.loadVectorFile("fixtures/points_multi_value.csv", "silver"));

        DataTabWidget widget(&project);
        widget.refreshFromProject();

        auto* combo = widget.findChild<QComboBox*>("vectorValueFieldCombo");
        QVERIFY(combo != nullptr);
        QCOMPARE(combo->count(), 2);
        QCOMPARE(combo->currentText(), QString("silver"));
        QVERIFY(widget.findChild<QPushButton*>("vectorLoadButton")->isEnabled());
    }
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_data_tab_widget`
Expected: FAIL — `openVectorFile`/`confirmVectorLoad` don't exist yet, `vectorValueFieldCombo`/
`vectorLoadButton` objects don't exist yet.

- [ ] **Step 3: Extend `DataTabWidget.hpp`**

Add to the `public slots:` section, right after `confirmLoad`:

```cpp
    // Loads a vector file's numeric field names into the value-field picker.
    // If exactly one numeric field is found, loads immediately using it (no
    // picker needed -- matches the single-column GeoEAS load's zero-friction
    // UX). If multiple numeric fields are found, populates
    // vectorValueFieldCombo_ and enables vectorLoadButton_, requiring an
    // explicit confirmVectorLoad() call before any load happens -- the fix
    // for Project::loadVectorFile silently picking the first field with no
    // user choice. Split out from the "Load Vector File..." button's
    // QFileDialog so it's testable without an interactive dialog, mirroring
    // openFile()/browseForFile()'s existing split.
    void openVectorFile(const QString& path);

    // Loads pendingVectorFilePath_ (set by openVectorFile()) using
    // vectorValueFieldCombo_'s currently selected field. Only meaningful
    // after openVectorFile() found multiple numeric fields and left the
    // picker visible/enabled; a no-op if pendingVectorFilePath_ is empty.
    void confirmVectorLoad();
```

`browseAndLoadVectorFile()` stays a private slot exactly where it already is (its body changes in
Step 5 below, its declaration does not). Add this new private helper declaration to the `private:`
section, right after the existing `void refreshTable();` declaration:

```cpp
    // Shared post-load housekeeping for both openVectorFile()'s
    // single-field immediate-load path and confirmVectorLoad()'s
    // multi-field explicit-confirm path: calls project_->loadVectorFile,
    // clears the (now-stale) GeoEAS column-picker state, refreshes the
    // table, and resyncs the transform controls -- exact same set of steps
    // browseAndLoadVectorFile() used to do inline before this task split it
    // out for reuse between the two entry points.
    void loadVectorFieldAndRefresh(const QString& path, const QString& field);
```

Add to the `private:` member section, right after `QComboBox* valueColumnCombo_;`:

```cpp
    QComboBox* vectorValueFieldCombo_;
    QPushButton* vectorLoadButton_;
    QString pendingVectorFilePath_;
```

- [ ] **Step 4: Extend `DataTabWidget.cpp` — constructor**

In the constructor, right after the existing block that creates `valueColumnCombo_`:

```cpp
    valueColumnCombo_ = new QComboBox(this);
    valueColumnCombo_->setObjectName("valueColumnCombo");
```

add:

```cpp
    vectorValueFieldCombo_ = new QComboBox(this);
    vectorValueFieldCombo_->setObjectName("vectorValueFieldCombo");
    vectorLoadButton_ = new QPushButton("Load Selected Field", this);
    vectorLoadButton_->setObjectName("vectorLoadButton");
    vectorLoadButton_->setEnabled(false);
```

Right after the existing `columnForm` block (`columnForm->addRow("Value column:",
valueColumnCombo_);`), add a second small form for the vector picker:

```cpp
    auto* vectorFieldForm = new QFormLayout;
    vectorFieldForm->addRow("Value field:", vectorValueFieldCombo_);
```

In the widget's main layout, right after `layout->addWidget(loadVectorButton_);`, add:

```cpp
    layout->addLayout(vectorFieldForm);
    layout->addWidget(vectorLoadButton_);
```

Right after the existing `connect(confirmButton_, &QPushButton::clicked, this,
&DataTabWidget::confirmLoad);` line, add:

```cpp
    connect(vectorLoadButton_, &QPushButton::clicked, this, &DataTabWidget::confirmVectorLoad);
```

- [ ] **Step 5: Extend `DataTabWidget.cpp` — replace `browseAndLoadVectorFile` and add the new
      slots/helper**

Replace the entire existing `DataTabWidget::browseAndLoadVectorFile` function body with:

```cpp
void DataTabWidget::browseAndLoadVectorFile() {
    const QString path = QFileDialog::getOpenFileName(this, "Load Vector File", {},
                                                        "Vector files (*.shp *.gpkg *.csv)");
    if (!path.isEmpty()) {
        openVectorFile(path);
    }
}

void DataTabWidget::openVectorFile(const QString& path) {
    QString error;
    const QStringList fields = peekVectorFieldNames(path, &error);

    vectorValueFieldCombo_->clear();
    if (fields.isEmpty()) {
        statusLabel_->setText("Failed to read file: " +
                               (error.isEmpty() ? QString("no numeric fields found.") : error));
        pendingVectorFilePath_.clear();
        vectorLoadButton_->setEnabled(false);
        return;
    }

    vectorValueFieldCombo_->addItems(fields);
    pendingVectorFilePath_ = path;

    if (fields.size() == 1) {
        // Only one numeric field available -- nothing to pick, load
        // immediately (matches the app's pre-picker zero-friction UX for
        // the common single-value-column case).
        vectorLoadButton_->setEnabled(false);
        loadVectorFieldAndRefresh(path, fields[0]);
        return;
    }

    // Multiple numeric fields: require an explicit user choice before
    // loading -- this is the whole point of the picker. Previously
    // Project::loadVectorFile silently picked the first field with no user
    // choice; that was a real bug an ideation review flagged.
    vectorLoadButton_->setEnabled(true);
    statusLabel_->setText("Multiple numeric fields found in " + path +
                           " -- choose the value field, then click \"Load Selected Field\".");
}

void DataTabWidget::confirmVectorLoad() {
    if (pendingVectorFilePath_.isEmpty()) {
        return;
    }
    loadVectorFieldAndRefresh(pendingVectorFilePath_, vectorValueFieldCombo_->currentText());
}

void DataTabWidget::loadVectorFieldAndRefresh(const QString& path, const QString& field) {
    QString error;
    const bool ok = project_->loadVectorFile(path, field, &error);
    if (!ok) {
        statusLabel_->setText("Load failed: " + error);
        return;
    }

    // The GeoEAS picker's state (combos, pending path, enabled Load button)
    // is now stale -- it still points at whatever GeoEAS file was last
    // browsed, if any. Clear it so a stray click on "Load" can't silently
    // reload that old GeoEAS file and discard the vector dataset that's now
    // actually loaded in the project.
    xColumnCombo_->clear();
    yColumnCombo_->clear();
    valueColumnCombo_->clear();
    pendingFilePath_.clear();
    confirmButton_->setEnabled(false);

    statusLabel_->setText("Loaded " + QString::number(project_->dataset()->pointCount()) +
                           " points from " + path + " (value column: \"" + field + "\")");
    refreshTable();
    // Project::loadVectorFile resets dataTransform_ to None; pull the
    // Transform group box back in line so it doesn't keep showing a
    // previous dataset's transform selection.
    syncTransformControlsFromProject();
    // syncTransformControlsFromProject() deliberately doesn't touch
    // transformStatusLabel_ (see its declaration), so without this the
    // label would keep showing a stale "Transform applied." from before
    // this load, even though the combo and Project's dataTransform() now
    // both say "None".
    updateTransformStatusLabel();
}
```

(This removes the old inline body of `browseAndLoadVectorFile` -- the `project_->loadVectorFile`
call, the GeoEAS-combo-clearing, and the status-label/refresh logic all move into
`loadVectorFieldAndRefresh`, reused by both `openVectorFile`'s single-field path and
`confirmVectorLoad`'s multi-field path. `vectorValueFieldCombo_`/`vectorLoadButton_`/
`pendingVectorFilePath_` are deliberately left untouched by `loadVectorFieldAndRefresh` itself -- they
keep whatever state `openVectorFile` set, so after a successful multi-field load the user can pick a
*different* field from the combo and click "Load Selected Field" again without re-browsing, mirroring
how `confirmButton_`/`pendingFilePath_` stay usable after a GeoEAS `confirmLoad()`.)

- [ ] **Step 6: Symmetric staleness fix in `confirmLoad()` (GeoEAS)**

`browseAndLoadVectorFile`'s old body already cleared the GeoEAS combos after a vector load (now
preserved inside `loadVectorFieldAndRefresh`, Step 5). The reverse direction was never fixed: after a
successful GeoEAS `confirmLoad()`, the vector picker's state (`vectorValueFieldCombo_`,
`pendingVectorFilePath_`, `vectorLoadButton_`) is left stale. Fix it symmetrically.

In `DataTabWidget::confirmLoad`, right after the existing line
`statusLabel_->setText("Loaded " + QString::number(project_->dataset()->pointCount()) + " points
from " + pendingFilePath_);`, add:

```cpp
    // Symmetric fix to the one browseAndLoadVectorFile() already applies in
    // the other direction: a GeoEAS load just replaced whatever dataset was
    // active, so the vector picker's state (if any) is now stale -- clear it
    // so a stray click on "Load Selected Field" can't silently reload an old
    // vector file and discard the GeoEAS dataset just loaded.
    vectorValueFieldCombo_->clear();
    pendingVectorFilePath_.clear();
    vectorLoadButton_->setEnabled(false);
```

- [ ] **Step 7: Extend `refreshFromProject()` for the Vector case**

Change the existing `if (project_->datasetSourceKind() == Project::DatasetSourceKind::GeoEas) { ...
} else { ... }` block in `DataTabWidget::refreshFromProject` -- from:

```cpp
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
```

to:

```cpp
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

        vectorValueFieldCombo_->clear();
        pendingVectorFilePath_.clear();
        vectorLoadButton_->setEnabled(false);
    } else if (project_->datasetSourceKind() == Project::DatasetSourceKind::Vector) {
        QString error;
        const QStringList fields =
            peekVectorFieldNames(project_->datasetSourcePath(), &error);
        vectorValueFieldCombo_->clear();
        if (!fields.isEmpty()) {
            vectorValueFieldCombo_->addItems(fields);
            const int idx = vectorValueFieldCombo_->findText(project_->vectorValueField());
            vectorValueFieldCombo_->setCurrentIndex(idx >= 0 ? idx : 0);
        }
        pendingVectorFilePath_ = project_->datasetSourcePath();
        vectorLoadButton_->setEnabled(fields.size() > 1);

        xColumnCombo_->clear();
        yColumnCombo_->clear();
        valueColumnCombo_->clear();
        pendingFilePath_.clear();
        confirmButton_->setEnabled(false);
    } else {
        xColumnCombo_->clear();
        yColumnCombo_->clear();
        valueColumnCombo_->clear();
        pendingFilePath_.clear();
        confirmButton_->setEnabled(false);

        vectorValueFieldCombo_->clear();
        pendingVectorFilePath_.clear();
        vectorLoadButton_->setEnabled(false);
    }
```

- [ ] **Step 8: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R DataTabWidgetTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_data_tab_widget && cd build-linux && ctest --output-on-failure -R DataTabWidgetTest"`
Expected on both: `100% tests passed`.

Then the full suite on both platforms:
Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 29`.

- [ ] **Step 9: Commit**

```bash
git add VarioWinReborn/src/gui/DataTabWidget.hpp VarioWinReborn/src/gui/DataTabWidget.cpp VarioWinReborn/tests/test_data_tab_widget.cpp
git commit -m "feat(gui): add inline value-field picker for multi-field vector loads"
```

---

## Self-Review Notes

**Spec coverage:** design doc's gap verification (exact current-code line quoted), signature change
with matching parameter-order convention, name-not-index persistence rationale, inline-combo GUI
placement decision (with its explicit convention-matching rationale), skip-picker-when-single-field
UX decision, and the migration note for pre-existing `.vwproj` files are all covered by name.

**Placeholder scan:** none — every step has complete, compilable code, including the full
`Project::loadVectorFile` rewrite, `peekVectorFieldNames`, and `DataTabWidget`'s
`openVectorFile`/`confirmVectorLoad`/`loadVectorFieldAndRefresh`.

**Backward-compatibility check (done explicitly, not assumed):** `Grep` across the whole tree found
7 call sites of `loadVectorFile`; Task 1 Step 2 fixes the one that breaks under the new parameter
order (`tests/test_project.cpp`'s bad-path test), and Task 1/Task 2 themselves rewrite the two
production call sites (`Project::loadFromFile`, `DataTabWidget::browseAndLoadVectorFile`) that need
new behavior anyway. The remaining 4 call sites pass only `path` and are unaffected by the new
defaulted parameters.

**Type consistency:** `vw::io::gdal::VectorTable::fieldNames` (`std::vector<std::string>`) is read
directly and converted to `QStringList` the same way `peekGeoEasVariableNames` already converts
`GeoEasTable::variableNames` -- re-read from `vector_reader.hpp` before writing this plan, not
assumed. `Project::loadVectorFile`'s new parameter order matches `loadGeoEas`'s existing
`(path, selectors..., errorMessage)` shape exactly.

**Cross-platform:** verified on both Windows and Linux per task, same practice as Plans 6-15. No
platform-specific code is introduced (pure Qt6 Core/Widgets + existing GDAL wrapper, no new
dependency).

**No new CMake target:** both tasks add test cases to already-registered executables
(`test_project`/`ProjectTest`, `test_data_tab_widget`/`DataTabWidgetTest`); ctest count stays 29
throughout.

---

**Plan complete and saved to `docs/superpowers/plans/2026-07-23-variowin-reborn-gdal-field-picker.md`.**
