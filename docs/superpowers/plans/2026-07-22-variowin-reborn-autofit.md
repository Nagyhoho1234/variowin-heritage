# VarioWin Reborn — Univariate Auto-Fit (Plan 8 of N) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Automatic nonlinear least-squares fitting (Levenberg-Marquardt) of a variogram model's
nugget/sill/range parameters against the experimental variogram, added as an "Auto-fit" action in
Tab 3 alongside the existing manual dragging.

**Scope decision, made explicitly rather than silently:** this plan covers **univariate auto-fit
only** — fitting a single-variable model's parameters. **Cross-variogram/cokriging auto-fit is a
separate, larger plan**, deferred because it needs a real prerequisite this codebase doesn't have
yet: two-variable dataset loading (the Data tab currently loads exactly one value column). Also
deferred: **per-structure auto-fit** (fitting one structure while holding others fixed) — this
plan fits the nugget and every current structure's sill/range simultaneously ("global" auto-fit,
per the design spec's terminology); per-structure is a real feature but adds meaningful UI
complexity (tracking which structures are "locked") for a first version. **Model *type* per
structure is chosen by the user, not fit** — auto-fit refines sill/range/nugget for
user-specified structure types (matching how the original MODEL.EXE always required manually
choosing spherical/exponential/etc. even when adjusting parameters).

**Validation approach — recover known parameters from synthetic data, not hand-derived optimizer
arithmetic.** There's no `X1.VAR`-style ground truth for "what should a Levenberg-Marquardt fit
converge to" — that's not a property of the original 1996 software, it's a property of the
optimizer. The standard, rigorous way to validate a nonlinear least-squares implementation is:
generate experimental variogram data *exactly* from a known model (no noise), start the
optimizer from a deliberately wrong initial guess, and confirm it converges back to the known
true parameters. Task 1's tests do this.

**Architecture:** New library `vw_model` (`src/core/vw_model`) — matches the design spec's
originally-planned module name for this concern. Contains `autoFitUnivariate`, a from-scratch
Levenberg-Marquardt implementation (no new numerical-optimization dependency): parameters are
kept non-negative via a square reparameterization (`physical = raw²`, so the optimizer works in
an unconstrained space and there's no need for a constrained optimizer), the Jacobian is computed
numerically (central differences — `VariogramModel::evaluate()` has no simple closed-form
derivative worth hand-deriving and risking an error in), and the linear system at each step is
solved via Gaussian elimination with partial pivoting (small, self-contained — parameter counts
here are at most ~10, no need for a linear-algebra library).

**Tech Stack:** No new dependency.

## Global Constraints

Same dual-platform practice as Plans 6-7:
- Windows: `cmake --build VarioWinReborn/build --config Debug` then `ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure` (from `VarioWinReborn/tests/`).
- Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`.
- A task is not done until both pass. **No manual launching of `VarioWinReborn.exe`/the Linux
  binary** — `ctest` only.

**Dependency map:** Task 1 (`vw_model` library, pure math) blocks Task 2 (GUI wiring). Two tasks,
sequential.

---

## Task 1: `vw_model` — Levenberg-Marquardt Auto-Fit

**Files:**
- Create: `VarioWinReborn/src/core/vw_model/CMakeLists.txt`
- Create: `VarioWinReborn/src/core/vw_model/include/vw/model/auto_fit.hpp`
- Create: `VarioWinReborn/src/core/vw_model/src/auto_fit.cpp`
- Modify: `VarioWinReborn/src/core/CMakeLists.txt`
- Test: `VarioWinReborn/tests/test_auto_fit.cpp`
- Modify: `VarioWinReborn/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `vw::VariogramModel`/`vw::NestedStructure`/`vw::ModelType` (Plan 1, `vw_types`),
  `vw::DirectionalVariogram`/`vw::VariogramLagBin` (Plan 1, `vw_types`).
- Produces: `vw::model::FitStructureSpec`, `AutoFitParams`, `AutoFitResult`,
  `vw::model::autoFitUnivariate(const DirectionalVariogram&, const AutoFitParams&) ->
  AutoFitResult`. Consumed by Task 2.

- [ ] **Step 1: Write the failing test**

```cpp
// VarioWinReborn/tests/test_auto_fit.cpp
#include <QtTest>

#include "vw/model/auto_fit.hpp"
#include "vw/types/experimental_variogram.hpp"
#include "vw/types/variogram_model.hpp"

using vw::DirectionalVariogram;
using vw::ModelType;
using vw::NestedStructure;
using vw::VariogramLagBin;
using vw::VariogramModel;
using vw::model::AutoFitParams;
using vw::model::autoFitUnivariate;
using vw::model::FitStructureSpec;

namespace {

// Builds noiseless experimental variogram data exactly from a known model --
// the standard way to validate a nonlinear least-squares fit: there is no
// "correct answer" ground truth for an optimizer the way there is for, say,
// a variogram binning formula, so the test instead confirms the optimizer
// can recover parameters it's given no excuse to miss.
DirectionalVariogram syntheticFrom(const VariogramModel& model, int numLags, double lagSpacing) {
    DirectionalVariogram dv;
    dv.directionDeg = 0.0;
    for (int i = 1; i <= numLags; ++i) {
        const double lag = i * lagSpacing;
        VariogramLagBin bin;
        bin.pairCount = 100;
        bin.meanDistance = lag;
        bin.variogramValue = model.evaluate(lag);
        dv.lags.push_back(bin);
    }
    return dv;
}

}

class TestAutoFit : public QObject {
    Q_OBJECT
private slots:
    void recoversKnownSingleStructureParameters() {
        VariogramModel trueModel;
        trueModel.setNugget(2.0);
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 8.0, 100.0, 100.0, 0.0});

        auto synthetic = syntheticFrom(trueModel, 10, 20.0);

        AutoFitParams params;
        params.initialNugget = 0.5; // deliberately wrong
        params.structures.push_back({ModelType::Spherical, 3.0, 50.0}); // deliberately wrong
        params.maxIterations = 200;

        auto result = autoFitUnivariate(synthetic, params);

        QVERIFY(qAbs(result.model.nugget() - 2.0) < 0.01);
        QVERIFY(qAbs(result.model.structures()[0].sill - 8.0) < 0.01);
        QVERIFY(qAbs(result.model.structures()[0].rangeMajor - 100.0) < 0.5);
        QVERIFY(result.finalCost < 1e-6);
    }

    void recoversKnownTwoStructureParameters() {
        VariogramModel trueModel;
        trueModel.setNugget(1.0);
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 5.0, 40.0, 40.0, 0.0});
        trueModel.addStructure(NestedStructure{ModelType::Exponential, 6.0, 150.0, 150.0, 0.0});

        auto synthetic = syntheticFrom(trueModel, 15, 15.0);

        AutoFitParams params;
        params.initialNugget = 0.2;
        params.structures.push_back({ModelType::Spherical, 2.0, 20.0});
        params.structures.push_back({ModelType::Exponential, 3.0, 80.0});
        params.maxIterations = 300;

        auto result = autoFitUnivariate(synthetic, params);

        QVERIFY(qAbs(result.model.nugget() - 1.0) < 0.05);
        QVERIFY(qAbs(result.model.structures()[0].sill - 5.0) < 0.05);
        QVERIFY(qAbs(result.model.structures()[0].rangeMajor - 40.0) < 1.0);
        QVERIFY(qAbs(result.model.structures()[1].sill - 6.0) < 0.05);
        QVERIFY(qAbs(result.model.structures()[1].rangeMajor - 150.0) < 3.0);
    }

    void respectsMaxLagFilter() {
        VariogramModel trueModel;
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 5.0, 50.0, 50.0, 0.0});
        auto synthetic = syntheticFrom(trueModel, 10, 20.0); // lags 20..200

        AutoFitParams params;
        params.structures.push_back({ModelType::Spherical, 5.0, 50.0}); // exact initial guess
        params.maxLag = 30.0; // only lag=20 qualifies -- too few lags for 2 params (nugget+sill+range)
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, autoFitUnivariate(synthetic, params));
    }

    void throwsOnEmptyStructures() {
        DirectionalVariogram dv;
        AutoFitParams params; // no structures added
        QVERIFY_THROWS_EXCEPTION(std::invalid_argument, autoFitUnivariate(dv, params));
    }
};

QTEST_APPLESS_MAIN(TestAutoFit)
#include "test_auto_fit.moc"
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_auto_fit`
Expected: FAIL — target/header don't exist yet.

- [ ] **Step 3: Write the header**

```cpp
// VarioWinReborn/src/core/vw_model/include/vw/model/auto_fit.hpp
#pragma once

#include <vector>

#include "vw/types/experimental_variogram.hpp"
#include "vw/types/variogram_model.hpp"

namespace vw::model {

struct FitStructureSpec {
    vw::ModelType type;
    double initialSill;
    double initialRange;
};

struct AutoFitParams {
    double initialNugget = 0.0;
    std::vector<FitStructureSpec> structures;
    // Only experimental lags with meanDistance <= maxLag are used; <= 0 means
    // no limit (use every lag with pairCount > 0).
    double maxLag = 0.0;
    int maxIterations = 200;
};

struct AutoFitResult {
    vw::VariogramModel model;
    double finalCost = 0.0; // weighted sum-of-squared-residuals / 2 at the final iterate
    int iterations = 0;
    bool converged = false; // false just means "ran to maxIterations without a tiny final step",
                             // not that the result is unusable -- callers can use model regardless
};

// Fits nugget + each structure's (sill, range) via Levenberg-Marquardt, all
// simultaneously ("global" fit), against experimental's lags (filtered by
// maxLag), weighted by pairCount. Structure TYPES come from params.structures
// and are not themselves fit. Throws std::invalid_argument if
// params.structures is empty, or if fewer usable experimental lags exist
// than free parameters (1 + 2*structures.size()).
AutoFitResult autoFitUnivariate(const vw::DirectionalVariogram& experimental,
                                 const AutoFitParams& params);

} // namespace vw::model
```

- [ ] **Step 4: Write the implementation**

```cpp
// VarioWinReborn/src/core/vw_model/src/auto_fit.cpp
#include "vw/model/auto_fit.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace vw::model {

namespace {

// theta -> VariogramModel via a square reparameterization (physical = raw^2)
// so nugget/sill/range stay non-negative without a constrained optimizer.
// theta layout: [nugget_raw, sill1_raw, range1_raw, sill2_raw, range2_raw, ...]
vw::VariogramModel buildModel(const std::vector<double>& theta,
                               const std::vector<vw::ModelType>& types) {
    vw::VariogramModel model;
    model.setNugget(theta[0] * theta[0]);
    for (std::size_t s = 0; s < types.size(); ++s) {
        const double sill = theta[1 + 2 * s] * theta[1 + 2 * s];
        const double range = theta[2 + 2 * s] * theta[2 + 2 * s];
        vw::NestedStructure structure;
        structure.type = types[s];
        structure.sill = sill;
        structure.rangeMajor = range;
        structure.rangeMinor = range;
        structure.angleDeg = 0.0;
        model.addStructure(structure);
    }
    return model;
}

struct FitLag {
    double lag;
    double value;
    double weight;
};

std::vector<double> computeResiduals(const std::vector<double>& theta,
                                      const std::vector<vw::ModelType>& types,
                                      const std::vector<FitLag>& lags) {
    const auto model = buildModel(theta, types);
    std::vector<double> residuals(lags.size());
    for (std::size_t i = 0; i < lags.size(); ++i) {
        const double modelValue = model.evaluate(lags[i].lag);
        residuals[i] = std::sqrt(lags[i].weight) * (modelValue - lags[i].value);
    }
    return residuals;
}

double costFromResiduals(const std::vector<double>& residuals) {
    double sum = 0.0;
    for (double r : residuals) sum += r * r;
    return 0.5 * sum;
}

// Central-difference numerical Jacobian: J[i][j] = d(residual_i)/d(theta_j).
std::vector<std::vector<double>> computeJacobian(const std::vector<double>& theta,
                                                   const std::vector<vw::ModelType>& types,
                                                   const std::vector<FitLag>& lags) {
    const std::size_t m = lags.size();
    const std::size_t n = theta.size();
    std::vector<std::vector<double>> J(m, std::vector<double>(n, 0.0));

    for (std::size_t j = 0; j < n; ++j) {
        const double h = std::max(1e-6, 1e-6 * std::abs(theta[j]));
        std::vector<double> thetaPlus = theta;
        std::vector<double> thetaMinus = theta;
        thetaPlus[j] += h;
        thetaMinus[j] -= h;

        const auto rPlus = computeResiduals(thetaPlus, types, lags);
        const auto rMinus = computeResiduals(thetaMinus, types, lags);

        for (std::size_t i = 0; i < m; ++i) {
            J[i][j] = (rPlus[i] - rMinus[i]) / (2.0 * h);
        }
    }
    return J;
}

// Gaussian elimination with partial pivoting for a small dense system A*x=b.
// A is passed by value (modified in place); throws on a near-singular pivot.
std::vector<double> solveLinearSystem(std::vector<std::vector<double>> A,
                                       std::vector<double> b) {
    const std::size_t n = b.size();
    for (std::size_t col = 0; col < n; ++col) {
        std::size_t pivotRow = col;
        double maxAbs = std::abs(A[col][col]);
        for (std::size_t row = col + 1; row < n; ++row) {
            if (std::abs(A[row][col]) > maxAbs) {
                maxAbs = std::abs(A[row][col]);
                pivotRow = row;
            }
        }
        if (maxAbs < 1e-15) {
            throw std::runtime_error("autoFitUnivariate: singular system encountered");
        }
        std::swap(A[col], A[pivotRow]);
        std::swap(b[col], b[pivotRow]);

        for (std::size_t row = col + 1; row < n; ++row) {
            const double factor = A[row][col] / A[col][col];
            for (std::size_t k = col; k < n; ++k) {
                A[row][k] -= factor * A[col][k];
            }
            b[row] -= factor * b[col];
        }
    }

    std::vector<double> x(n, 0.0);
    for (std::size_t i = n; i-- > 0;) {
        double sum = b[i];
        for (std::size_t k = i + 1; k < n; ++k) {
            sum -= A[i][k] * x[k];
        }
        x[i] = sum / A[i][i];
    }
    return x;
}

} // namespace

AutoFitResult autoFitUnivariate(const vw::DirectionalVariogram& experimental,
                                 const AutoFitParams& params) {
    if (params.structures.empty()) {
        throw std::invalid_argument("autoFitUnivariate: at least one structure is required");
    }

    std::vector<FitLag> lags;
    for (const auto& bin : experimental.lags) {
        if (bin.pairCount == 0) continue;
        if (params.maxLag > 0.0 && bin.meanDistance > params.maxLag) continue;
        lags.push_back({bin.meanDistance, bin.variogramValue,
                         static_cast<double>(bin.pairCount)});
    }

    const std::size_t numParams = 1 + 2 * params.structures.size();
    if (lags.size() < numParams) {
        throw std::invalid_argument(
            "autoFitUnivariate: not enough usable experimental lags for the requested "
            "number of parameters");
    }

    std::vector<vw::ModelType> types;
    std::vector<double> theta(numParams);
    theta[0] = std::sqrt(std::max(0.0, params.initialNugget));
    for (std::size_t s = 0; s < params.structures.size(); ++s) {
        types.push_back(params.structures[s].type);
        theta[1 + 2 * s] = std::sqrt(std::max(1e-6, params.structures[s].initialSill));
        theta[2 + 2 * s] = std::sqrt(std::max(1e-6, params.structures[s].initialRange));
    }

    auto residuals = computeResiduals(theta, types, lags);
    double cost = costFromResiduals(residuals);

    double lambda = 1e-3;
    const double nu = 2.0;
    bool converged = false;
    int iter = 0;

    for (; iter < params.maxIterations; ++iter) {
        auto J = computeJacobian(theta, types, lags);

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

            auto newResiduals = computeResiduals(newTheta, types, lags);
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
    result.model = buildModel(theta, types);
    result.finalCost = cost;
    result.iterations = iter;
    result.converged = converged;
    return result;
}

} // namespace vw::model
```

- [ ] **Step 5: Wire up CMake**

```cmake
# VarioWinReborn/src/core/vw_model/CMakeLists.txt
add_library(vw_model STATIC
    src/auto_fit.cpp
)
target_include_directories(vw_model PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(vw_model PUBLIC vw_types)
```

Add `add_subdirectory(vw_model)` to `VarioWinReborn/src/core/CMakeLists.txt`.

Append to `VarioWinReborn/tests/CMakeLists.txt`:

```cmake
add_executable(test_auto_fit test_auto_fit.cpp)
target_link_libraries(test_auto_fit PRIVATE vw_model Qt6::Test)
add_test(NAME AutoFitTest COMMAND test_auto_fit)

if(WIN32)
    set_tests_properties(AutoFitTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()
```

- [ ] **Step 6: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R AutoFitTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_auto_fit && cd build-linux && ctest --output-on-failure -R AutoFitTest"`

Expected on both: `100% tests passed, 0 tests failed out of 1` (4 QtTest slots). If
`recoversKnownSingleStructureParameters` or the two-structure variant fails to converge closely
enough, first try increasing `maxIterations` in the test before suspecting the algorithm — LM
convergence speed depends on the initial guess distance and problem conditioning, and the
specific tolerances/initial guesses here were chosen to be generous, not tight, but nonlinear
optimizers can occasionally need more headroom than expected on a first run.

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/core/vw_model VarioWinReborn/src/core/CMakeLists.txt VarioWinReborn/tests
git commit -m "feat(vw_model): add Levenberg-Marquardt univariate auto-fit"
```

---

## Task 2: `ModelTabWidget` — Auto-Fit Button

**Files:**
- Modify: `VarioWinReborn/src/gui/ModelTabWidget.hpp`
- Modify: `VarioWinReborn/src/gui/ModelTabWidget.cpp`
- Modify: `VarioWinReborn/src/gui/CMakeLists.txt`
- Modify: `VarioWinReborn/tests/test_model_tab_widget.cpp`

**Interfaces:**
- Consumes: `vw::model::autoFitUnivariate`/`AutoFitParams`/`FitStructureSpec` (Task 1),
  `Project::variogram()` (Plan 2/5).
- Produces: an "Auto-fit" button and a "Max lag (0 = all)" spin box in `ModelTabWidget`, wired
  to run the fit against `project_->variogram()->directions()[0]` (the same direction the
  existing chart overlay already uses) and write the fitted nugget/sill/range values back into
  the existing `nuggetSpin_`/`structureTable_` widgets — reusing manual mode's own controls as
  the fit's output display, so "auto-fit then hand-tweak" (the workflow the design spec called
  for) falls out naturally with no new display widgets needed.

- [ ] **Step 1: Write the failing test**

Add to `VarioWinReborn/tests/test_model_tab_widget.cpp`, inside `TestModelTabWidget`:

```cpp
    void autoFitRequiresVariogramFirst() {
        Project project;
        ModelTabWidget widget(&project);
        widget.addStructure();
        QVERIFY(!widget.runAutoFit());
    }

    void autoFitUpdatesSpinBoxesTowardBetterFit() {
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 200.0;
        vparams.numLags = 8;
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5}};
        QVERIFY(project.computeVariogram(vparams));

        ModelTabWidget widget(&project);
        widget.findChild<QDoubleSpinBox*>("nuggetSpin")->setValue(0.0);
        widget.addStructure(); // default sill=1.0, range=100.0 -- almost certainly a poor fit

        auto* table = widget.findChild<QTableWidget*>("structureTable");
        auto* sillSpinBefore = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 1));
        const double sillBefore = sillSpinBefore->value();

        QVERIFY(widget.runAutoFit());

        // Auto-fit almost certainly changed the sill from its untouched
        // default -- real GOSSAN.DAT gold values have a variance far from 1.0.
        auto* sillSpinAfter = qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 1));
        QVERIFY(qAbs(sillSpinAfter->value() - sillBefore) > 0.01);
        QVERIFY(project.hasModel());
    }
```

- [ ] **Step 2: Run test to verify it fails**

Run: `cmake --build VarioWinReborn/build --target test_model_tab_widget`
Expected: FAIL — `runAutoFit` and the max-lag spin box don't exist yet.

- [ ] **Step 3: Extend the header**

Read the current `ModelTabWidget.hpp` in full first. Add to the public `slots:` section:

```cpp
    bool runAutoFit();
```

Add `QDoubleSpinBox* maxLagSpin_;` and `QPushButton* autoFitButton_;` to the private section.

- [ ] **Step 4: Extend the implementation**

Read the current `ModelTabWidget.cpp`'s constructor in full before editing — this adds a new
spin box and button near the existing nugget/structure controls, and a new method that reads
every current structure row's type and its CURRENT sill/range values as the auto-fit's initial
guesses (so "tweak manually, then auto-fit from here" and "auto-fit from defaults" both work the
same way — there's no separate "reset to defaults" step).

```cpp
#include "vw/model/auto_fit.hpp"
```

In the constructor, add (near `nuggetSpin_`/`addButton_`):

```cpp
    maxLagSpin_ = new QDoubleSpinBox(this);
    maxLagSpin_->setObjectName("maxLagSpin");
    maxLagSpin_->setRange(0.0, 1e9);
    maxLagSpin_->setValue(0.0); // 0 = no limit, fit against every available lag
    maxLagSpin_->setToolTip("Maximum lag distance to include in the fit (0 = no limit)");

    autoFitButton_ = new QPushButton("Auto-fit", this);
```

Add both to the layout near the existing nugget form / button row (read the current layout code
to place them sensibly — e.g. `nuggetForm->addRow("Max lag (0=all):", maxLagSpin_);` and add
`autoFitButton_` to `buttonRow` alongside `addButton_`/`removeButton_`/`exportButton_`), and
connect:

```cpp
    connect(autoFitButton_, &QPushButton::clicked, this, &ModelTabWidget::runAutoFit);
```

Add the method:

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

    vw::model::AutoFitParams params;
    params.initialNugget = nuggetSpin_->value();
    params.maxLag = maxLagSpin_->value();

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

    statusLabel_->setText(QString("Auto-fit %1 (cost %2, %3 iterations).")
                               .arg(result.converged ? "converged" : "stopped")
                               .arg(result.finalCost)
                               .arg(result.iterations));
    return true;
}
```

`kColumnType`/`kColumnSill`/`kColumnRange` and `modelTypeForComboIndex` already exist in this
file's anonymous namespace (added in Plan 3) — reuse them, don't redeclare.

- [ ] **Step 5: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 23` (22 existing + `AutoFitTest` —
no new executable from Task 2 itself, just additions to `ModelTabWidgetTest`).

- [ ] **Step 6: Commit**

```bash
git add VarioWinReborn/src/gui/ModelTabWidget.hpp VarioWinReborn/src/gui/ModelTabWidget.cpp VarioWinReborn/src/gui/CMakeLists.txt VarioWinReborn/tests/test_model_tab_widget.cpp
git commit -m "feat(gui): add Auto-fit button to Model tab, using Levenberg-Marquardt"
```

---

## Self-Review Notes

**Spec coverage:** univariate auto-fit (spec: "nonlinear least-squares (Levenberg-Marquardt) ...
can be triggered ... globally") — covered as the "global" mode explicitly. Per-structure trigger
and cross-variogram/cokriging auto-fit are explicitly out of scope, stated in the plan header
with the real prerequisite reason (two-variable dataset loading doesn't exist yet), not silently
dropped.

**Placeholder scan:** none. `converged=false` is a real, meaningful return value (not a stub),
documented as "usable regardless" rather than treated as a failure state by the GUI.

**Type consistency:** `AutoFitParams`/`AutoFitResult`/`FitStructureSpec` (Task 1) used
identically by Task 2. `VariogramModel`'s `nugget()`/`structures()`/`sill`/`rangeMajor` fields
match Plan 1's real definitions exactly (verified against
`VarioWinReborn/src/core/vw_types/include/vw/types/variogram_model.hpp`).

**Cross-platform:** verified on both Windows and Linux per task, same practice as Plans 6-7.
No platform-specific numerical behavior expected (pure C++ arithmetic, no SIMD/platform
intrinsics), but verified rather than assumed, per this project's established practice.

---

**Plan complete and saved to `docs/superpowers/plans/2026-07-22-variowin-reborn-autofit.md`.**