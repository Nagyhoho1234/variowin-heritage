# VarioWin Reborn — Anisotropic Model Fitting (Plan 11 of N) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Make the anisotropy fields `NestedStructure` has always carried (`rangeMinor`,
`angleDeg`) actually affect the model — today `VariogramModel::evaluate(double lag)` ignores
them entirely, so the app computes real directional experimental variograms (Tab 2) but cannot
fit or display an anisotropic model over them (Tab 3). This was the #1 finding from a dedicated
improvement-ideation review: a structural gap, not a missing nice-to-have.

**Scope decision, made explicitly:** **manual fitting only in this plan — auto-fit stays
isotropic (single-direction).** This isn't a time-pressure cut; it's a mathematical fact: a
single direction's experimental variogram cannot distinguish an anisotropic model from an
isotropic one with the same major range (both fit that one direction equally well) — anisotropy
estimation needs a *joint* fit across two or more directions simultaneously, which is real new
optimizer work (multi-direction Levenberg-Marquardt), not a wiring change to
`autoFitUnivariate`. That's a natural follow-on plan. What this plan delivers instead is the
actual practical workflow anisotropic modeling requires either way: compute the experimental
variogram in **multiple directions** (already supported since Plan 5), overlay the **same**
anisotropic model's curve along **each** of those directions, and hand-tune angle/minor-range
until all directions agree — visual joint calibration, which is how anisotropy was fit by hand
in the original 1996 MODEL.EXE too, per the design spec's manual-fit description.

**Architecture:** `VariogramModel` (Plan 1, `vw_types`) gains a new overload,
`evaluate(double dx, double dy)`, computing a direction-dependent reduced distance via geometric
anisotropy (rotate the lag vector into each structure's own major/minor axes, scale by
`rangeMinor/rangeMajor`, evaluate the existing 1D formula at the resulting reduced distance) —
the existing `evaluate(double lag)` (isotropic, used by `rasterizeModelToGrid` for its documented
circular surface) is untouched, so nothing regresses. `ModelTabWidget` (Plan 3/5/8) gains Minor
Range and Angle columns in its structure table, and its chart overlay becomes direction-aware:
one experimental + model curve pair per available direction, instead of always direction[0] only.

**Tech Stack:** No new dependency.

## Global Constraints

Same dual-platform practice as Plans 6-10:
- Windows: `cmake --build VarioWinReborn/build --config Debug` then `ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure` (from `VarioWinReborn/tests/`).
- Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`.
- A task is not done until both pass. **No manual launching of `VarioWinReborn.exe`/the Linux
  binary** — `ctest` only.
- Angle convention: math (0°=East/+X, increasing counterclockwise), matching every other angle
  field already in this codebase (`DirectionalVariogram::directionDeg`,
  `NestedStructure::angleDeg`'s existing doc comment) — not GSLIB's compass azimuth.
- **Power model structures don't get real anisotropy** — `rangeMajor` is already documented as
  reused for the exponent (0-2, not a distance) for that type, so eliptical distance-scaling has
  no physical meaning there. `evaluate(dx,dy)` falls back to the isotropic formula for Power
  structures specifically (ignoring `rangeMinor`/`angleDeg` for that one type), stated
  explicitly rather than producing a nonsensical result silently.

**Dependency map:** Task 1 (`evaluate(dx,dy)`, pure math) blocks Task 2 (GUI wiring, needs the
function to call). Two tasks, sequential.

---

## Task 1: `VariogramModel::evaluate(double dx, double dy)`

**Files:**
- Modify: `VarioWinReborn/src/core/vw_types/include/vw/types/variogram_model.hpp`
- Modify: `VarioWinReborn/src/core/vw_types/src/variogram_model.cpp`
- Modify: `VarioWinReborn/tests/test_variogram_model.cpp`

**Interfaces:**
- Produces: `VariogramModel::evaluate(double dx, double dy) const -> double`, a second overload
  alongside the existing isotropic `evaluate(double lag)`. Consumed by Task 2.

**Hand-computable ground truth.** Single spherical structure: nugget=1.0, sill=8.0,
rangeMajor=100.0, rangeMinor=50.0.

- `angleDeg=0.0` (major axis along East/+X): `evaluate(100,0)` (100 units East = exactly at the
  major range) → reduced distance = major range → full sill → `1.0+8.0=9.0`. `evaluate(0,50)`
  (50 units North = exactly at the minor range) → reduced distance is *also* the major range by
  construction of geometric anisotropy → also `9.0`. `evaluate(50,0)` (half the major range) →
  reduced distance = 50 → `h/range=0.5` → spherical formula `1.5·0.5−0.5·0.5³=0.6875` →
  `1.0+8.0·0.6875=6.5`. `evaluate(0,25)` (half the minor range) → reduced distance is *also* 50
  by the same construction → also `6.5` — this is the defining, testable property of geometric
  anisotropy: reaching the same *fraction* of either axis's range gives the same variogram value,
  even though the absolute distances differ (50 vs 25).
- `angleDeg=90.0` (major axis rotated to North/+Y, same sill/ranges): `evaluate(0,100)=9.0`
  (North, now the major axis), `evaluate(50,0)=9.0` (East, now exactly at the *minor* range,
  50), `evaluate(0,50)=6.5` (North, half the major range).
- **Isotropic-equivalence regression**: with `rangeMinor==rangeMajor` (no real anisotropy),
  `evaluate(dx,dy)` must equal the existing `evaluate(sqrt(dx²+dy²))` for any `dx,dy` and any
  angle — proving the new function is a strict generalization, not a divergent reimplementation.

- [ ] **Step 1: Write the failing test**

Add to `VarioWinReborn/tests/test_variogram_model.cpp`, inside `TestVariogramModel`:

```cpp
    void evaluateDxDyMatchesHandComputedAnisotropicValues() {
        VariogramModel m;
        m.setNugget(1.0);
        m.addStructure(NestedStructure{ModelType::Spherical, 8.0, 100.0, 50.0, 0.0});

        QVERIFY(qAbs(m.evaluate(100.0, 0.0) - 9.0) < 1e-9);
        QVERIFY(qAbs(m.evaluate(0.0, 50.0) - 9.0) < 1e-9);
        QVERIFY(qAbs(m.evaluate(50.0, 0.0) - 6.5) < 1e-9);
        QVERIFY(qAbs(m.evaluate(0.0, 25.0) - 6.5) < 1e-9);
        QVERIFY(qAbs(m.evaluate(0.0, 0.0) - 0.0) < 1e-9);
    }

    void evaluateDxDyRespectsRotationAngle() {
        VariogramModel m;
        m.setNugget(1.0);
        m.addStructure(NestedStructure{ModelType::Spherical, 8.0, 100.0, 50.0, 90.0});

        QVERIFY(qAbs(m.evaluate(0.0, 100.0) - 9.0) < 1e-9);  // North: now the major axis
        QVERIFY(qAbs(m.evaluate(50.0, 0.0) - 9.0) < 1e-9);   // East: now exactly the minor range
        QVERIFY(qAbs(m.evaluate(0.0, 50.0) - 6.5) < 1e-9);   // North, half the major range
    }

    void evaluateDxDyMatchesIsotropicEvaluateWhenRangesEqual() {
        VariogramModel m;
        m.setNugget(0.5);
        m.addStructure(NestedStructure{ModelType::Exponential, 4.0, 60.0, 60.0, 37.0});

        for (double dx : {0.0, 30.0, -20.0, 45.0}) {
            for (double dy : {0.0, 15.0, -35.0, 60.0}) {
                const double h = std::sqrt(dx * dx + dy * dy);
                QVERIFY(qAbs(m.evaluate(dx, dy) - m.evaluate(h)) < 1e-9);
            }
        }
    }

    void evaluateDxDyIgnoresAnisotropyForPowerModel() {
        VariogramModel m;
        m.addStructure(NestedStructure{ModelType::Power, 1.5, 1.2, 999.0, 45.0}); // nonsense rangeMinor/angle

        // Power has no physically-meaningful anisotropy (rangeMajor is the
        // exponent, not a distance) -- falls back to the isotropic formula.
        QVERIFY(qAbs(m.evaluate(10.0, 0.0) - m.evaluate(10.0)) < 1e-9);
        QVERIFY(qAbs(m.evaluate(6.0, 8.0) - m.evaluate(10.0)) < 1e-9); // same |h|=10, different direction
    }
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_variogram_model`
Expected: FAIL — `evaluate(double, double)` doesn't exist yet (compile error).

- [ ] **Step 3: Extend the header**

Add to `VariogramModel`'s public section in
`VarioWinReborn/src/core/vw_types/include/vw/types/variogram_model.hpp`, next to the existing
`evaluate(double lag)`:

```cpp
    // Direction-aware evaluation under geometric anisotropy: each structure's
    // own rangeMajor/rangeMinor/angleDeg are used (not ignored, unlike the
    // isotropic evaluate(lag) overload above). angleDeg is the direction of
    // the structure's MAJOR axis, math convention (0=East, CCW+). Power
    // structures have no physically-meaningful anisotropy (rangeMajor is
    // reused as the exponent there, not a distance) and fall back to the
    // isotropic formula regardless of rangeMinor/angleDeg.
    double evaluate(double dx, double dy) const;
```

- [ ] **Step 4: Extend the implementation**

In `VarioWinReborn/src/core/vw_types/src/variogram_model.cpp`, add a new function after the
existing `evaluateStructure` (reusing it, not duplicating its per-type formulas):

```cpp
namespace {

double evaluateStructureAnisotropic(const NestedStructure& s, double dx, double dy) {
    if (s.type == ModelType::Power || s.rangeMinor <= 0.0) {
        // Power: no meaningful anisotropy (see header doc). rangeMinor<=0
        // guard: a degenerate/unset minor range falls back to isotropic
        // rather than dividing by zero.
        return evaluateStructure(s, std::sqrt(dx * dx + dy * dy));
    }

    const double angleRad = s.angleDeg * 3.14159265358979323846 / 180.0;
    const double cosA = std::cos(angleRad);
    const double sinA = std::sin(angleRad);
    // Rotate the lag vector into the structure's own (major, minor) axes.
    const double dMajor = dx * cosA + dy * sinA;
    const double dMinor = -dx * sinA + dy * cosA;

    const double ratio = dMajor / s.rangeMajor;
    const double ratioMinor = dMinor / s.rangeMinor;
    const double reducedH = s.rangeMajor * std::sqrt(ratio * ratio + ratioMinor * ratioMinor);

    return evaluateStructure(s, reducedH);
}

} // namespace
```

(Place this new function in the SAME anonymous namespace block as the existing
`evaluateStructure`, right after it — don't create a second `namespace {}` block.)

Add the new public method, after the existing `evaluate(double lag)`:

```cpp
double VariogramModel::evaluate(double dx, double dy) const {
    if (dx == 0.0 && dy == 0.0) {
        return 0.0;
    }
    double total = nugget_;
    for (const auto& s : structures_) {
        total += evaluateStructureAnisotropic(s, dx, dy);
    }
    return total;
}
```

- [ ] **Step 5: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R VariogramModelTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_variogram_model && cd build-linux && ctest --output-on-failure -R VariogramModelTest"`
Expected on both: full pass, including the four new slots. If the rotation-angle test fails,
double-check the sign convention in the rotation matrix (`dMajor = dx*cosA + dy*sinA`, `dMinor =
-dx*sinA + dy*cosA`) against the hand-traced 90° case in this task's header before assuming the
hand-computed values are wrong — they were derived by literally substituting angleRad=90° into
that exact formula (cos90=0, sin90=1 → dMajor=dy, dMinor=-dx), not estimated.

- [ ] **Step 6: Commit**

```bash
git add VarioWinReborn/src/core/vw_types VarioWinReborn/tests/test_variogram_model.cpp
git commit -m "feat(vw_types): add VariogramModel::evaluate(dx,dy) for geometric anisotropy"
```

---

## Task 2: `ModelTabWidget` — Anisotropy Controls and Multi-Direction Overlay

**Files:**
- Modify: `VarioWinReborn/src/gui/ModelTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/ModelTabWidget.cpp`
- Modify: `VarioWinReborn/tests/test_model_tab_widget.cpp`

**Interfaces:**
- Consumes: `VariogramModel::evaluate(dx,dy)` (Task 1), `Project::variogram()`'s full direction
  list (already available since Plan 5, previously only `directions()[0]` was ever read here).
- Produces: two new columns in `structureTable_` ("Minor Range", "Angle (deg)"), and
  `refreshChart()` rebuilt to show one experimental+model curve pair **per available
  direction**, each model curve computed via `evaluate(dx,dy)` along that direction
  (`dx=lag·cos(θ)`, `dy=lag·sin(θ)`, `θ` = that direction's `directionDeg` in radians) instead of
  the old single isotropic `evaluate(lag)` call.

- [ ] **Step 1: Write the failing test**

Add to `VarioWinReborn/tests/test_model_tab_widget.cpp`, inside `TestModelTabWidget`:

```cpp
    void addingAStructureCreatesAnisotropyColumns() {
        Project project;
        ModelTabWidget widget(&project);
        widget.addStructure();

        auto* table = widget.findChild<QTableWidget*>("structureTable");
        QCOMPARE(table->columnCount(), 5); // Type, Sill, Range, Minor Range, Angle
        QVERIFY(table->cellWidget(0, 3) != nullptr); // Minor Range
        QVERIFY(table->cellWidget(0, 4) != nullptr); // Angle
    }

    void chartShowsOneCurvePairPerDirection() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 300.0;
        vparams.numLags = 5;
        vparams.directions = {
            vw::variogram::DirectionalParams{0.0, 22.5},
            vw::variogram::DirectionalParams{90.0, 22.5},
        };
        QVERIFY(project.computeVariogram(vparams));

        ModelTabWidget widget(&project);
        widget.addStructure();

        auto* chart = widget.findChild<LineChartWidget*>("modelChart");
        // 2 directions x (1 experimental + 1 model) = 4 series.
        QCOMPARE(chart->series().size(), 4);
    }

    void anisotropicModelProducesDifferentCurvesPerDirection() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 300.0;
        vparams.numLags = 5;
        vparams.directions = {
            vw::variogram::DirectionalParams{0.0, 22.5},
            vw::variogram::DirectionalParams{90.0, 22.5},
        };
        QVERIFY(project.computeVariogram(vparams));

        ModelTabWidget widget(&project);
        widget.addStructure();

        auto* table = widget.findChild<QTableWidget*>("structureTable");
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 1))->setValue(5.0);  // sill
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 2))->setValue(1000.0); // range (major)
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 3))->setValue(100.0);  // minor range
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 4))->setValue(0.0);    // angle: major axis East

        auto* chart = widget.findChild<LineChartWidget*>("modelChart");
        // Find the two model series (as opposed to the two experimental
        // ones) by name and confirm their y-values differ at the same lag --
        // an anisotropic model must disagree between an East-aligned
        // direction (near its major axis) and a North direction (near its
        // minor axis) at the same distance, unlike an isotropic model.
        // Exact-match on the full series name, not substring containment --
        // "Model 90" contains the character "0", so a naive
        // s.name.contains("Model") && s.name.contains("0") check would
        // false-match BOTH directions against the "east" branch (an actual
        // bug an external review caught in this exact test before it was
        // ever run: it would have failed against fully-correct code).
        double eastModelY = 0.0, northModelY = 0.0;
        for (const auto& s : chart->series()) {
            if (s.name == "Model 0") {
                eastModelY = s.points.size() > 1 ? s.points[1].y() : 0.0;
            }
            if (s.name == "Model 90") {
                northModelY = s.points.size() > 1 ? s.points[1].y() : 0.0;
            }
        }
        QVERIFY(qAbs(eastModelY - northModelY) > 0.1);
    }
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_model_tab_widget`
Expected: FAIL — only 3 columns exist yet, and the chart still only shows 2 series (one
direction).

- [ ] **Step 3: Read the current file, then add the two new columns**

Read `VarioWinReborn/src/gui/ModelTabWidget.cpp` in full first — you're extending the real
`addStructure()`/`rebuildModel()`/`refreshChart()` methods, not writing from scratch.

Change the table's construction (currently `new QTableWidget(0, 3, this)` with 3 header labels)
to 5 columns:

```cpp
    structureTable_ = new QTableWidget(0, 5, this);
    structureTable_->setObjectName("structureTable");
    structureTable_->setHorizontalHeaderLabels(
        {"Type", "Sill", "Range / Exponent", "Minor Range", "Angle (deg)"});
```

Add column-index constants alongside the existing `kColumnType`/`kColumnSill`/`kColumnRange` in
the anonymous namespace:

```cpp
constexpr int kColumnMinorRange = 3;
constexpr int kColumnAngle = 4;
```

In `addStructure()`, after the existing `rangeSpin` creation/wiring, add two more spin boxes
following the exact same pattern (create, set range/value/decimals, `setCellWidget`, connect
`valueChanged` to `rebuildModel`):

```cpp
    auto* minorRangeSpin = new QDoubleSpinBox(structureTable_);
    minorRangeSpin->setRange(0.0001, 1e9);
    minorRangeSpin->setValue(100.0); // defaults equal to rangeSpin's default -> isotropic until adjusted
    minorRangeSpin->setDecimals(4);
    structureTable_->setCellWidget(row, kColumnMinorRange, minorRangeSpin);

    auto* angleSpin = new QDoubleSpinBox(structureTable_);
    angleSpin->setRange(0.0, 360.0);
    angleSpin->setValue(0.0);
    angleSpin->setDecimals(2);
    structureTable_->setCellWidget(row, kColumnAngle, angleSpin);

    connect(minorRangeSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            &ModelTabWidget::rebuildModel);
    connect(angleSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            &ModelTabWidget::rebuildModel);
```

(Existing default `rangeSpin` value is `100.0` too — keeping `minorRangeSpin`'s default equal
means a freshly-added structure is isotropic by default, matching prior behavior until the user
deliberately adjusts it, not a behavior change for anyone not using this new feature.)

- [ ] **Step 4: Read `rebuildModel()`, then populate the new fields**

In `rebuildModel()`'s per-row loop, read `minorRangeSpin`/`angleSpin` the same way
`sillSpin`/`rangeSpin` are already read, and set them on the `NestedStructure` instead of the
current hardcoded values:

```cpp
        auto* minorRangeSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnMinorRange));
        auto* angleSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAngle));

        vw::NestedStructure structure;
        structure.type = modelTypeForComboIndex(typeCombo->currentIndex());
        structure.sill = sillSpin->value();
        structure.rangeMajor = rangeSpin->value();
        structure.rangeMinor = minorRangeSpin->value(); // was: rangeSpin->value() (isotropic-only)
        structure.angleDeg = angleSpin->value();          // was: hardcoded 0.0
        model.addStructure(structure);
```

- [ ] **Step 5: Rewrite `refreshChart()` for multi-direction, anisotropy-aware overlay**

Replace the experimental/model series-building section of `refreshChart()` (the part that
currently only reads `project_->variogram()->directions()[0]`) with a loop over every available
direction:

```cpp
void ModelTabWidget::refreshChart() {
    QVector<LineChartWidget::Series> series;
    static const QVector<QColor> expColors = {Qt::red, Qt::darkRed, Qt::magenta};
    static const QVector<QColor> modelColors = {Qt::blue, Qt::darkBlue, Qt::cyan};

    double maxLag = 100.0;
    if (project_->hasVariogram()) {
        for (const auto& direction : project_->variogram()->directions()) {
            for (const auto& lag : direction.lags) {
                if (lag.pairCount == 0) continue;
                maxLag = std::max(maxLag, lag.meanDistance);
            }
        }
    }

    if (project_->hasVariogram()) {
        const auto& directions = project_->variogram()->directions();
        for (std::size_t d = 0; d < directions.size(); ++d) {
            const auto& direction = directions[d];

            LineChartWidget::Series expSeries;
            expSeries.name = QString("Experimental %1").arg(direction.directionDeg);
            expSeries.color = expColors[static_cast<int>(d) % expColors.size()];
            for (const auto& lag : direction.lags) {
                if (lag.pairCount == 0) continue;
                expSeries.points.push_back(QPointF(lag.meanDistance, lag.variogramValue));
            }
            series.push_back(expSeries);

            if (project_->hasModel()) {
                LineChartWidget::Series modelSeries;
                modelSeries.name = QString("Model %1").arg(direction.directionDeg);
                modelSeries.color = modelColors[static_cast<int>(d) % modelColors.size()];
                const double dirRad = direction.directionDeg * 3.14159265358979323846 / 180.0;
                constexpr int kSamples = 50;
                for (int i = 0; i <= kSamples; ++i) {
                    const double h = maxLag * static_cast<double>(i) / kSamples;
                    const double dx = h * std::cos(dirRad);
                    const double dy = h * std::sin(dirRad);
                    modelSeries.points.push_back(QPointF(h, project_->model()->evaluate(dx, dy)));
                }
                series.push_back(modelSeries);
            }
        }
    } else if (project_->hasModel()) {
        // No experimental data loaded yet, but a model exists (e.g. built by
        // hand before any data was loaded) -- show it isotropically along a
        // nominal direction so the chart isn't just blank.
        LineChartWidget::Series modelSeries;
        modelSeries.name = "Model";
        modelSeries.color = Qt::blue;
        constexpr int kSamples = 50;
        for (int i = 0; i <= kSamples; ++i) {
            const double h = maxLag * static_cast<double>(i) / kSamples;
            modelSeries.points.push_back(QPointF(h, project_->model()->evaluate(h)));
        }
        series.push_back(modelSeries);
    }

    chart_->setSeries(series);

    // ... fit-score table logic below this point is UNCHANGED, keep it exactly as-is.
```

(The fit-score table's own loop already iterates every direction via `project_->variogram()->
directions()` — Plan 5 already made it multi-direction-aware, unlike the chart. It does not
consume `maxLag` or anything else computed in the chart-building section above, so leaving it
untouched is safe — confirmed by reading the real current file before this plan was finalized.
Only the chart-series-building portion above changes.

**`#include <cmath>` is required and is NOT currently present** in `ModelTabWidget.cpp` (only
`<algorithm>` is, for the pre-existing `std::max` call) — confirmed by reading the real file.
Add `#include <cmath>` to the includes block; without it, `std::cos`/`std::sin` won't compile.)

- [ ] **Step 6: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: full suite passes (26 existing + this plan's additions to existing test files
— no new executables from this whole plan).

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/gui/ModelTabWidget.hpp VarioWinReborn/src/gui/ModelTabWidget.cpp VarioWinReborn/tests/test_model_tab_widget.cpp
git commit -m "feat(gui): add anisotropy controls (minor range, angle) and multi-direction model overlay to Model tab"
```

---

## Self-Review Notes

**Spec coverage:** anisotropic model fitting (top improvement-ideation recommendation) —
covered for manual fitting end to end: core math (Task 1), GUI controls + multi-direction visual
calibration workflow (Task 2). Auto-fit anisotropy estimation is explicitly deferred with a
stated mathematical reason (single-direction data is underdetermined for anisotropy), not a
time-pressure cut.

**Placeholder scan:** none. The Power-model anisotropy fallback is a stated, tested design
decision (`evaluateDxDyIgnoresAnisotropyForPowerModel`), not a silent gap.

**Type consistency:** `evaluate(dx,dy)` (Task 1) consumed identically by Task 2's
`refreshChart()`. `NestedStructure::rangeMinor`/`angleDeg` (Plan 1's original struct, previously
write-only/unused by anything) now genuinely read by `evaluate(dx,dy)` and genuinely written by
the GUI (Task 2) — closing the loop the ideation review flagged.

---

**Plan complete and saved to `docs/superpowers/plans/2026-07-23-variowin-reborn-anisotropic-fitting.md`.**