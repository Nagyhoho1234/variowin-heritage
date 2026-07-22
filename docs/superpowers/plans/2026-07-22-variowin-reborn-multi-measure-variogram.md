# VarioWin Reborn — Multi-Measure Variogram + Multi-Direction + Goodness of Fit (Plan 5 of N) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Compute all five spatial-continuity measures the original VARIOWIN computed per lag
(Variogram, Standardized Variogram, Covariance, Correlogram, Madogram — confirmed present as
columns in the bundled `X1.VAR` ground-truth file), support multiple simultaneous directions in
the GUI, add a measure selector, and add a numeric goodness-of-fit score per direction in the
Model tab.

**Formulas — derived and numerically confirmed against real `X1.VAR` values, not guessed:**
Given `Variogram(h)`, `mean(-h)`, `mean(+h)`, `var(-h)`, `var(+h)` per lag bin (the last four
already latent in any pairwise variogram computation as tail/head statistics):
- `Covariance(h) = (var(-h)+var(+h))/2 + (mean(-h)-mean(+h))²/2 - Variogram(h)`
- `Correlogram(h) = Covariance(h) / sqrt(var(-h) * var(+h))`
- `Std.Variogram(h) = Variogram(h) / sqrt(var(-h) * var(+h))`

All three verified by hand against two independent real lag bins from `ZZ_Dos/ATI_OK/X1.VAR`
(Direction 0, lags 0 and 1) to within printed-precision rounding — see Task 2's test for the
exact numbers. `Madogram(h) = (1/2N)Σ|z_j - z_i|` (mean absolute difference, same `1/2N`
convention as the variogram) is the standard textbook definition and is very likely correct, but
**has not been numerically confirmed** the way the other three have — Task 2 flags this
explicitly and gives a calibration path if the first attempt doesn't match.

**Architecture:** Extends `VariogramLagBin` (Plan 1, `vw_types`) with the four new measures plus
the raw tail/head mean/variance fields, and extends `computeExperimentalVariogram` (Plan 1,
`vw_variogram`) to accumulate what's needed for them in the same pair loop that already computes
the classic variogram — no new pass over the data. GUI: `VariogramTabWidget` (Plan 2) gains
multi-direction input and a measure selector; `ModelTabWidget` (Plan 3) gains a fit-quality
score per direction.

**Tech Stack:** Same as prior GUI plans. No new dependency.

## Global Constraints

- Same as Plans 2-4 (offscreen headless widget tests, known-working `ENVIRONMENT` pattern,
  file-dialog actions split into testable method + dialog-showing slot,
  **no manually launching `VarioWinReborn.exe`** — automated `ctest` only).
- Weighting: the tail/head means/variances and Madogram are pair-weighted by `w_i * w_j`
  (declustering weight product), consistent with how the existing `Variogram` value is already
  weighted — not a new convention, just extending the existing one.
- The `-h`/`+h` (tail/head) labeling convention: which of a pair's two points is "tail" and
  which is "head" is fixed by canonicalizing on the direction vector (the point reached by
  moving along `+direction` from the other is "head"). This labeling does **not** affect the
  Covariance/Correlogram/Std.Variogram formulas above (they're symmetric under swapping
  tail↔head), so getting the exact original VarioWin -h/+h convention backwards, if it happens,
  only affects the raw `mean(-h)`/`mean(+h)`/`var(-h)`/`var(+h)` fields' sign/labeling, not the
  three confirmed derived measures — noted so nobody is surprised if the raw fields don't match
  `X1.VAR` sign-for-sign while the derived measures do.

**Dependency map:** Task 1 (extend `VariogramLagBin`) blocks Task 2 (extend the computation,
consumes the new fields). Task 3 (`VariogramTabWidget` multi-direction + measure selector)
depends on Task 2. Task 4 (`ModelTabWidget` goodness-of-fit) depends on Task 2 (needs the
per-measure values to compare against) and can run independently of Task 3 in principle, but
both touch `MainWindow`/shared test infra lightly — run all four sequentially in one session,
same reasoning as prior GUI plans.

---

## Task 1: Extend `VariogramLagBin` with the Four New Measures

**Files:**
- Modify: `VarioWinReborn/src/core/vw_types/include/vw/types/experimental_variogram.hpp`
- Modify: `VarioWinReborn/tests/test_experimental_variogram.cpp`

**Interfaces:**
- Produces: `VariogramLagBin` gains `meanTail`, `meanHead`, `varTail`, `varHead`,
  `stdVariogramValue`, `covarianceValue`, `correlogramValue`, `madogramValue` (all `double`,
  default `0.0`). Consumed by Task 2 (populates them) and Tasks 3-4 (reads them).

- [ ] **Step 1: Write the failing test**

Add to `VarioWinReborn/tests/test_experimental_variogram.cpp`, inside `TestExperimentalVariogram`:

```cpp
    void lagBinHasAllFiveMeasureFields() {
        VariogramLagBin bin;
        bin.pairCount = 10;
        bin.meanDistance = 100.0;
        bin.variogramValue = 50.0;
        bin.meanTail = 1.0;
        bin.meanHead = 2.0;
        bin.varTail = 3.0;
        bin.varHead = 4.0;
        bin.stdVariogramValue = 0.5;
        bin.covarianceValue = 10.0;
        bin.correlogramValue = 0.6;
        bin.madogramValue = 5.0;

        QCOMPARE(bin.meanTail, 1.0);
        QCOMPARE(bin.madogramValue, 5.0);
    }
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_experimental_variogram`
Expected: FAIL — the new fields don't exist yet (compile error).

- [ ] **Step 3: Extend the struct**

In `VarioWinReborn/src/core/vw_types/include/vw/types/experimental_variogram.hpp`, extend
`VariogramLagBin`:

```cpp
struct VariogramLagBin {
    std::size_t pairCount = 0;
    double meanDistance = 0.0;
    double variogramValue = 0.0;

    // Tail ("-h") / head ("+h") statistics, canonicalized by direction: head
    // is the point reached by moving along +direction from tail. Pair-weighted
    // by w_i*w_j, same convention as variogramValue.
    double meanTail = 0.0;
    double meanHead = 0.0;
    double varTail = 0.0;
    double varHead = 0.0;

    // Derived from the fields above (see Task 2 for the confirmed formulas):
    double stdVariogramValue = 0.0;
    double covarianceValue = 0.0;
    double correlogramValue = 0.0;
    // Mean absolute difference, same 1/2N convention as variogramValue:
    double madogramValue = 0.0;
};
```

- [ ] **Step 4: Build and run**

Run:
```bash
cmake --build VarioWinReborn/build --config Debug
ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R ExperimentalVariogramTest
```
Expected: `100% tests passed`.

- [ ] **Step 5: Commit**

```bash
git add VarioWinReborn/src/core/vw_types VarioWinReborn/tests/test_experimental_variogram.cpp
git commit -m "feat(vw_types): extend VariogramLagBin with covariance/correlogram/std-variogram/madogram fields"
```

---

## Task 2: Compute All Five Measures

**Files:**
- Modify: `VarioWinReborn/src/core/vw_variogram/src/experimental_variogram.cpp`
- Modify: `VarioWinReborn/tests/test_variogram_computation.cpp`

**Interfaces:**
- Consumes: `VariogramLagBin`'s new fields (Task 1).
- Produces: `computeExperimentalVariogram` now populates all fields, not just `pairCount`/
  `meanDistance`/`variogramValue`.

**Ground truth** (from `ZZ_Dos/ATI_OK/X1.VAR`, Direction 0 — real 1996 VARIOWIN output, same
fixture already used by the existing `matchesX1VarPairCountsAtDirectionZero` test at
`lagSpacing=8400.0`):

| Lag | Variogram | Std.Var | Covariance | Correlogram | Madogram | mean(-h) | mean(+h) | var(-h) | var(+h) |
|---|---|---|---|---|---|---|---|---|---|
| 0 | 8077.02 | 0.743245 | 3607.99 | 0.332006 | 55.3928 | -35.4017 | 3.19285 | 9678.55 | 12201.9 |
| 1 | 11451.6 | 0.780240 | 3477.61 | 0.236943 | 54.8157 | 4.28675 | -8.65021 | 17076.0 | 12615.0 |

- [ ] **Step 1: Write the failing test**

Add to `VarioWinReborn/tests/test_variogram_computation.cpp`, inside
`TestVariogramComputation`:

```cpp
    void matchesX1VarDerivedMeasuresAtDirectionZero() {
        auto ds = loadPcaAsX1Dataset();

        ComputeParams params;
        params.lagSpacing = 8400.0;
        params.numLags = 2;
        params.directions = {DirectionalParams{0.0, 22.5}};

        auto result = computeExperimentalVariogram(ds, 0, params);
        const auto& lags = result.directions()[0].lags;

        // Lag 0. Tolerances are relative to the derivation's own rounding
        // (see Task 2's Global Constraints note on tail/head labeling) plus
        // the printed 6-sig-fig precision of X1.VAR itself.
        QVERIFY(qAbs(lags[0].covarianceValue - 3607.99) < 1.0);
        QVERIFY(qAbs(lags[0].correlogramValue - 0.332006) < 0.001);
        QVERIFY(qAbs(lags[0].stdVariogramValue - 0.743245) < 0.001);

        // Lag 1, independent confirmation of the same three formulas.
        QVERIFY(qAbs(lags[1].covarianceValue - 3477.61) < 1.0);
        QVERIFY(qAbs(lags[1].correlogramValue - 0.236943) < 0.001);
        QVERIFY(qAbs(lags[1].stdVariogramValue - 0.780240) < 0.001);
    }

    void matchesX1VarMadogramAtDirectionZero() {
        auto ds = loadPcaAsX1Dataset();

        ComputeParams params;
        params.lagSpacing = 8400.0;
        params.numLags = 2;
        params.directions = {DirectionalParams{0.0, 22.5}};

        auto result = computeExperimentalVariogram(ds, 0, params);
        const auto& lags = result.directions()[0].lags;

        // Madogram's exact formula wasn't independently confirmed by hand the
        // way covariance/correlogram/std-variogram were (see plan header) --
        // this is the acceptance test for it. If this fails, see Step 6's
        // calibration note before assuming the surrounding code is wrong.
        QVERIFY(qAbs(lags[0].madogramValue - 55.3928) < 1.0);
        QVERIFY(qAbs(lags[1].madogramValue - 54.8157) < 1.0);
    }

    void covarianceIsZeroWhenNoPairsInBin() {
        // Uses std::isnan -- needs <cmath> included in this test file (add it
        // near the top alongside the other includes if not already present).
        Dataset ds({"v"}, {{0.0, 0.0, {1.0}, 1.0}});
        ComputeParams params;
        params.lagSpacing = 10.0;
        params.numLags = 2;
        params.directions = {DirectionalParams{0.0, 22.5}};

        auto result = computeExperimentalVariogram(ds, 0, params);
        // Single point -> zero pairs in every bin. Must not divide by zero /
        // produce NaN.
        QCOMPARE(result.directions()[0].lags[0].pairCount, std::size_t(0));
        QVERIFY(!std::isnan(result.directions()[0].lags[0].covarianceValue));
        QVERIFY(!std::isnan(result.directions()[0].lags[0].correlogramValue));
    }
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_variogram_computation`
Expected: FAIL — new fields are all still 0.0 (default), don't match.

- [ ] **Step 3: Extend the accumulation loop**

In `VarioWinReborn/src/core/vw_variogram/src/experimental_variogram.cpp`, inside
`computeExperimentalVariogram`, replace the per-direction accumulator declarations and the pair
loop's body with the extended version below (the surrounding function signature, direction/angle
filtering logic, and the final per-lag `DirectionalVariogram`-building loop's *outer* structure
are unchanged — only the accumulators and what happens once a pair is assigned to a bin change):

```cpp
        std::vector<double> sumH(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumWSq(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumW(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<std::size_t> count(static_cast<std::size_t>(params.numLags), 0);

        // New accumulators for tail("-h")/head("+h") stats and madogram:
        std::vector<double> sumTail(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumTailSq(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumHead(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumHeadSq(static_cast<std::size_t>(params.numLags), 0.0);
        std::vector<double> sumAbsDiff(static_cast<std::size_t>(params.numLags), 0.0);

        for (std::size_t i = 0; i < n; ++i) {
            for (std::size_t j = i + 1; j < n; ++j) {
                const double dx = points[j].x - points[i].x;
                const double dy = points[j].y - points[i].y;
                const double h = std::sqrt(dx * dx + dy * dy);

                if (h > 0.0) {
                    const double cosTheta = (dx * ux + dy * uy) / h;
                    if (std::abs(cosTheta) < cosTolerance) {
                        continue;
                    }
                }

                const int bin = findLagBin(h, params.lagSpacing, lagTolerance, params.numLags);
                if (bin < 0) {
                    continue;
                }

                const double wi = points[i].weight;
                const double wj = points[j].weight;
                const double pairWeight = wi * wj;

                // Canonicalize tail/head by direction: head is the point
                // reached by moving along +direction from tail. For h==0 the
                // direction is undefined; keep i as tail arbitrarily (doesn't
                // affect the symmetric derived formulas -- see plan header).
                double zTail = points[i].values[vi];
                double zHead = points[j].values[vi];
                if (h > 0.0) {
                    const double alongDirection = dx * ux + dy * uy;
                    if (alongDirection < 0.0) {
                        std::swap(zTail, zHead);
                    }
                }

                const double diff = points[i].values[vi] - points[j].values[vi];
                const std::size_t ubin = static_cast<std::size_t>(bin);

                sumH[ubin] += h;
                sumWSq[ubin] += pairWeight * diff * diff;
                sumW[ubin] += pairWeight;
                count[ubin] += 1;

                sumTail[ubin] += pairWeight * zTail;
                sumTailSq[ubin] += pairWeight * zTail * zTail;
                sumHead[ubin] += pairWeight * zHead;
                sumHeadSq[ubin] += pairWeight * zHead * zHead;
                sumAbsDiff[ubin] += pairWeight * std::abs(zHead - zTail);
            }
        }
```

- [ ] **Step 4: Compute the derived measures when building each lag bin**

Find the loop that builds each `vw::VariogramLagBin lag;` from the accumulators (immediately
after the pair loop) and extend it:

```cpp
        vw::DirectionalVariogram directional;
        directional.directionDeg = dir.directionDeg;
        for (int k = 0; k < params.numLags; ++k) {
            const auto uk = static_cast<std::size_t>(k);
            vw::VariogramLagBin lag;
            lag.pairCount = count[uk];
            lag.meanDistance = (count[uk] > 0) ? (sumH[uk] / count[uk]) : 0.0;
            lag.variogramValue = (sumW[uk] > 0.0) ? (sumWSq[uk] / (2.0 * sumW[uk])) : 0.0;

            if (sumW[uk] > 0.0) {
                lag.meanTail = sumTail[uk] / sumW[uk];
                lag.meanHead = sumHead[uk] / sumW[uk];
                lag.varTail = (sumTailSq[uk] / sumW[uk]) - (lag.meanTail * lag.meanTail);
                lag.varHead = (sumHeadSq[uk] / sumW[uk]) - (lag.meanHead * lag.meanHead);
                lag.madogramValue = sumAbsDiff[uk] / (2.0 * sumW[uk]);

                const double avgVar = (lag.varTail + lag.varHead) / 2.0;
                const double meanDiff = lag.meanTail - lag.meanHead;
                lag.covarianceValue = avgVar + (meanDiff * meanDiff) / 2.0 - lag.variogramValue;

                const double denom = std::sqrt(lag.varTail * lag.varHead);
                if (denom > 0.0) {
                    lag.correlogramValue = lag.covarianceValue / denom;
                    lag.stdVariogramValue = lag.variogramValue / denom;
                }
            }

            directional.lags.push_back(lag);
        }
        result.addDirection(directional);
```

(This replaces the existing simpler version of this loop — keep the surrounding
`for (const auto& dir : params.directions) { ... }` structure and the function's opening/closing
exactly as they are today.)

- [ ] **Step 5: Build and run**

Run:
```bash
cmake --build VarioWinReborn/build --config Debug
ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R VariogramComputationTest
```
Expected: `100% tests passed`.

- [ ] **Step 6: If any assertion fails, calibrate**

The covariance/correlogram/std-variogram formulas are hand-confirmed algebraically (Covariance
is the standard cross-covariance identity `E[tail·head]-E[tail]E[head]`, so it holds for any
consistent variance definition) and numerically against two independent real lag bins — Step 1
will very likely pass immediately. **If it doesn't**, the most likely cause is a mismatch between
this code's pair-weighted population variance for `var(±h)` and whatever variance definition the
original VARIOWIN used internally (e.g. sample vs. population, i.e. dividing by N vs N-1) — try
that adjustment first, on `varTail`/`varHead`'s computation, before suspecting the Covariance/
Correlogram/Std.Variogram formulas themselves. Madogram is the one piece with no independent
algebraic confirmation, only the textbook definition. If it fails:
1. First check the *ratio* between your computed value and the expected one — if it's close to
   `2.0` or `0.5`, the `1/2N` halving convention is probably backwards; try
   `sumAbsDiff[uk] / sumW[uk]` (no halving) instead of `/ (2.0 * sumW[uk])`.
2. If the ratio isn't a clean factor, re-verify the tail/head canonicalization logic (Step 3) —
   an inconsistent sign convention on `zHead - zTail` across pairs would corrupt this sum.
3. Do not weaken the test tolerance to make it pass — find the actual correct formula. If truly
   stuck after those two checks, report `DONE_WITH_CONCERNS` with the actual vs. expected
   numbers rather than guessing further.

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/core/vw_variogram VarioWinReborn/tests/test_variogram_computation.cpp
git commit -m "feat(vw_variogram): compute covariance/correlogram/std-variogram/madogram, validated against X1.VAR"
```

---

## Task 3: Multi-Direction Input and Measure Selector in `VariogramTabWidget`

**Files:**
- Modify: `VarioWinReborn/src/gui/VariogramTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/VariogramTabWidget.cpp`
- Modify: `VarioWinReborn/tests/test_variogram_tab_widget.cpp`

**Interfaces:**
- Consumes: `Project::computeVariogram` already accepts `ComputeParams::directions` as a
  `std::vector` (Plan 2) — this task is the first to actually populate it with more than one
  entry from the GUI.
- Produces: a direction list (add/remove, `QListWidget`) replacing the single
  direction/tolerance spinbox pair, and a measure `QComboBox` that controls what's plotted and
  tabled — without recomputing (all five are already in every `VariogramLagBin` after Task 2).
  **Combo item order (must match Step 4's code exactly, this is the authoritative order — index
  0-4):** Variogram, Std. Variogram, Correlogram, Covariance, Madogram.

- [ ] **Step 1: Write the failing test**

```cpp
// Additions to VarioWinReborn/tests/test_variogram_tab_widget.cpp, inside TestVariogramTabWidget
    void addingTwoDirectionsComputesBoth() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        VariogramTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("lagSpacingSpin")->setValue(300.0);
        widget.findChild<QSpinBox*>("numLagsSpin")->setValue(5);

        widget.findChild<QDoubleSpinBox*>("directionSpin")->setValue(0.0);
        widget.addDirection();
        widget.findChild<QDoubleSpinBox*>("directionSpin")->setValue(90.0);
        widget.addDirection();

        auto* list = widget.findChild<QListWidget*>("directionList");
        QCOMPARE(list->count(), 2);

        widget.compute();

        QCOMPARE(project.variogram()->directions().size(), std::size_t(2));
        auto* chart = widget.findChild<LineChartWidget*>("variogramChart");
        QCOMPARE(chart->series().size(), 2);
    }

    void measureSelectorChangesPlottedValues() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));

        VariogramTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("lagSpacingSpin")->setValue(300.0);
        widget.findChild<QSpinBox*>("numLagsSpin")->setValue(5);
        widget.addDirection();
        widget.compute();

        auto* chart = widget.findChild<LineChartWidget*>("variogramChart");
        const auto variogramY = chart->series()[0].points[1].y();

        auto* measureCombo = widget.findChild<QComboBox*>("measureCombo");
        QVERIFY(measureCombo != nullptr);
        measureCombo->setCurrentIndex(2); // Correlogram
        widget.compute(); // re-plot with the new measure selection

        const auto correlogramY = chart->series()[0].points[1].y();
        QVERIFY(qAbs(variogramY - correlogramY) > 1e-6); // different scales, must differ
    }
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_variogram_tab_widget`
Expected: FAIL — `addDirection`, `directionList`, `measureCombo` don't exist yet.

- [ ] **Step 3: Extend the header**

In `VarioWinReborn/src/gui/VariogramTabWidget.hpp`, add to the public/slots sections:

```cpp
public slots:
    void compute();
    void addDirection();
    void removeSelectedDirection();
```

Add forward declarations `class QListWidget;` and `class QComboBox;` near the others, and add
member pointers `QListWidget* directionList_;` and `QComboBox* measureCombo_;` to the private
section (keep the existing `directionSpin_`/`toleranceSpin_` — they're now the "pending new
direction" inputs for `addDirection`, not a single fixed direction).

- [ ] **Step 4: Extend the implementation**

In `VarioWinReborn/src/gui/VariogramTabWidget.cpp`'s constructor, after creating
`directionSpin_`/`toleranceSpin_`, add:

```cpp
    directionList_ = new QListWidget(this);
    directionList_->setObjectName("directionList");

    auto* addDirButton = new QPushButton("Add Direction", this);
    auto* removeDirButton = new QPushButton("Remove Selected", this);

    measureCombo_ = new QComboBox(this);
    measureCombo_->setObjectName("measureCombo");
    measureCombo_->addItems(
        {"Variogram", "Std. Variogram", "Correlogram", "Covariance", "Madogram"});
```

Add these three new widgets to the layout (near the existing direction spin boxes) and connect:

```cpp
    connect(addDirButton, &QPushButton::clicked, this, &VariogramTabWidget::addDirection);
    connect(removeDirButton, &QPushButton::clicked, this,
            &VariogramTabWidget::removeSelectedDirection);
```

Add the two new slot implementations:

```cpp
void VariogramTabWidget::addDirection() {
    const double dir = directionSpin_->value();
    const double tol = toleranceSpin_->value();
    directionList_->addItem(QString("Direction %1 (±%2°)").arg(dir).arg(tol));
}

void VariogramTabWidget::removeSelectedDirection() {
    delete directionList_->takeItem(directionList_->currentRow());
}
```

Rewrite `compute()`. It must: build `ComputeParams::directions` from every item currently in
`directionList_` (parse back the angle — simplest robust approach: store the actual
`DirectionalParams` alongside each `QListWidgetItem` via `item->setData(Qt::UserRole, ...)`
rather than re-parsing the display text; use two `QVariantList`-friendly doubles or a small
`QList<vw::variogram::DirectionalParams>` member kept in sync with the list widget — either
works, pick whichever keeps `addDirection`/`removeSelectedDirection`/`compute` consistent with
each other). If the list is empty, fall back to a single direction built from the current
`directionSpin_`/`toleranceSpin_` values (preserves the old single-direction test's behavior). A
single series per direction is added to the chart; use the value selected by `measureCombo_`
(map its `currentIndex()` to reading `lag.variogramValue` / `lag.stdVariogramValue` /
`lag.correlogramValue` / `lag.covarianceValue` / `lag.madogramValue` — matching the combo's item
order from Step 4) instead of always reading `lag.variogramValue`. The lag table should switch
to showing whichever direction is selected in `directionList_` (or the first direction if none
selected), with its column header/values reflecting the selected measure too.

- [ ] **Step 5: Build and run**

Run:
```bash
cmake --build VarioWinReborn/build --config Debug
ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R VariogramTabWidgetTest
```
Expected: `100% tests passed`. If the existing `computePopulatesProjectChartAndTable` test (from
Plan 2) starts failing because it never calls `addDirection()`, confirm your `compute()`'s
empty-list fallback (described in Step 4) is actually wired in — that test's behavior must be
preserved unchanged for the single implicit direction case.

- [ ] **Step 6: Commit**

```bash
git add VarioWinReborn/src/gui/VariogramTabWidget.hpp VarioWinReborn/src/gui/VariogramTabWidget.cpp VarioWinReborn/tests/test_variogram_tab_widget.cpp
git commit -m "feat(gui): multi-direction input and measure selector in Variogram tab"
```

---

## Task 4: Goodness of Fit in `ModelTabWidget`

**Files:**
- Modify: `VarioWinReborn/src/gui/ModelTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/ModelTabWidget.cpp`
- Modify: `VarioWinReborn/tests/test_model_tab_widget.cpp`

**Interfaces:**
- Consumes: `Project::variogram()` (all directions, Plan 2/this plan's Task 3), `VariogramModel::
  evaluate` (Plan 1).
- Produces: a per-direction weighted-SSE fit score, displayed in a small table alongside the
  existing chart.

**Metric:** for each direction, weighted sum of squared residuals between the model curve and
the experimental variogram values at each lag's actual mean distance, weighted by pair count
(more pairs = more reliable lag = more weight) — a standard, simple, defensible choice:
`fit = Σ_lags [pairCount * (modelValue - experimentalValue)²] / Σ_lags[pairCount]`. Lower is
better; report it as-is (not normalized to R², which would need a total-variance baseline this
plan doesn't need to introduce).

- [ ] **Step 1: Write the failing test**

```cpp
// Addition to VarioWinReborn/tests/test_model_tab_widget.cpp, inside TestModelTabWidget
    void fitScoreTableShowsOneRowPerDirection() {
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

        auto* fitTable = widget.findChild<QTableWidget*>("fitScoreTable");
        QVERIFY(fitTable != nullptr);
        QCOMPARE(fitTable->rowCount(), 2);
    }

    void perfectFitScoresNearZero() {
        // A model that exactly reproduces a single-lag experimental value
        // should score a fit near zero for that (contrived) case.
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 100000.0; // one giant bin covering everything
        vparams.numLags = 1;
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5}};
        QVERIFY(project.computeVariogram(vparams));

        const double experimental =
            project.variogram()->directions()[0].lags[0].variogramValue;

        ModelTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("nuggetSpin")->setValue(experimental);
        widget.addStructure(); // default structure adds sill on top; zero it out below
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 1))->setValue(0.0001); // ~0 sill

        auto* fitTable = widget.findChild<QTableWidget*>("fitScoreTable");
        const double score = fitTable->item(0, 1)->text().toDouble();
        QVERIFY(score < experimental * 0.01); // much smaller than the raw value scale
    }
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_model_tab_widget`
Expected: FAIL — `fitScoreTable` doesn't exist yet.

- [ ] **Step 3: Extend the header**

Add `QTableWidget* fitScoreTable_;` to `ModelTabWidget`'s private section (forward-declare
`QTableWidget` is already present from the existing `structureTable_`).

- [ ] **Step 4: Extend the implementation**

In the constructor, create the table and add it to the layout below the chart:

```cpp
    fitScoreTable_ = new QTableWidget(0, 2, this);
    fitScoreTable_->setObjectName("fitScoreTable");
    fitScoreTable_->setHorizontalHeaderLabels({"Direction", "Fit Score (lower is better)"});
    fitScoreTable_->horizontalHeader()->setStretchLastSection(true);
```

In `refreshChart()` (called from `rebuildModel()` whenever the model changes), after building the
chart series, add fit-score computation:

```cpp
    fitScoreTable_->setRowCount(0);
    if (project_->hasVariogram() && project_->hasModel()) {
        const auto& directions = project_->variogram()->directions();
        fitScoreTable_->setRowCount(static_cast<int>(directions.size()));
        for (std::size_t d = 0; d < directions.size(); ++d) {
            double weightedSumSq = 0.0;
            double totalWeight = 0.0;
            for (const auto& lag : directions[d].lags) {
                if (lag.pairCount == 0) continue;
                const double modelValue = project_->model()->evaluate(lag.meanDistance);
                const double residual = modelValue - lag.variogramValue;
                weightedSumSq += static_cast<double>(lag.pairCount) * residual * residual;
                totalWeight += static_cast<double>(lag.pairCount);
            }
            const double score = (totalWeight > 0.0) ? (weightedSumSq / totalWeight) : 0.0;

            auto* row = static_cast<int>(d);
            fitScoreTable_->setItem(
                row, 0,
                new QTableWidgetItem(QString("Direction %1").arg(directions[d].directionDeg)));
            fitScoreTable_->setItem(row, 1, new QTableWidgetItem(QString::number(score)));
        }
    }
```

(Adapt variable naming/placement to fit the existing `refreshChart()` structure — read the
current function first before editing.)

- [ ] **Step 5: Build and run**

Run:
```bash
cmake --build VarioWinReborn/build --config Debug
ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R ModelTabWidgetTest
```
Expected: `100% tests passed`.

- [ ] **Step 6: Full suite and commit**

Run: `ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Expected: all tests pass (19 existing + this plan's additions to existing test files — no brand
new executables in this plan, so the executable count stays 19, but total QtTest slots across
the suite grows).

```bash
git add VarioWinReborn/src/gui/ModelTabWidget.hpp VarioWinReborn/src/gui/ModelTabWidget.cpp VarioWinReborn/tests/test_model_tab_widget.cpp
git commit -m "feat(gui): add per-direction goodness-of-fit score to Model tab"
```

---

## Self-Review Notes

**Spec coverage:** all four of the user's explicit asks are covered — goodness of fit (Task 4),
manual parameters (already done, Plan 3, unchanged here), standardized-vs-normal variogram and
the variogram/madogram/correlogram/4th-measure selector (Task 2's computation + Task 3's
selector — 5 measures total, matching `X1.VAR`'s real column set exactly).

**Placeholder scan:** none. Madogram's unconfirmed-formula status is stated explicitly (plan
header, Task 2 test comments, Step 6's calibration path) rather than hidden or asserted as fact.

**Type consistency:** `VariogramLagBin`'s new fields (Task 1) used identically by Task 2's
writer and Tasks 3-4's readers. `Project::computeVariogram`/`variogram()` signatures unchanged
from Plan 2 — this plan only changes what's *inside* `ComputeParams::directions` and
`VariogramLagBin`, not any public signature.

---

**Plan complete and saved to `docs/superpowers/plans/2026-07-22-variowin-reborn-multi-measure-variogram.md`.**