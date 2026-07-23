# VarioWin Reborn — Multi-Direction Auto-Fit for Anisotropy Estimation (Plan 14 of N) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Let a user auto-fit a genuine anisotropic model — nugget + each structure's `(sill,
rangeMajor, rangeMinor, angleDeg)` — jointly against experimental variograms computed in **multiple
directions simultaneously**, closing the gap explicitly deferred when Plan 11 (Anisotropic Model
Fitting) shipped GUI controls for setting anisotropy by hand but no way to auto-fit it. Design doc:
`docs/superpowers/specs/2026-07-23-variowin-reborn-anisotropic-autofit-design.md` — read it first,
especially the "angle parameterization" and "minimum-directions requirement" sections (the exact
math and validation rules this plan implements directly, no re-derivation here).

**Why this needs multiple directions (see design doc's Background for the full argument):** a
single direction's experimental variogram constrains only a reduced range along one bearing — it
cannot separate "small isotropic circle" from "large ellipse cut across its short axis." A 2D
anisotropy ellipse has 3 geometric degrees of freedom (`rangeMajor`, `rangeMinor`, `angleDeg`);
constraining all three requires experimental data from at least 3 directions spanning distinct
bearings, standard geostatistical practice.

**Key design decisions (see design doc for full rationale — implemented directly here, not
re-derived):**
- **Angle parameterization: `(cos 2*angleDeg, sin 2*angleDeg)` as two unconstrained raw LM
  parameters**, recovered via `angleDeg = 0.5*atan2(b,a)*180/pi` (wrapped into `[0,180)`) — not a
  direct bounded/clamped `angleDeg` parameter. This exploits `angleDeg`'s exact 180-degree
  periodicity (rotating a structure's axes 180 degrees leaves `evaluateStructureAnisotropic`'s
  output unchanged) to get a parameterization with **no boundary or wrap-around discontinuity at
  all** — a smooth, unconstrained 2D optimization variable, standard technique for periodic
  quantities.
- **Minimum 3 usable directions required**, enforced via `std::invalid_argument`, matching
  `autoFitUnivariate`'s existing validation-error convention exactly.
- **Residuals concatenate every usable lag bin across every direction**, each evaluated via
  `VariogramModel::evaluate(dx, dy)` (Plan 11's anisotropy-aware overload, not the isotropic
  `evaluate(lag)`), weighted by `pairCount` — the same per-lag weighting `autoFitUnivariate`
  already uses, extended unchanged across directions (no additional per-direction weighting).
- **`ModelType::Power` structures stay isotropic-fit** (sill + bounded-logistic exponent only, no
  rangeMinor/angle parameters) inside an otherwise-anisotropic model — Power's `rangeMajor` slot is
  reused as its exponent and has no anisotropy to fit, matching `evaluateStructureAnisotropic`'s
  own existing Power fallback.
- **GUI: the existing single "Auto-fit" button automatically uses the new anisotropic path once
  enough directions are configured**, falling back to today's isotropic single-direction behavior
  otherwise — no new button, matching how the same tab's chart/fit-score table already scale
  automatically with however many directions are configured. **One new `isotropicOnlyCheckBox_`
  toggle lets the user override that automatic choice**, forcing the isotropic single-direction
  path even when 3+ directions are configured (per project-owner request after initial review),
  for cases where a simpler/more conservative model is wanted despite having enough data for
  anisotropy.

**Architecture:** All new code lives in the already-existing `vw_model` module, in the
already-existing `auto_fit.cpp`/`auto_fit.hpp` files, alongside `autoFitUnivariate` — no new CMake
target, no new dependency, no new files. `ModelTabWidget::runAutoFit()` is extended (not replaced)
to pick between the two auto-fit functions based on how many usable directions the project's
computed variogram has AND whether the user has forced isotropic-only fitting via the one new
`isotropicOnlyCheckBox_` widget added to the Model tab; no new fitted-value GUI widgets are needed
since Plan 11 already added the Minor Range/Angle columns this plan writes fitted values into.

## Global Constraints

Same dual-platform practice as Plans 6-13:
- Windows: `cmake --build VarioWinReborn/build --config Debug` then `ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`.
- Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`.
- A task is not done until both pass. **No manual launching of `VarioWinReborn.exe`/the Linux
  binary** — `ctest` only.
- Starting ctest count is 28 (per the progress ledger, Plan 13 merged plus the pre-existing GDAL
  Plan 9 work on master). **This plan adds zero new CMake test executables/targets** — both tasks
  extend already-registered test executables (`test_auto_fit`/`AutoFitTest` in Task 1,
  `test_model_tab_widget`/`ModelTabWidgetTest` in Task 2) with new test cases. The total stays 28
  throughout this plan.
- **Angle-recovery test tolerance note:** `angleDeg` is periodic mod 180 — a fitted value of, say,
  `217.3` when the true angle is `37.3` is an EXACT match (`217.3 - 180 = 37.3`), not a bug. Tests
  that assert on recovered angle must compare via a wrapped difference (shown in Task 1's Step 1),
  not a raw subtraction.
- **If a synthetic-recovery test's initial guess needs tolerance/guess adjustment to converge
  cleanly once actually compiled and run** (this LM implementation has documented ill-conditioned-
  stall characteristics for certain geometries — see the progress ledger's Plan 8/10 notes on
  Power sill/exponent collinearity), follow the established precedent from those plans: investigate
  via a real trace/grid-search before changing anything, document the finding and why the fix is
  correct (not just "loosened until green"), and re-verify against the actually-compiled test — do
  not guess-and-check blindly.

**Dependency map:** Task 1 (`autoFitAnisotropic` core) blocks Task 2 (GUI wiring calls it).
Strictly sequential — small, shared-module-boundary work, same reasoning as every prior
small/sequential plan (e.g. Plan 12, Plan 13).

---

## Task 1: Multi-Direction Anisotropic Auto-Fit Core

**Files:**
- Modify: `VarioWinReborn/src/core/vw_model/include/vw/model/auto_fit.hpp`
- Modify: `VarioWinReborn/src/core/vw_model/src/auto_fit.cpp`
- Modify: `VarioWinReborn/tests/test_auto_fit.cpp`

**Interfaces:**
- Produces: `vw::model::FitStructureSpecAniso`, `vw::model::AutoFitAnisotropicParams`,
  `vw::model::kMinDirectionsForAnisotropicFit`, `vw::model::countUsableDirections(experimental,
  maxLag)`, `vw::model::autoFitAnisotropic(experimental, params)` (reuses the existing
  `vw::model::AutoFitResult` return type unchanged). Consumed by Task 2's
  `ModelTabWidget::runAutoFit()`.

- [ ] **Step 1: Write the failing tests**

Add these `using` declarations to the top of `VarioWinReborn/tests/test_auto_fit.cpp`, alongside
the existing ones:

```cpp
using vw::ExperimentalVariogram;
using vw::model::AutoFitAnisotropicParams;
using vw::model::autoFitAnisotropic;
using vw::model::countUsableDirections;
using vw::model::FitStructureSpecAniso;
using vw::model::kMinDirectionsForAnisotropicFit;
```

Add this helper inside the existing anonymous namespace in the same file, right after the existing
`syntheticFrom` helper:

```cpp
// Multi-direction generalization of syntheticFrom above: builds noiseless
// synthetic data across several directions from a known (possibly
// anisotropic) model, using the anisotropy-aware evaluate(dx, dy) overload so
// a genuinely elliptical trueModel produces direction-dependent curves, not a
// circular one.
ExperimentalVariogram syntheticMultiDirectionFrom(const VariogramModel& model,
                                                   const std::vector<double>& directionsDeg,
                                                   int numLags, double lagSpacing) {
    std::vector<DirectionalVariogram> directions;
    for (double dirDeg : directionsDeg) {
        DirectionalVariogram dv;
        dv.directionDeg = dirDeg;
        const double dirRad = dirDeg * 3.14159265358979323846 / 180.0;
        for (int i = 1; i <= numLags; ++i) {
            const double lag = i * lagSpacing;
            VariogramLagBin bin;
            bin.pairCount = 100;
            bin.meanDistance = lag;
            bin.variogramValue = model.evaluate(lag * std::cos(dirRad), lag * std::sin(dirRad));
            dv.lags.push_back(bin);
        }
        directions.push_back(dv);
    }
    return ExperimentalVariogram(directions);
}
```

Add these test methods inside `TestAutoFit`, right after the existing
`powerModelDoesNotOverflowFromABadlyWrongInitialGuess` test, before the closing `};`:

```cpp
    void recoversKnownAnisotropicParametersFromMultipleDirections() {
        // Deliberately non-trivial: unequal major/minor ranges and a rotation
        // angle that is neither 0 nor 90 degrees. An axis-aligned angle could
        // accidentally "pass" even with a broken angle parameterization (e.g.
        // one that only handles angleDeg==0 correctly by coincidence) --
        // 37 degrees has no such special structure and genuinely exercises
        // the atan2-based recovery.
        VariogramModel trueModel;
        trueModel.setNugget(1.5);
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 10.0, 120.0, 40.0, 37.0});

        auto synthetic = syntheticMultiDirectionFrom(trueModel, {0.0, 45.0, 90.0, 135.0}, 10, 15.0);

        AutoFitAnisotropicParams params;
        params.initialNugget = 0.3; // deliberately wrong
        // Deliberately wrong AND isotropic seed (rangeMinor == rangeMajor,
        // angle == 0) -- proves the optimizer actually discovers the
        // anisotropy, not just refines an already-anisotropic guess.
        params.structures.push_back({ModelType::Spherical, 4.0, 60.0, 60.0, 0.0});
        params.maxIterations = 400;

        auto result = autoFitAnisotropic(synthetic, params);

        QVERIFY(qAbs(result.model.nugget() - 1.5) < 0.05);
        QVERIFY(qAbs(result.model.structures()[0].sill - 10.0) < 0.05);
        QVERIFY(qAbs(result.model.structures()[0].rangeMajor - 120.0) < 1.5);
        QVERIFY(qAbs(result.model.structures()[0].rangeMinor - 40.0) < 1.5);

        // Angle is periodic mod 180 -- e.g. a recovered 217.0 is an EXACT
        // match to a true angle of 37.0 (217 - 180 == 37). Compare via the
        // wrapped difference, not a raw subtraction.
        double angleDiff = std::fmod(result.model.structures()[0].angleDeg - 37.0, 180.0);
        if (angleDiff < 0.0) angleDiff += 180.0;
        if (angleDiff > 90.0) angleDiff -= 180.0;
        QVERIFY(qAbs(angleDiff) < 1.0);

        QVERIFY(result.finalCost < 1e-4);
    }

    void recoversAnisotropicAndPowerStructuresTogether() {
        // A Power structure alongside an anisotropic Spherical one -- Power
        // must stay isotropic-fit (no rangeMinor/angle parameters at all),
        // matching evaluate(dx,dy)'s own existing Power fallback.
        VariogramModel trueModel;
        trueModel.setNugget(0.5);
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 6.0, 90.0, 30.0, 60.0});
        trueModel.addStructure(NestedStructure{ModelType::Power, 1.0, 0.8, 0.8, 0.0});

        auto synthetic = syntheticMultiDirectionFrom(trueModel, {0.0, 60.0, 120.0}, 8, 12.0);

        AutoFitAnisotropicParams params;
        params.initialNugget = 0.1;
        params.structures.push_back({ModelType::Spherical, 3.0, 50.0, 50.0, 10.0});
        params.structures.push_back({ModelType::Power, 0.5, 1.0, 1.0, 0.0}); // rangeMinor/angle
                                                                              // ignored for Power
        params.maxIterations = 400;

        auto result = autoFitAnisotropic(synthetic, params);

        QVERIFY(qAbs(result.model.structures()[0].sill - 6.0) < 0.2);
        QVERIFY(qAbs(result.model.structures()[0].rangeMajor - 90.0) < 3.0);
        QVERIFY(qAbs(result.model.structures()[0].rangeMinor - 30.0) < 3.0);
        QVERIFY(qAbs(result.model.structures()[1].sill - 1.0) < 0.1);
        QVERIFY(qAbs(result.model.structures()[1].rangeMajor - 0.8) < 0.05); // Power's exponent
        // Power stays isotropic-fit: rangeMinor mirrors rangeMajor, angle
        // stays exactly 0, exactly like evaluate(dx,dy)'s existing Power
        // fallback and buildModel's existing isotropic construction.
        QCOMPARE(result.model.structures()[1].rangeMinor, result.model.structures()[1].rangeMajor);
        QCOMPARE(result.model.structures()[1].angleDeg, 0.0);
    }

    void throwsWhenFewerThanThreeUsableDirections() {
        VariogramModel trueModel;
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 5.0, 80.0, 40.0, 20.0});
        auto synthetic = syntheticMultiDirectionFrom(trueModel, {0.0, 90.0, 45.0}, 10, 15.0);

        // Zero out the third direction's pair counts so it doesn't count as
        // "usable" -- proves the check counts USABLE directions (matching
        // countUsableDirections), not just how many DirectionalVariogram
        // entries happen to exist in the container.
        std::vector<DirectionalVariogram> directions(synthetic.directions().begin(),
                                                       synthetic.directions().end());
        for (auto& bin : directions[2].lags) bin.pairCount = 0;
        ExperimentalVariogram onlyTwoUsable(directions);

        AutoFitAnisotropicParams params;
        params.structures.push_back({ModelType::Spherical, 5.0, 80.0, 80.0, 0.0});
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, autoFitAnisotropic(onlyTwoUsable, params));
    }

    void throwsOnEmptyStructuresAniso() {
        ExperimentalVariogram empty;
        AutoFitAnisotropicParams params; // no structures added
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, autoFitAnisotropic(empty, params));
    }

    void throwsWhenTooFewUsableLagsForParameterCount() {
        VariogramModel trueModel;
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 5.0, 80.0, 40.0, 20.0});
        // Only 1 lag per direction * 3 directions = 3 usable lags total, but
        // a single anisotropic Spherical structure needs 1 (nugget) + 5
        // (sill, rangeMajor, rangeMinor, 2 angle components) = 6 free
        // parameters.
        auto synthetic = syntheticMultiDirectionFrom(trueModel, {0.0, 60.0, 120.0}, 1, 20.0);

        AutoFitAnisotropicParams params;
        params.structures.push_back({ModelType::Spherical, 5.0, 80.0, 80.0, 0.0});
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, autoFitAnisotropic(synthetic, params));
    }

    void countUsableDirectionsRespectsPairCountAndMaxLag() {
        VariogramModel trueModel;
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 5.0, 80.0, 40.0, 20.0});
        auto synthetic =
            syntheticMultiDirectionFrom(trueModel, {0.0, 45.0, 90.0}, 5, 20.0); // lags 20..100

        std::vector<DirectionalVariogram> directions(synthetic.directions().begin(),
                                                       synthetic.directions().end());
        for (auto& bin : directions[1].lags) bin.pairCount = 0; // direction 1 becomes unusable
        ExperimentalVariogram experimental(directions);

        QCOMPARE(countUsableDirections(experimental, 0.0), 2); // directions 0 and 2 usable

        // maxLag=15 filters every lag (all >= 20) out of every direction, including the two
        // still nominally "usable" by pairCount.
        QCOMPARE(countUsableDirections(experimental, 15.0), 0);
    }
```

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_auto_fit`
Expected: FAIL — `vw::model::autoFitAnisotropic`, `AutoFitAnisotropicParams`,
`FitStructureSpecAniso`, `countUsableDirections`, and `kMinDirectionsForAnisotropicFit` don't exist
yet.

- [ ] **Step 3: Extend `auto_fit.hpp`**

In `VarioWinReborn/src/core/vw_model/include/vw/model/auto_fit.hpp`, add the following right after
the existing `AutoFitResult autoFitUnivariate(...)` declaration and its doc comment, before the
closing `} // namespace vw::model`:

```cpp
struct FitStructureSpecAniso {
    vw::ModelType type;
    double initialSill;
    double initialRangeMajor;
    double initialRangeMinor; // ignored (physically meaningless) for ModelType::Power
    double initialAngleDeg;   // ignored (physically meaningless) for ModelType::Power
};

struct AutoFitAnisotropicParams {
    double initialNugget = 0.0;
    std::vector<FitStructureSpecAniso> structures;
    // Only experimental lags with meanDistance <= maxLag are used; <= 0 means
    // no limit (use every lag with pairCount > 0), same convention as
    // AutoFitParams::maxLag.
    double maxLag = 0.0;
    int maxIterations = 200;
};

// Minimum number of distinct USABLE directions required to constrain a 2D
// anisotropy ellipse (rangeMajor, rangeMinor, angleDeg -- 3 geometric degrees
// of freedom per structure). A single direction constrains only a reduced
// range along its own bearing (cannot separate ellipse size from ellipse
// orientation); two directions are still generally underdetermined for a
// free rotation angle. See the design doc's "minimum-directions requirement"
// section for the full derivation.
inline constexpr int kMinDirectionsForAnisotropicFit = 3;

// Counts how many of `experimental`'s directions have at least one usable lag
// bin (pairCount > 0, and within maxLag if maxLag > 0). "Usable" here matches
// autoFitAnisotropic's own internal filtering exactly, so a caller (e.g. the
// GUI) can decide whether autoFitAnisotropic is applicable
// (>= kMinDirectionsForAnisotropicFit) before calling it, without needing to
// catch-and-fall-back on its std::invalid_argument.
int countUsableDirections(const vw::ExperimentalVariogram& experimental, double maxLag);

// Fits nugget + each structure's (sill, rangeMajor, rangeMinor, angleDeg) via
// Levenberg-Marquardt, jointly against EVERY usable direction in
// `experimental` simultaneously (unlike autoFitUnivariate, which only ever
// sees one direction) -- the only way to constrain a genuine 2D anisotropy
// ellipse, since a single direction cannot separate ellipse size from ellipse
// orientation. Each residual uses VariogramModel::evaluate(dx, dy) (the
// anisotropy-aware overload from Plan 11) with (dx, dy) derived from that
// lag's own direction angle and distance, weighted by pairCount exactly as
// autoFitUnivariate weights its own single-direction residuals -- no
// additional per-direction weighting is applied. ModelType::Power structures
// have no physically-meaningful anisotropy (rangeMajor is reused as the
// exponent) and are fit exactly as autoFitUnivariate fits them (sill +
// bounded exponent only, no rangeMinor/angleDeg parameters), matching
// VariogramModel::evaluate(dx,dy)'s own existing Power fallback to isotropic.
//
// Angle parameterization: internally optimizes (cos 2*angleDeg, sin
// 2*angleDeg) as two unconstrained raw parameters (recovered via atan2/2,
// wrapped into [0,180)), not angleDeg directly -- exploits angleDeg's exact
// 180-degree periodicity under geometric anisotropy to get a smooth,
// boundary-free unconstrained optimization variable. See the design doc's
// "angle parameterization" section for the full justification.
//
// Throws std::invalid_argument if params.structures is empty, if fewer than
// kMinDirectionsForAnisotropicFit usable directions exist in `experimental`,
// or if fewer usable lags (summed across all directions) exist than free
// parameters (1 + sum of 2-per-Power-structure or 5-per-other-structure).
AutoFitResult autoFitAnisotropic(const vw::ExperimentalVariogram& experimental,
                                  const AutoFitAnisotropicParams& params);
```

- [ ] **Step 4: Extend `auto_fit.cpp`**

In `VarioWinReborn/src/core/vw_model/include/vw/model/auto_fit.hpp`... (n/a, this step is
`auto_fit.cpp`). Add `#include <string>` to the includes at the top of
`VarioWinReborn/src/core/vw_model/src/auto_fit.cpp`, alongside the existing `<algorithm>`,
`<cmath>`, `<stdexcept>`.

Inside the existing anonymous namespace, right after the existing `computeJacobian` function and
before the closing `} // namespace`, add:

```cpp
struct FitLagAniso {
    double dx;
    double dy;
    double value;
    double weight;
};

std::size_t numParamsForAniso(const std::vector<vw::ModelType>& types) {
    std::size_t n = 1; // nugget
    for (const auto type : types) {
        n += (type == vw::ModelType::Power) ? 2 : 5;
    }
    return n;
}

// theta -> anisotropic VariogramModel. Layout per structure: Power gets
// [sill_raw, exponent_raw] (2 slots, same square/logistic reparameterization
// as buildModel above). Every other type gets [sill_raw, rangeMajor_raw,
// rangeMinor_raw, angle_a, angle_b] (5 slots) -- angle_a/angle_b are
// cos(2*angleDeg)/sin(2*angleDeg), unconstrained, recovered via atan2/2 (see
// auto_fit.hpp's autoFitAnisotropic doc comment for why).
vw::VariogramModel buildModelAniso(const std::vector<double>& theta,
                                    const std::vector<vw::ModelType>& types) {
    vw::VariogramModel model;
    model.setNugget(theta[0] * theta[0]);

    std::size_t idx = 1;
    for (const auto type : types) {
        vw::NestedStructure structure;
        structure.type = type;
        if (type == vw::ModelType::Power) {
            structure.sill = theta[idx] * theta[idx];
            const double exponent = 2.0 / (1.0 + std::exp(-theta[idx + 1]));
            structure.rangeMajor = exponent;
            structure.rangeMinor = exponent;
            structure.angleDeg = 0.0;
            idx += 2;
        } else {
            structure.sill = theta[idx] * theta[idx];
            structure.rangeMajor = theta[idx + 1] * theta[idx + 1];
            structure.rangeMinor = theta[idx + 2] * theta[idx + 2];
            const double a = theta[idx + 3];
            const double b = theta[idx + 4];
            double angleRad = 0.5 * std::atan2(b, a);
            double angleDeg = angleRad * 180.0 / 3.14159265358979323846;
            if (angleDeg < 0.0) angleDeg += 180.0;
            structure.angleDeg = angleDeg;
            idx += 5;
        }
        model.addStructure(structure);
    }
    return model;
}

std::vector<double> computeResidualsAniso(const std::vector<double>& theta,
                                           const std::vector<vw::ModelType>& types,
                                           const std::vector<FitLagAniso>& lags) {
    const auto model = buildModelAniso(theta, types);
    std::vector<double> residuals(lags.size());
    for (std::size_t i = 0; i < lags.size(); ++i) {
        const double modelValue = model.evaluate(lags[i].dx, lags[i].dy);
        residuals[i] = std::sqrt(lags[i].weight) * (modelValue - lags[i].value);
    }
    return residuals;
}

std::vector<std::vector<double>> computeJacobianAniso(const std::vector<double>& theta,
                                                        const std::vector<vw::ModelType>& types,
                                                        const std::vector<FitLagAniso>& lags) {
    const std::size_t m = lags.size();
    const std::size_t n = theta.size();
    std::vector<std::vector<double>> J(m, std::vector<double>(n, 0.0));

    for (std::size_t j = 0; j < n; ++j) {
        const double h = std::max(1e-6, 1e-6 * std::abs(theta[j]));
        std::vector<double> thetaPlus = theta;
        std::vector<double> thetaMinus = theta;
        thetaPlus[j] += h;
        thetaMinus[j] -= h;

        const auto rPlus = computeResidualsAniso(thetaPlus, types, lags);
        const auto rMinus = computeResidualsAniso(thetaMinus, types, lags);

        for (std::size_t i = 0; i < m; ++i) {
            J[i][j] = (rPlus[i] - rMinus[i]) / (2.0 * h);
        }
    }
    return J;
}
```

Then, right after the existing `autoFitUnivariate` function's closing `}` (still inside
`namespace vw::model`, before the final `} // namespace vw::model`), add:

```cpp
int countUsableDirections(const vw::ExperimentalVariogram& experimental, double maxLag) {
    int count = 0;
    for (const auto& direction : experimental.directions()) {
        bool usable = false;
        for (const auto& bin : direction.lags) {
            if (bin.pairCount == 0) continue;
            if (maxLag > 0.0 && bin.meanDistance > maxLag) continue;
            usable = true;
            break;
        }
        if (usable) ++count;
    }
    return count;
}

AutoFitResult autoFitAnisotropic(const vw::ExperimentalVariogram& experimental,
                                  const AutoFitAnisotropicParams& params) {
    if (params.structures.empty()) {
        throw std::invalid_argument("autoFitAnisotropic: at least one structure is required");
    }

    const int usableDirections = countUsableDirections(experimental, params.maxLag);
    if (usableDirections < kMinDirectionsForAnisotropicFit) {
        throw std::invalid_argument(
            "autoFitAnisotropic: at least " + std::to_string(kMinDirectionsForAnisotropicFit) +
            " directions with usable lags are required to constrain a 2D anisotropy ellipse "
            "(found " + std::to_string(usableDirections) + ")");
    }

    std::vector<FitLagAniso> lags;
    for (const auto& direction : experimental.directions()) {
        const double dirRad = direction.directionDeg * 3.14159265358979323846 / 180.0;
        const double cosDir = std::cos(dirRad);
        const double sinDir = std::sin(dirRad);
        for (const auto& bin : direction.lags) {
            if (bin.pairCount == 0) continue;
            if (params.maxLag > 0.0 && bin.meanDistance > params.maxLag) continue;
            lags.push_back({bin.meanDistance * cosDir, bin.meanDistance * sinDir,
                             bin.variogramValue, static_cast<double>(bin.pairCount)});
        }
    }

    std::vector<vw::ModelType> types;
    for (const auto& spec : params.structures) types.push_back(spec.type);
    const std::size_t numParams = numParamsForAniso(types);

    if (lags.size() < numParams) {
        throw std::invalid_argument(
            "autoFitAnisotropic: not enough usable experimental lags (across all directions) "
            "for the requested number of parameters");
    }

    std::vector<double> theta(numParams);
    theta[0] = std::sqrt(std::max(1e-6, params.initialNugget));
    std::size_t idx = 1;
    for (const auto& spec : params.structures) {
        theta[idx] = std::sqrt(std::max(1e-6, spec.initialSill));
        if (spec.type == vw::ModelType::Power) {
            const double e0 = std::clamp(spec.initialRangeMajor, 0.01, 1.99);
            theta[idx + 1] = std::log(e0 / (2.0 - e0));
            idx += 2;
        } else {
            theta[idx + 1] = std::sqrt(std::max(1e-6, spec.initialRangeMajor));
            theta[idx + 2] = std::sqrt(std::max(1e-6, spec.initialRangeMinor));
            const double angleRad0 = spec.initialAngleDeg * 3.14159265358979323846 / 180.0;
            theta[idx + 3] = std::cos(2.0 * angleRad0);
            theta[idx + 4] = std::sin(2.0 * angleRad0);
            idx += 5;
        }
    }

    auto residuals = computeResidualsAniso(theta, types, lags);
    double cost = costFromResiduals(residuals);

    double lambda = 1e-3;
    const double nu = 2.0;
    bool converged = false;
    int iter = 0;

    for (; iter < params.maxIterations; ++iter) {
        auto J = computeJacobianAniso(theta, types, lags);

        const std::size_t n = numParams;
        std::vector<std::vector<double>> JtJ(n, std::vector<double>(n, 0.0));
        std::vector<double> Jtr(n, 0.0);
        for (std::size_t i = 0; i < lags.size(); ++i) {
            for (std::size_t a = 0; a < n; ++a) {
                Jtr[a] += J[i][a] * residuals[i];
                for (std::size_t b = 0; b < n; ++b) {
                    JtJ[a][b] += J[i][a] * J[i][b];
                }
            }
        }

        bool stepAccepted = false;
        for (int attempt = 0; attempt < 30 && !stepAccepted; ++attempt) {
            std::vector<std::vector<double>> A = JtJ;
            for (std::size_t d = 0; d < n; ++d) {
                A[d][d] += lambda * std::max(JtJ[d][d], 1e-12);
            }
            std::vector<double> negJtr(n);
            for (std::size_t a = 0; a < n; ++a) negJtr[a] = -Jtr[a];

            std::vector<double> delta;
            try {
                delta = solveLinearSystem(A, negJtr);
            } catch (const std::runtime_error&) {
                lambda *= nu;
                continue;
            }

            std::vector<double> newTheta(n);
            for (std::size_t a = 0; a < n; ++a) newTheta[a] = theta[a] + delta[a];

            auto newResiduals = computeResidualsAniso(newTheta, types, lags);
            const double newCost = costFromResiduals(newResiduals);

            if (newCost < cost) {
                theta = newTheta;
                residuals = newResiduals;
                const double improvement = cost - newCost;
                cost = newCost;
                lambda = std::max(lambda / nu, 1e-12);
                stepAccepted = true;
                if (improvement < 1e-12 * (cost + 1e-12)) {
                    converged = true;
                }
            } else {
                lambda *= nu;
            }
        }

        if (!stepAccepted || converged) {
            break;
        }
    }

    AutoFitResult result;
    result.model = buildModelAniso(theta, types);
    result.finalCost = cost;
    result.iterations = iter;
    result.converged = converged;
    return result;
}
```

(No CMake changes needed — `auto_fit.cpp` is already part of `vw_model`'s existing source list.)

- [ ] **Step 5: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R AutoFitTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_auto_fit && cd build-linux && ctest --output-on-failure -R AutoFitTest"`
Expected on both: `100% tests passed`.

If `recoversKnownAnisotropicParametersFromMultipleDirections` or
`recoversAnisotropicAndPowerStructuresTogether` fail to converge within the stated tolerances from
the initial guesses given, investigate via a real trace/grid-search (not guessing) before adjusting
either the initial guess or the tolerance — follow the exact precedent set by Plan 8's/Plan 10's
`recoversKnownPowerModelExponent` investigation (documented in the progress ledger and
`.superpowers/sdd/task-3-bugfix-report.md`), and document what was found and why the adjustment is
correct, re-verified against the actually-compiled test.

Then the full suite on both platforms:
Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 28`.

- [ ] **Step 6: Commit**

```bash
git add VarioWinReborn/src/core/vw_model/include/vw/model/auto_fit.hpp VarioWinReborn/src/core/vw_model/src/auto_fit.cpp VarioWinReborn/tests/test_auto_fit.cpp
git commit -m "feat(model): add autoFitAnisotropic (multi-direction LM fit for anisotropy)"
```

---

## Task 2: Model Tab GUI — Auto-fit Uses All Configured Directions

**Files:**
- Modify: `VarioWinReborn/src/gui/ModelTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/ModelTabWidget.cpp`
- Modify: `VarioWinReborn/tests/test_model_tab_widget.cpp`

**Interfaces:**
- Consumes: Task 1's `vw::model::autoFitAnisotropic`, `vw::model::AutoFitAnisotropicParams`,
  `vw::model::countUsableDirections`, `vw::model::kMinDirectionsForAnisotropicFit`.
- Modifies: `ModelTabWidget::runAutoFit()`'s existing body (public slot signature unchanged — same
  `bool runAutoFit()`; the Minor Range/Angle columns already exist from Plan 11 and are still what
  this task writes fitted values into).
- Produces: one new private member, `QCheckBox* isotropicOnlyCheckBox_` (objectName
  `"isotropicOnlyCheckBox"`, matching this file's existing `findChild`-by-objectName convention for
  `nuggetSpin_`/`maxLagSpin_`/`structureTable_`/etc.), added to `ModelTabWidget.hpp`'s private
  section and constructed/wired into the existing button row alongside `autoFitButton_` in
  `ModelTabWidget.cpp`'s constructor. Read (not consumed by other files) by `runAutoFit()`'s
  decision logic below.

- [ ] **Step 1: Write the failing tests**

Add `#include <QCheckBox>` to `VarioWinReborn/tests/test_model_tab_widget.cpp`'s existing include
block at the top of the file, alongside the existing `#include <QComboBox>`/`#include
<QDoubleSpinBox>`/etc. (needed for the new test's `findChild<QCheckBox*>` below).

Add these three test methods to `VarioWinReborn/tests/test_model_tab_widget.cpp`, inside
`TestModelTabWidget`, right after the existing `autoFitUpdatesSpinBoxesTowardBetterFit` test:

```cpp
    void autoFitFallsBackToIsotropicWithFewerThanThreeDirections() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 200.0;
        vparams.numLags = 8;
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5},
                               vw::variogram::DirectionalParams{90.0, 22.5}}; // only 2 directions
        QVERIFY(project.computeVariogram(vparams));

        ModelTabWidget widget(&project);
        widget.addStructure();
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        auto* minorRangeSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 3));
        auto* angleSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 4));
        const double minorRangeBefore = minorRangeSpin->value();
        const double angleBefore = angleSpin->value();

        QVERIFY(widget.runAutoFit());

        // Isotropic fallback path (existing behavior, unchanged): Minor
        // Range/Angle are never touched by autoFitUnivariate.
        QCOMPARE(minorRangeSpin->value(), minorRangeBefore);
        QCOMPARE(angleSpin->value(), angleBefore);
    }

    void autoFitUsesAnisotropicPathWithThreeOrMoreDirections() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 200.0;
        vparams.numLags = 8;
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5},
                               vw::variogram::DirectionalParams{60.0, 22.5},
                               vw::variogram::DirectionalParams{120.0, 22.5}};
        QVERIFY(project.computeVariogram(vparams));

        ModelTabWidget widget(&project);
        widget.addStructure();
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        auto* minorRangeSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 3));
        auto* angleSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 4));
        minorRangeSpin->setValue(50.0); // deliberately different from the default rangeSpin=100.0
        angleSpin->setValue(10.0);      // deliberately non-zero

        QVERIFY(widget.runAutoFit());

        // Anisotropic path ran: at least one of Minor Range/Angle moved away
        // from the deliberately-set pre-fit values.
        QVERIFY(qAbs(minorRangeSpin->value() - 50.0) > 0.01 ||
                qAbs(angleSpin->value() - 10.0) > 0.01);
        QVERIFY(project.hasModel());
    }

    void autoFitForcedIsotropicWhenIsotropicOnlyCheckedDespiteThreeOrMoreDirections() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 200.0;
        vparams.numLags = 8;
        // Same 3 directions as autoFitUsesAnisotropicPathWithThreeOrMoreDirections above --
        // proves the anisotropic path WOULD run here too (enough directions are configured) if
        // not for the checkbox forcing isotropic-only below.
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5},
                               vw::variogram::DirectionalParams{60.0, 22.5},
                               vw::variogram::DirectionalParams{120.0, 22.5}};
        QVERIFY(project.computeVariogram(vparams));

        ModelTabWidget widget(&project);
        widget.addStructure();
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        auto* minorRangeSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 3));
        auto* angleSpin = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 4));
        minorRangeSpin->setValue(50.0); // deliberately different from Sill/Range's fitted value --
                                         // proves the forced-isotropic branch actively overwrites
                                         // it to declare true isotropy, not just happens to agree
        angleSpin->setValue(10.0);      // deliberately non-zero, same reason

        auto* isotropicOnlyCheckBox = widget.findChild<QCheckBox*>("isotropicOnlyCheckBox");
        QVERIFY(isotropicOnlyCheckBox != nullptr);
        QVERIFY(!isotropicOnlyCheckBox->isChecked()); // unchecked by default -- preserves the
                                                       // existing automatic behavior (including
                                                       // both tests above) for every caller that
                                                       // never touches the checkbox
        isotropicOnlyCheckBox->setChecked(true);

        QVERIFY(widget.runAutoFit());

        QVERIFY(project.hasModel());
        const auto& structure = project.model()->structures()[0];
        // The forced-isotropic branch declares TRUE isotropy explicitly: rangeMinor is synced to
        // the freshly fitted rangeMajor and angleDeg is reset to 0 -- proving the checkbox
        // actually suppressed the anisotropic path (which, per the test above using these same 3
        // directions, would otherwise have moved Minor Range/Angle away from an isotropic state),
        // not just that it exists as an inert widget.
        QCOMPARE(structure.rangeMinor, structure.rangeMajor);
        QCOMPARE(structure.angleDeg, 0.0);
        QCOMPARE(minorRangeSpin->value(), structure.rangeMajor);
        QCOMPARE(angleSpin->value(), 0.0);
    }
```

- [ ] **Step 2: Run tests to verify they fail (or pass vacuously)**

Run: `cmake --build VarioWinReborn/build --target test_model_tab_widget`
Before Step 3/Step 4's changes, this FAILS TO COMPILE — `widget.findChild<QCheckBox*>` in the new
`autoFitForcedIsotropicWhenIsotropicOnlyCheckedDespiteThreeOrMoreDirections` test refers to a
checkbox that doesn't exist yet. Once Step 3/Step 4 add `isotropicOnlyCheckBox_` (so the test file
compiles again), the picture is: `autoFitFallsBackToIsotropicWithFewerThanThreeDirections` already
passes (current behavior never touches Minor Range/Angle regardless of direction count);
`autoFitUsesAnisotropicPathWithThreeOrMoreDirections` FAILS — the current `runAutoFit()` always
calls the single-direction isotropic `autoFitUnivariate`, which never writes to Minor Range/Angle,
so those two spin boxes stay exactly at their deliberately-set pre-fit values (`50.0`/`10.0`) and
the `QVERIFY(... > 0.01 || ... > 0.01)` fails; and the new
`autoFitForcedIsotropicWhenIsotropicOnlyCheckedDespiteThreeOrMoreDirections` FAILS too — checking
the checkbox has no effect yet on `runAutoFit()`'s decision logic, so the anisotropic path still
runs and `structure.rangeMinor`/`structure.angleDeg` don't match the asserted isotropic values.

- [ ] **Step 3: Add the `isotropicOnlyCheckBox_` member and update the doc comment on
  `runAutoFit()`, both in `ModelTabWidget.hpp`**

Add `class QCheckBox;` to the forward-declaration block at the top of the file, alongside the
existing `class QDoubleSpinBox;`/`class QTableWidget;`/etc.:

```cpp
class Project;
class QCheckBox;
class QDoubleSpinBox;
class QTableWidget;
class QPushButton;
class QLabel;
class LineChartWidget;
```

Add `QCheckBox* isotropicOnlyCheckBox_;` to the private section, right after the existing
`autoFitButton_` member:

```cpp
private:
    Project* project_;
    QDoubleSpinBox* nuggetSpin_;
    QTableWidget* structureTable_;
    QDoubleSpinBox* maxLagSpin_;
    QPushButton* addButton_;
    QPushButton* removeButton_;
    QPushButton* exportButton_;
    QPushButton* autoFitButton_;
    QCheckBox* isotropicOnlyCheckBox_;
    QLabel* statusLabel_;
    LineChartWidget* chart_;
    QTableWidget* fitScoreTable_;
    QPushButton* crossValidateButton_;
    QTableWidget* cvResultsTable_;
    QLabel* cvSummaryLabel_;
};
```

Then replace the `runAutoFit()` doc comment:

```cpp
    // Runs Levenberg-Marquardt auto-fit against the first direction of the
    // project's computed variogram, using each structure row's current type
    // and sill/range values as initial guesses, and writes the fitted values
    // back into nuggetSpin_/structureTable_. Returns false (nothing changed)
    // if there is no variogram yet or no structures to fit.
    bool runAutoFit();
```

with:

```cpp
    // Runs Levenberg-Marquardt auto-fit, using each structure row's current
    // type/sill/range/minorRange/angle values as initial guesses, and writes
    // the fitted values back into nuggetSpin_/structureTable_. When the
    // project's computed variogram has at least
    // vw::model::kMinDirectionsForAnisotropicFit usable directions AND
    // isotropicOnlyCheckBox_ is unchecked, fits a genuine anisotropic model
    // (sill, rangeMajor, rangeMinor, angleDeg per structure) jointly against
    // ALL of them via autoFitAnisotropic -- writing all four Minor
    // Range/Angle columns, not just Sill/Range. Otherwise (fewer than
    // kMinDirectionsForAnisotropicFit usable directions, OR
    // isotropicOnlyCheckBox_ is checked -- an explicit user override that
    // always wins regardless of direction count) falls back to the original
    // single-direction isotropic autoFitUnivariate against directions()[0].
    // In that fallback case, if isotropicOnlyCheckBox_ was checked, Minor
    // Range/Angle are additionally reset to declare true isotropy
    // (rangeMinor = the freshly fitted rangeMajor, angleDeg = 0); if the
    // fallback instead happened only because there weren't enough usable
    // directions, Minor Range/Angle are left untouched, unchanged from
    // before this plan. Returns false (nothing changed) if there is no
    // variogram yet or no structures to fit.
    bool runAutoFit();
```

- [ ] **Step 4: Construct and wire the checkbox in `ModelTabWidget.cpp`'s constructor**

Add `#include <QCheckBox>` to the includes at the top of `ModelTabWidget.cpp`, alongside the
existing `#include <QComboBox>`.

In `ModelTabWidget::ModelTabWidget(...)`, right after the existing `crossValidateButton_ = new
QPushButton("Cross-Validate", this);` line, add:

```cpp
    isotropicOnlyCheckBox_ = new QCheckBox("Force isotropic fit", this);
    isotropicOnlyCheckBox_->setObjectName("isotropicOnlyCheckBox");
    isotropicOnlyCheckBox_->setToolTip(
        "When checked, Auto-fit always uses the simpler single-direction isotropic fit, even if "
        "3+ directions are configured and an anisotropic fit would otherwise be used.");
```

Then, in the existing `buttonRow` construction, add it right after `autoFitButton_` (before
`crossValidateButton_`), matching the row's existing left-to-right ordering:

```cpp
    auto* buttonRow = new QHBoxLayout;
    buttonRow->addWidget(addButton_);
    buttonRow->addWidget(removeButton_);
    buttonRow->addWidget(exportButton_);
    buttonRow->addWidget(autoFitButton_);
    buttonRow->addWidget(isotropicOnlyCheckBox_);
    buttonRow->addWidget(crossValidateButton_);
```

No `connect(...)` is needed for `isotropicOnlyCheckBox_` — unlike `nuggetSpin_`/the structure-row
spin boxes, checking/unchecking it doesn't itself change the current model (`rebuildModel()` isn't
triggered), it only affects what `runAutoFit()` does the next time the user clicks "Auto-fit".

- [ ] **Step 5: Replace `runAutoFit()`'s body in `ModelTabWidget.cpp`**

Replace the entire existing `bool ModelTabWidget::runAutoFit() { ... }` function with:

```cpp
bool ModelTabWidget::runAutoFit() {
    if (!project_->hasVariogram() || project_->variogram()->directions().empty()) {
        statusLabel_->setText("Auto-fit failed: compute a variogram in the Variogram tab first.");
        return false;
    }
    if (structureTable_->rowCount() == 0) {
        statusLabel_->setText("Auto-fit failed: add at least one structure first.");
        return false;
    }

    const double maxLag = maxLagSpin_->value();
    const int usableDirections = vw::model::countUsableDirections(*project_->variogram(), maxLag);

    if (usableDirections >= vw::model::kMinDirectionsForAnisotropicFit &&
        !isotropicOnlyCheckBox_->isChecked()) {
        vw::model::AutoFitAnisotropicParams params;
        params.initialNugget = nuggetSpin_->value();
        params.maxLag = maxLag;

        for (int row = 0; row < structureTable_->rowCount(); ++row) {
            auto* typeCombo =
                qobject_cast<QComboBox*>(structureTable_->cellWidget(row, kColumnType));
            auto* sillSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnSill));
            auto* rangeSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRange));
            auto* minorRangeSpin = qobject_cast<QDoubleSpinBox*>(
                structureTable_->cellWidget(row, kColumnMinorRange));
            auto* angleSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAngle));
            params.structures.push_back({modelTypeForComboIndex(typeCombo->currentIndex()),
                                          sillSpin->value(), rangeSpin->value(),
                                          minorRangeSpin->value(), angleSpin->value()});
        }

        vw::model::AutoFitResult result;
        try {
            result = vw::model::autoFitAnisotropic(*project_->variogram(), params);
        } catch (const std::exception& e) {
            statusLabel_->setText("Auto-fit failed: " + QString::fromStdString(e.what()));
            return false;
        }

        nuggetSpin_->setValue(result.model.nugget());
        for (int row = 0; row < structureTable_->rowCount(); ++row) {
            const auto& structure = result.model.structures()[static_cast<std::size_t>(row)];
            auto* sillSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnSill));
            auto* rangeSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRange));
            auto* minorRangeSpin = qobject_cast<QDoubleSpinBox*>(
                structureTable_->cellWidget(row, kColumnMinorRange));
            auto* angleSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAngle));
            sillSpin->setValue(structure.sill);
            rangeSpin->setValue(structure.rangeMajor);
            minorRangeSpin->setValue(structure.rangeMinor);
            angleSpin->setValue(structure.angleDeg);
        }
        // Changing the spin boxes above already triggers rebuildModel() via
        // their existing valueChanged connections, so the chart/fit-score
        // table refresh automatically -- no explicit call needed.

        statusLabel_->setText(
            QString("Auto-fit (anisotropic, %1 directions) %2 (cost %3, %4 iterations).")
                .arg(usableDirections)
                .arg(result.converged ? "converged" : "stopped")
                .arg(result.finalCost)
                .arg(result.iterations));
        return true;
    }

    vw::model::AutoFitParams params;
    params.initialNugget = nuggetSpin_->value();
    params.maxLag = maxLag;

    for (int row = 0; row < structureTable_->rowCount(); ++row) {
        auto* typeCombo = qobject_cast<QComboBox*>(structureTable_->cellWidget(row, kColumnType));
        auto* sillSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnSill));
        auto* rangeSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRange));
        params.structures.push_back({modelTypeForComboIndex(typeCombo->currentIndex()),
                                      sillSpin->value(), rangeSpin->value()});
    }

    vw::model::AutoFitResult result;
    try {
        result = vw::model::autoFitUnivariate(project_->variogram()->directions()[0], params);
    } catch (const std::exception& e) {
        statusLabel_->setText("Auto-fit failed: " + QString::fromStdString(e.what()));
        return false;
    }

    nuggetSpin_->setValue(result.model.nugget());
    for (int row = 0; row < structureTable_->rowCount(); ++row) {
        auto* sillSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnSill));
        auto* rangeSpin =
            qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRange));
        sillSpin->setValue(result.model.structures()[static_cast<std::size_t>(row)].sill);
        rangeSpin->setValue(result.model.structures()[static_cast<std::size_t>(row)].rangeMajor);
    }
    // Changing the spin boxes above already triggers rebuildModel() via their
    // existing valueChanged connections (set up in addStructure()), so the
    // chart/fit-score table refresh automatically -- no explicit call needed.

    if (isotropicOnlyCheckBox_->isChecked()) {
        // The user explicitly asked for isotropic-only fitting -- unlike the
        // "fewer than kMinDirectionsForAnisotropicFit usable directions"
        // fallback (which merely leaves whatever Minor Range/Angle values
        // were already there untouched), declare TRUE isotropy explicitly so
        // the table doesn't show a freshly-fit Range next to a stale,
        // unrelated Minor Range/Angle from an earlier anisotropic fit or
        // manual edit.
        for (int row = 0; row < structureTable_->rowCount(); ++row) {
            auto* rangeSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnRange));
            auto* minorRangeSpin = qobject_cast<QDoubleSpinBox*>(
                structureTable_->cellWidget(row, kColumnMinorRange));
            auto* angleSpin =
                qobject_cast<QDoubleSpinBox*>(structureTable_->cellWidget(row, kColumnAngle));
            minorRangeSpin->setValue(rangeSpin->value());
            angleSpin->setValue(0.0);
        }
    }

    statusLabel_->setText(
        QString("Auto-fit%1 %2 (cost %3, %4 iterations).")
            .arg(isotropicOnlyCheckBox_->isChecked() ? " (isotropic, forced)" : "")
            .arg(result.converged ? "converged" : "stopped")
            .arg(result.finalCost)
            .arg(result.iterations));
    return true;
}
```

No new `#include` is needed in `ModelTabWidget.cpp` for `runAutoFit()` itself —
`ModelTabWidget.cpp` already includes `"vw/model/auto_fit.hpp"`, which now declares
`AutoFitAnisotropicParams`/`autoFitAnisotropic`/`countUsableDirections`/
`kMinDirectionsForAnisotropicFit` alongside the pre-existing `AutoFitParams`/`autoFitUnivariate`
(Step 4 above already added the one new include, `<QCheckBox>`, needed for the checkbox itself). No
new fitted-value member variables are needed in `ModelTabWidget.hpp` beyond
`isotropicOnlyCheckBox_` (added in Step 3) — the Minor Range/Angle columns already exist (Plan 11)
and `kColumnMinorRange`/`kColumnAngle` are already defined as file-local constants in
`ModelTabWidget.cpp`.

- [ ] **Step 6: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R ModelTabWidgetTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_model_tab_widget && cd build-linux && ctest --output-on-failure -R ModelTabWidgetTest"`
Expected on both: `100% tests passed`.

Then the full suite on both platforms:
Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 28`.

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/gui/ModelTabWidget.hpp VarioWinReborn/src/gui/ModelTabWidget.cpp VarioWinReborn/tests/test_model_tab_widget.cpp
git commit -m "feat(gui): Auto-fit uses all configured directions for anisotropy when >=3 available, with isotropic-only override checkbox"
```

---

## Self-Review Notes

**Spec coverage:** design doc's angle parameterization (`cos 2θ`/`sin 2θ` via `atan2`, and why),
minimum-3-usable-directions requirement, residual concatenation using `evaluate(dx,dy)` with no
extra per-direction weighting, Power's isotropic-only fit staying unchanged, and the "extend the
existing Auto-fit button, no new button" GUI decision are all implemented by name. Per the
project owner's post-review request, one new `isotropicOnlyCheckBox_` toggle additionally lets the
user force the isotropic single-direction path even when 3+ directions are configured, overriding
the automatic choice.

**Placeholder scan:** none — every step has complete, compilable code, including the full
`autoFitAnisotropic`/`countUsableDirections`/`buildModelAniso`/`computeResidualsAniso`/
`computeJacobianAniso` implementations and `ModelTabWidget::runAutoFit()`'s complete replacement
body (the anisotropic branch, the preserved isotropic fallback branch, and the
`isotropicOnlyCheckBox_`-driven decision/isotropy-declaration logic added on top of it).

**Ground-truth test, not just internal consistency:**
`recoversKnownAnisotropicParametersFromMultipleDirections` (Task 1) uses a deliberately non-trivial
synthetic anisotropic model (unequal ranges, a 37-degree angle with no special axis-aligned
structure) and asserts recovery of every one of nugget/sill/rangeMajor/rangeMinor/angleDeg to a
tight tolerance from a deliberately wrong, deliberately isotropic initial guess — this project's
established auto-fit correctness pattern (Plan 8's `recoversKnownSingleStructureParameters` et
al.), extended from isotropic/single-direction to anisotropic/multi-direction, exactly as the task
required.

**Type/interface consistency:** `AutoFitAnisotropicParams`/`FitStructureSpecAniso` field order and
names re-read from the actual `AutoFitParams`/`FitStructureSpec` structs in `auto_fit.hpp` before
writing this plan (not assumed); `vw::variogram::ComputeParams`/`DirectionalParams` field names in
Task 2's tests re-read from `vw/variogram/experimental_variogram.hpp` and from
`test_model_tab_widget.cpp`'s own existing `autoFitUpdatesSpinBoxesTowardBetterFit` test (not
assumed); `kColumnType`/`kColumnSill`/`kColumnRange`/`kColumnMinorRange`/`kColumnAngle` re-read from
`ModelTabWidget.cpp`'s actual current file-local constants.

**Cross-platform:** verified on both Windows and Linux per task, same practice as Plans 6-13. No
platform-specific code is introduced (pure C++20/Qt6 Core, same as the rest of `auto_fit.cpp`).

**No new CMake targets:** both tasks extend already-registered test executables
(`test_auto_fit`/`AutoFitTest`, `test_model_tab_widget`/`ModelTabWidgetTest`) — ctest count stays at
28 throughout this plan, verified explicitly in Task 1's Step 5 full-suite run and Task 2's Step 6
full-suite run.

---

**Plan complete and saved to `docs/superpowers/plans/2026-07-23-variowin-reborn-anisotropic-autofit.md`.**
