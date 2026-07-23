# VarioWin Reborn — Auto-Fit Convergence-Reporting Fix (Plan 16 of N) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Fix the "Power-model false-convergence-reporting gap" documented across Plans 8, 10, and
15's final reviews (see `.superpowers/sdd/progress.md`): the LM auto-fit optimizer's `converged`
flag is set purely from a cost-improvement test, blind to gradient magnitude, so an ill-conditioned
LM stall (near-singular normal-equations matrix from parameter collinearity, e.g. sill/exponent
collinearity for the Power model) gets falsely reported as `converged=true` despite a large,
non-vanishing residual gradient. Design doc:
`docs/superpowers/specs/2026-07-23-variowin-reborn-convergence-fix-design.md` — read it first,
especially the "Gradient-norm criterion" section (exact metric, threshold, and justification) and
"Field decision" section (why `converged` is tightened rather than reinterpreted via a new type);
this plan implements it directly, no re-derivation of decisions here.

**Diagnosis, confirmed against actual source (see design doc for full detail):** both
`autoFitUnivariate` and `autoFitAnisotropic` in
`VarioWinReborn/src/core/vw_model/src/auto_fit.cpp` contain a structurally identical LM loop whose
*entire* convergence check is `if (improvement < 1e-12 * (cost + 1e-12)) { converged = true; }` —
no gradient term anywhere. Both loops already compute `Jtr` (the Gauss-Newton gradient `Jᵀr`) a few
lines earlier for the LM normal equations, so adding a gradient-norm check is cheap (an `O(n)` L2
norm over an already-computed vector, no new Jacobian evaluations).

**The fix, in one sentence:** add a gradient-norm criterion (`||Jtr||₂` must have shrunk by
`>= 1e-6` relative to its value at the initial guess, plus a `1e-10` absolute floor) that must
*also* be satisfied, alongside the existing cost-improvement criterion, before `converged` is set
true; when cost-improvement fires but the gradient criterion does not, set a new `stalled` field
instead. This is provably behavior-preserving for the optimizer's actual trajectory (see design
doc's "Behavior-preservation" section) — it changes only what gets *reported*, not what the
optimizer *does* — so no existing numeric test assertion is at risk.

**Scope decisions, made explicitly (see design doc for full rationale):**
- **`converged` is tightened** (now requires both criteria), **not replaced by a new type** — the
  design doc's "Field decision" section traced every production/test consumer of
  `AutoFitResult::converged` (exactly two, both purely cosmetic `.arg(result.converged ? ... :
  ...)` status-string interpolations in `ModelTabWidget.cpp`; zero test assertions anywhere)
  and found this change is safe. Two new fields, `bool stalled` and `double finalGradientNorm`,
  are added alongside it — see design doc.
- **Both `autoFitUnivariate` and `autoFitAnisotropic` get the identical fix** — they share a
  byte-for-byte-identical convergence-check pattern, and Plan 15's own final review already
  independently re-encountered this exact failure mode on the anisotropic path (Power-exponent
  seed `1.0` in `recoversAnisotropicAndPowerStructuresTogether`), fixed there only by changing the
  test's seed, not the detection logic — the gap this plan closes.
- **Threshold: relative to the gradient's own value at the initial guess** (`1e-6`, `+1e-10`
  floor), not an absolute or cost-relative bound — scale-free across this app's widely varying
  variogram-value magnitudes. Full justification in the design doc's "Gradient-norm criterion"
  section.
- **No change to what the optimizer does** — no restart/multi-start/reseeding logic is added.
  Making the optimizer *escape* a stall (rather than accurately report one) is explicitly out of
  scope, still a future auto-fit refinement item per the ledger.

**Architecture:** All changes are to two already-shipped files
(`VarioWinReborn/src/core/vw_model/include/vw/model/auto_fit.hpp`,
`VarioWinReborn/src/core/vw_model/src/auto_fit.cpp`) plus their consumer
(`VarioWinReborn/src/gui/ModelTabWidget.cpp`/`.hpp` is untouched — no new members needed, only the
existing status-text lines in `.cpp` change). No new files, no new CMake targets, no new
dependencies.

## Global Constraints

Same dual-platform practice as Plans 6-15:
- Windows: `cmake --build VarioWinReborn/build --config Debug` then `ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`.
- Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`.
- A task is not done until both pass. **No manual launching of `VarioWinReborn.exe`/the Linux
  binary** — `ctest` only.
- Starting ctest count is 29 (confirmed directly from `VarioWinReborn/tests/CMakeLists.txt`'s 29
  `add_test(NAME ...)` registrations, matching the post-Plan-15-merge state). This plan adds **zero
  new CMake test executables/targets** — every new test case is a new slot inside the
  already-registered `AutoFitTest` (`test_auto_fit.cpp`, Task 1) and `ModelTabWidgetTest`
  (`test_model_tab_widget.cpp`, Task 2) binaries. Total ctest count stays **29** throughout this
  plan — do not expect the count to change; if it does, something was wired wrong.

**Dependency map:** Task 1 (core LM convergence fix in `auto_fit.hpp`/`.cpp`, both functions)
blocks Task 2 (GUI status message reads the new `result.stalled` field Task 1 adds). Strictly
sequential — small, shared-module-boundary work, same reasoning as every prior small/sequential
plan (e.g. Plan 10, Plan 12).

---

## Task 1: Gradient-Norm Convergence Criterion (both `autoFitUnivariate` and `autoFitAnisotropic`)

**Files:**
- Modify: `VarioWinReborn/src/core/vw_model/include/vw/model/auto_fit.hpp`
- Modify: `VarioWinReborn/src/core/vw_model/src/auto_fit.cpp`
- Modify: `VarioWinReborn/tests/test_auto_fit.cpp`

**Interfaces:**
- Produces: `AutoFitResult::finalGradientNorm` (double) and `AutoFitResult::stalled` (bool), new
  fields alongside the existing `converged`. Consumed by Task 2's `ModelTabWidget::runAutoFit()`.

- [ ] **Step 1: Write the failing tests**

Add these four test cases to `VarioWinReborn/tests/test_auto_fit.cpp`, inside `TestAutoFit`, right
after the existing `recoversKnownPowerModelExponent` test (before
`powerModelDoesNotOverflowFromABadlyWrongInitialGuess`):

```cpp
    void reportsGenuineConvergenceNotJustStalled() {
        // Same setup as recoversKnownSingleStructureParameters above -- already
        // known to converge to machine precision from a moderately-wrong seed.
        // A genuine local minimum must satisfy BOTH the cost-improvement AND
        // the gradient-norm criteria: converged == true, stalled == false.
        VariogramModel trueModel;
        trueModel.setNugget(2.0);
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 8.0, 100.0, 100.0, 0.0});

        auto synthetic = syntheticFrom(trueModel, 10, 20.0);

        AutoFitParams params;
        params.initialNugget = 0.5;
        params.structures.push_back({ModelType::Spherical, 3.0, 50.0});
        params.maxIterations = 200;

        auto result = autoFitUnivariate(synthetic, params);

        QVERIFY(result.finalCost < 1e-6);
        QVERIFY(result.converged);
        QVERIFY(!result.stalled);
        QVERIFY(std::isfinite(result.finalGradientNorm));
    }

    void reportsStalledNotConvergedForIllConditionedPowerSeed() {
        // The exact historically-diagnosed ill-conditioned stall (Plan 10's
        // final review, see .superpowers/sdd/progress.md and the design doc
        // docs/superpowers/specs/2026-07-23-variowin-reborn-convergence-fix-design.md):
        // Power true model (sill=2.0, exponent=1.2), initial guess (sill=1.0,
        // exponent=0.5) -- Plan 10's own original, pre-adjustment seed, on
        // record as driving this LM implementation into a near-singular
        // normal-equations matrix (sill/exponent collinearity on one decade
        // of lags) with a large, non-vanishing gradient. Before this fix, this
        // seed produced converged=true; the whole point of this plan is that
        // it must now produce converged=false, stalled=true instead.
        VariogramModel trueModel;
        trueModel.addStructure(NestedStructure{ModelType::Power, 2.0, 1.2, 1.2, 0.0});

        auto synthetic = syntheticFrom(trueModel, 10, 10.0);

        AutoFitParams params;
        params.structures.push_back({ModelType::Power, 1.0, 0.5}); // the diagnosed stall seed
        params.maxIterations = 200;

        auto result = autoFitUnivariate(synthetic, params);

        // Sanity check this reproduces the documented "stuck, not converged"
        // signature before asserting on the new fields: nowhere near
        // noiseless-data machine precision.
        QVERIFY(result.finalCost > 1e-3);
        QVERIFY(!result.converged);
        QVERIFY(result.stalled);
    }

    void reportsGenuineConvergenceNotJustStalledAnisotropic() {
        // Same setup as recoversKnownAnisotropicParametersFromMultipleDirections
        // above -- already known to converge cleanly.
        VariogramModel trueModel;
        trueModel.setNugget(1.5);
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 10.0, 120.0, 40.0, 37.0});

        auto synthetic = syntheticMultiDirectionFrom(trueModel, {0.0, 45.0, 90.0, 135.0}, 10, 15.0);

        AutoFitAnisotropicParams params;
        params.initialNugget = 0.3;
        params.structures.push_back({ModelType::Spherical, 4.0, 60.0, 60.0, 0.0});
        params.maxIterations = 400;

        auto result = autoFitAnisotropic(synthetic, params);

        QVERIFY(result.finalCost < 1e-4);
        QVERIFY(result.converged);
        QVERIFY(!result.stalled);
    }

    void reportsStalledNotConvergedForIllConditionedPowerSeedAnisotropic() {
        // The exact historically-diagnosed anisotropic stall from Plan 15's
        // final review: same dataset as
        // recoversAnisotropicAndPowerStructuresTogether above, but with the
        // Power exponent seeded at its ORIGINAL (pre-Plan-15-fix) value of
        // 1.0 -- that test's own comment documents this exact seed as
        // "reproducibly stalled at a materially wrong, non-decreasing cost
        // (~840, nowhere near noiseless-data machine precision)... a genuine
        // ill-conditioned LM stall." Plan 15 worked around it by changing the
        // TEST's seed to 0.9; this test deliberately uses the ORIGINAL
        // stalling seed to prove the new fields correctly detect it.
        VariogramModel trueModel;
        trueModel.setNugget(0.5);
        trueModel.addStructure(NestedStructure{ModelType::Spherical, 6.0, 90.0, 30.0, 60.0});
        trueModel.addStructure(NestedStructure{ModelType::Power, 1.0, 0.8, 0.8, 0.0});

        auto synthetic = syntheticMultiDirectionFrom(trueModel, {0.0, 60.0, 120.0}, 8, 12.0);

        AutoFitAnisotropicParams params;
        params.initialNugget = 0.1;
        params.structures.push_back({ModelType::Spherical, 3.0, 50.0, 50.0, 10.0});
        params.structures.push_back({ModelType::Power, 0.5, 1.0, 1.0, 0.0}); // the diagnosed
                                                                               // stall seed
        params.maxIterations = 400;

        auto result = autoFitAnisotropic(synthetic, params);

        QVERIFY(result.finalCost > 10.0); // documented ~840, nowhere near machine precision
        QVERIFY(!result.converged);
        QVERIFY(result.stalled);
    }
```

Note for the implementer: if either stall test's documented seed no longer reproduces a stall on
the current codebase (possible drift since Plan 10/15 were written), investigate before adjusting
— trace the actual optimizer trajectory (e.g. add temporary tracing, matching Plan 15's own
`VW_ANISO_TRACE` precedent) to confirm whether the seed's behavior genuinely changed, and only then
pick a new seed that reproduces the same ill-conditioned-stall signature, documenting why exactly
as Plan 10/15 did. Do not weaken the assertions themselves (`finalCost` bound, `stalled`/`converged`
values) to make a non-reproducing seed pass.

- [ ] **Step 2: Run tests to verify they fail (fields don't exist yet)**

Run: `cmake --build VarioWinReborn/build --target test_auto_fit`
Expected: FAIL to compile — `AutoFitResult` has no `stalled`/`finalGradientNorm` members yet.

- [ ] **Step 3: Extend `auto_fit.hpp`'s `AutoFitResult`**

In `VarioWinReborn/src/core/vw_model/include/vw/model/auto_fit.hpp`, change:

```cpp
struct AutoFitResult {
    vw::VariogramModel model;
    double finalCost = 0.0; // weighted sum-of-squared-residuals / 2 at the final iterate
    int iterations = 0;
    bool converged = false; // false just means "ran to maxIterations without a tiny final step",
                             // not that the result is unusable -- callers can use model regardless
};
```

to:

```cpp
struct AutoFitResult {
    vw::VariogramModel model;
    double finalCost = 0.0; // weighted sum-of-squared-residuals / 2 at the final iterate
    double finalGradientNorm = 0.0; // L2 norm of the Gauss-Newton gradient (J^T * r) at the
                                     // most recently evaluated iterate. Near-zero at a genuine
                                     // local minimum (first-order optimality condition) even
                                     // when finalCost itself is not zero (e.g. noisy real data).
                                     // See auto_fit.cpp's kGradientRelativeTolerance and the
                                     // design doc (docs/superpowers/specs/
                                     // 2026-07-23-variowin-reborn-convergence-fix-design.md) for
                                     // how this feeds into converged/stalled below.
    int iterations = 0;
    bool converged = false; // true only when BOTH the cost-improvement criterion AND the
                             // gradient-norm criterion are satisfied at the same accepted step --
                             // a genuine local-minimum stop, not merely "cost stopped improving"
                             // (see stalled below). false means either "ran to maxIterations
                             // while still genuinely improving" or "stalled" -- check `stalled`
                             // to tell those apart.
    bool stalled = false;   // true when the cost-improvement criterion triggered a stop but the
                             // gradient-norm criterion did NOT -- the LM step sizes vanished due
                             // to normal-equations ill-conditioning (e.g. sill/exponent
                             // collinearity for a Power structure), not because the optimizer
                             // reached an actual stationary point. This is the previously
                             // undetectable "false convergence" failure mode documented in
                             // .superpowers/sdd/progress.md (Plan 8/10/15). converged and stalled
                             // are mutually exclusive; both false means "ran to maxIterations
                             // while still genuinely improving."
};
```

- [ ] **Step 4: Add the gradient-norm helper and threshold constants to `auto_fit.cpp`**

In `VarioWinReborn/src/core/vw_model/src/auto_fit.cpp`, in the anonymous namespace, right after the
existing `costFromResiduals` function (before `computeJacobian`), add:

```cpp
// Gauss-Newton gradient (J^T*r) L2 norm must shrink by at least this factor,
// relative to its own value at the FIRST iteration's initial guess, before a
// tiny-cost-improvement stop counts as genuine convergence rather than an
// ill-conditioned stall. See the design doc's "Gradient-norm criterion"
// section (docs/superpowers/specs/2026-07-23-variowin-reborn-convergence-fix-design.md)
// for the full threshold justification: why relative-to-initial (not an
// absolute or cost-relative bound, both scale-dependent in ways that don't
// hold across this app's widely varying variogram-value magnitudes), and why
// 1e-6 (comfortably inside the gap between a genuine fit's typical
// multi-order-of-magnitude gradient collapse and a stall's near-zero
// reduction, without being so tight that ordinary numerical-Jacobian noise
// could spuriously trip it on a real, non-noiseless fit).
constexpr double kGradientRelativeTolerance = 1e-6;
// Absolute floor added to the relative bound above so a pathologically tiny
// initial gradient (e.g. an already-excellent starting guess) can't make the
// relative test unreachable by ordinary floating-point noise -- same reason
// the existing cost-improvement check already adds its own "+ 1e-12" floor.
constexpr double kGradientAbsoluteFloor = 1e-10;

double gradientL2Norm(const std::vector<double>& gradient) {
    double sumSquares = 0.0;
    for (double component : gradient) sumSquares += component * component;
    return std::sqrt(sumSquares);
}
```

- [ ] **Step 5: Apply the criterion in `autoFitUnivariate`'s loop**

In `VarioWinReborn/src/core/vw_model/src/auto_fit.cpp`, inside `autoFitUnivariate`, change:

```cpp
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
```

to:

```cpp
    auto residuals = computeResiduals(theta, types, lags);
    double cost = costFromResiduals(residuals);

    double lambda = 1e-3;
    const double nu = 2.0;
    bool converged = false;
    bool stalled = false;
    double initialGradientNorm = 0.0;
    double finalGradientNorm = 0.0;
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

        // Gauss-Newton gradient at the CURRENT theta (before this iteration's
        // step is tried) -- already computed above for the normal equations,
        // reused here at zero extra cost. Valid proxy for "gradient at the
        // point where convergence is declared" even though it technically
        // predates the step: the ONLY place this value is consulted below is
        // inside the tiny-cost-improvement branch, where theta barely moves
        // by construction, so the pre-step and post-step gradients are
        // co-located to the same precision the step itself is negligible.
        const double gradientNorm = gradientL2Norm(Jtr);
        if (iter == 0) {
            initialGradientNorm = gradientNorm;
        }
        finalGradientNorm = gradientNorm;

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
                    const bool gradientVanished =
                        gradientNorm < kGradientRelativeTolerance * initialGradientNorm +
                                           kGradientAbsoluteFloor;
                    if (gradientVanished) {
                        converged = true;
                    } else {
                        stalled = true;
                    }
                }
            } else {
                lambda *= nu;
            }
        }

        if (!stepAccepted || converged || stalled) {
            break;
        }
    }

    AutoFitResult result;
    result.model = buildModel(theta, types);
    result.finalCost = cost;
    result.finalGradientNorm = finalGradientNorm;
    result.iterations = iter;
    result.converged = converged;
    result.stalled = stalled;
    return result;
}
```

- [ ] **Step 6: Apply the identical criterion in `autoFitAnisotropic`'s loop**

In the same file, inside `autoFitAnisotropic`, change:

```cpp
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

to:

```cpp
    auto residuals = computeResidualsAniso(theta, types, lags);
    double cost = costFromResiduals(residuals);

    double lambda = 1e-3;
    const double nu = 2.0;
    bool converged = false;
    bool stalled = false;
    double initialGradientNorm = 0.0;
    double finalGradientNorm = 0.0;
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

        const double gradientNorm = gradientL2Norm(Jtr);
        if (iter == 0) {
            initialGradientNorm = gradientNorm;
        }
        finalGradientNorm = gradientNorm;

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
                    const bool gradientVanished =
                        gradientNorm < kGradientRelativeTolerance * initialGradientNorm +
                                           kGradientAbsoluteFloor;
                    if (gradientVanished) {
                        converged = true;
                    } else {
                        stalled = true;
                    }
                }
            } else {
                lambda *= nu;
            }
        }

        if (!stepAccepted || converged || stalled) {
            break;
        }
    }

    AutoFitResult result;
    result.model = buildModelAniso(theta, types);
    result.finalCost = cost;
    result.finalGradientNorm = finalGradientNorm;
    result.iterations = iter;
    result.converged = converged;
    result.stalled = stalled;
    return result;
}
```

- [ ] **Step 7: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R AutoFitTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_auto_fit && cd build-linux && ctest --output-on-failure -R AutoFitTest"`
Expected on both: `100% tests passed`. If either new stall test fails to reproduce `stalled==true`
(i.e. the documented seed no longer stalls on the current codebase), follow Step 1's note above —
investigate before adjusting, do not weaken assertions.

Then the full suite on both platforms:
Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 29`. (No new ctest registration — same
count as before this task, confirming the new cases landed inside the existing `AutoFitTest`
binary as intended.)

- [ ] **Step 8: Commit**

```bash
git add VarioWinReborn/src/core/vw_model/include/vw/model/auto_fit.hpp VarioWinReborn/src/core/vw_model/src/auto_fit.cpp VarioWinReborn/tests/test_auto_fit.cpp
git commit -m "fix(model): add gradient-norm convergence criterion to detect ill-conditioned LM stalls"
```

---

## Task 2: `ModelTabWidget` Status Message — Distinguish Stalled From Converged

**Files:**
- Modify: `VarioWinReborn/src/gui/ModelTabWidget.cpp`
- Modify: `VarioWinReborn/tests/test_model_tab_widget.cpp`

**Interfaces:**
- Consumes: Task 1's `AutoFitResult::stalled`.
- No new public methods — `runAutoFit()`'s existing signature and return-value convention are
  unchanged; only the status text it sets changes.

- [ ] **Step 1: Write the failing test**

Add this test to `VarioWinReborn/tests/test_model_tab_widget.cpp`, inside `TestModelTabWidget`,
right after `autoFitUpdatesSpinBoxesTowardBetterFit`:

```cpp
    void autoFitStatusReportsStalledDistinctlyFromConverged() {
        // Reproduces Plan 8's ORIGINAL diagnosed false-convergence scenario
        // verbatim (see .superpowers/sdd/progress.md, Plan 8's final review):
        // "false convergence when nugget sits at the degenerate floor AND
        // sill guess is badly wrong on large-magnitude real data." nuggetSpin_
        // is left at its GUI default of 0.0 (the degenerate floor -- same
        // default recoversNuggetFromZeroSeed in test_auto_fit.cpp exercises
        // at the core level) together with a badly-wrong, large-magnitude
        // initial sill guess, against the same real GOSSAN.DAT dataset/
        // variogram setup autoFitUpdatesSpinBoxesTowardBetterFit above
        // already uses. Proves the GUI's status message correctly
        // distinguishes a stall from a genuine "converged" report through the
        // real Project/dataset pipeline, not just that the core
        // AutoFitResult field is correct in isolation (Task 1's unit tests
        // already cover that in isolation, via fabricated synthetic lags
        // bypassing Project entirely).
        Project project;
        QVERIFY(project.loadGeoEas("fixtures/GOSSAN.DAT", 1, 2, 5));
        vw::variogram::ComputeParams vparams;
        vparams.lagSpacing = 200.0;
        vparams.numLags = 8;
        vparams.directions = {vw::variogram::DirectionalParams{0.0, 22.5}};
        QVERIFY(project.computeVariogram(vparams));

        ModelTabWidget widget(&project);
        // nuggetSpin_ left at its GUI default of 0.0 -- the degenerate floor.
        widget.addStructure();
        auto* table = widget.findChild<QTableWidget*>("structureTable");
        qobject_cast<QDoubleSpinBox*>(table->cellWidget(0, 1))
            ->setValue(1.0e8); // badly-wrong, large-magnitude sill

        QVERIFY(widget.runAutoFit());

        auto* status = widget.findChild<QLabel*>("statusLabel");
        QVERIFY(status != nullptr);
        QVERIFY(status->text().contains("stalled"));
        QVERIFY(!status->text().contains("converged"));
    }
```

Note for the implementer: this seed (nugget floor + `1.0e8` sill guess against GOSSAN.DAT) is a
best-effort reconstruction of Plan 8's own original diagnosis, chosen from the design/plan stage
without running the compiled optimizer (this plan is design-only per its brief). Verify against the
actually-compiled test first: if `1.0e8` does not reproduce `stalled == true` on the current
codebase, investigate before adjusting — trace the actual optimizer trajectory (matching Plan
10/15's own precedent) to find a seed that does, and document why, exactly as those plans did. Do
not weaken the two `status->text().contains(...)` assertions to make a non-reproducing seed pass.
`#include "vw/variogram/compute_variogram.hpp"` (or whichever header declares
`vw::variogram::ComputeParams`/`DirectionalParams` — matching the existing `#include` already used
by `autoFitUpdatesSpinBoxesTowardBetterFit` above in this same file) must already be present in
`test_model_tab_widget.cpp`; no new `#include` is needed since that test already uses these types.

- [ ] **Step 2: Run tests to verify they fail**

Run: `cmake --build VarioWinReborn/build --target test_model_tab_widget`
Expected: FAIL — `statusLabel_` has no object name yet (`findChild<QLabel*>("statusLabel")` returns
`nullptr`), so the `QVERIFY(status != nullptr)` fails.

- [ ] **Step 3: Give `statusLabel_` an object name**

In `VarioWinReborn/src/gui/ModelTabWidget.cpp`'s constructor, change:

```cpp
    crossValidateButton_ = new QPushButton("Cross-Validate", this);
    statusLabel_ = new QLabel(this);
```

to:

```cpp
    crossValidateButton_ = new QPushButton("Cross-Validate", this);
    statusLabel_ = new QLabel(this);
    statusLabel_->setObjectName("statusLabel");
```

- [ ] **Step 4: Update the anisotropic branch's status message**

In `VarioWinReborn/src/gui/ModelTabWidget.cpp`, inside `runAutoFit()`'s anisotropic branch, change:

```cpp
        statusLabel_->setText(
            QString("Auto-fit (anisotropic, %1 directions) %2 (cost %3, %4 iterations).")
                .arg(usableDirections)
                .arg(result.converged ? "converged" : "stopped")
                .arg(result.finalCost)
                .arg(result.iterations));
        QApplication::restoreOverrideCursor();
        return true;
    }
```

to:

```cpp
        const QString convergenceWordAniso =
            result.converged
                ? "converged"
                : (result.stalled
                       ? "stalled (ill-conditioned fit -- try different initial values)"
                       : "stopped");
        statusLabel_->setText(
            QString("Auto-fit (anisotropic, %1 directions) %2 (cost %3, %4 iterations).")
                .arg(usableDirections)
                .arg(convergenceWordAniso)
                .arg(result.finalCost)
                .arg(result.iterations));
        QApplication::restoreOverrideCursor();
        return true;
    }
```

- [ ] **Step 5: Update the isotropic branch's status message**

In the same function, change:

```cpp
    statusLabel_->setText(
        QString("Auto-fit%1 %2 (cost %3, %4 iterations).")
            .arg(isotropicOnlyCheckBox_->isChecked() ? " (isotropic, forced)" : "")
            .arg(result.converged ? "converged" : "stopped")
            .arg(result.finalCost)
            .arg(result.iterations));
    QApplication::restoreOverrideCursor();
    return true;
}
```

to:

```cpp
    const QString convergenceWord =
        result.converged
            ? "converged"
            : (result.stalled ? "stalled (ill-conditioned fit -- try different initial values)"
                               : "stopped");
    statusLabel_->setText(
        QString("Auto-fit%1 %2 (cost %3, %4 iterations).")
            .arg(isotropicOnlyCheckBox_->isChecked() ? " (isotropic, forced)" : "")
            .arg(convergenceWord)
            .arg(result.finalCost)
            .arg(result.iterations));
    QApplication::restoreOverrideCursor();
    return true;
}
```

- [ ] **Step 6: Build and test on Windows, then Linux**

Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure -R ModelTabWidgetTest`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) --target test_model_tab_widget && cd build-linux && ctest --output-on-failure -R ModelTabWidgetTest"`
Expected on both: `100% tests passed`.

Then the full suite on both platforms:
Windows: `cmake --build VarioWinReborn/build --config Debug && ctest --test-dir VarioWinReborn/build -C Debug --output-on-failure`
Linux: `wsl -e bash -c "cd /mnt/c/claude-variowin/VarioWinReborn && cmake --build build-linux -j\$(nproc) && cd build-linux && ctest --output-on-failure"`
Expected on both: `100% tests passed, 0 tests failed out of 29`.

- [ ] **Step 7: Commit**

```bash
git add VarioWinReborn/src/gui/ModelTabWidget.cpp VarioWinReborn/tests/test_model_tab_widget.cpp
git commit -m "feat(gui): distinguish stalled auto-fit from genuine convergence in status message"
```

---

## Self-Review Notes

**Spec coverage:** design doc's gradient-norm metric (`||Jtr||`, reused from the already-computed
normal-equations vector), relative-to-initial threshold (`1e-6` + `1e-10` floor) and its
justification, the `converged`-tightened / `stalled`-added field decision (grounded in the actual
two-consumer, zero-test-dependency finding), both `autoFitUnivariate` and `autoFitAnisotropic`
getting the identical fix, behavior-preservation of the optimizer's trajectory, and the GUI status
message change are all covered by name.

**Placeholder scan:** none — every step has complete, compilable code (full before/after loop
bodies for both LM functions, full `AutoFitResult` struct, full GUI status-string changes).

**Ground-truth-derived tests, not invented ones:** all four new `test_auto_fit.cpp` cases reuse
either an already-passing test's exact setup (the two "genuine convergence" cases) or an
exact-seed reproduction of a previously-documented, ledger-recorded stall (the two "stalled" cases)
— not synthetic scenarios invented for this plan alone.

**Behavior-preservation double-checked:** the break condition
`if (!stepAccepted || converged || stalled)` is logically identical to the old
`if (!stepAccepted || converged)` for every existing input, because `converged`/`stalled` are set
from disjoint branches of the same pre-existing `if (improvement < ...)` test that previously set
only `converged` — so `(converged || stalled)` always equals what the old bare `converged` would
have been. No existing test's `sill`/`range`/`finalCost`/`iterations` assertions are at risk.

**Cross-platform:** verified on both Windows and Linux per task, same practice as Plans 6-15. No
platform-specific code introduced (pure C++20/Qt6 Core, matching `auto_fit.cpp`'s existing style).

**No new CMake targets:** confirmed starting count of 29 (read directly from
`VarioWinReborn/tests/CMakeLists.txt`) and that both tasks add test cases only to already-registered
binaries (`AutoFitTest`, `ModelTabWidgetTest`) — total stays 29 throughout.

**Open item carried to the user, not silently decided:** the design doc's "Open questions for the
user" section flags that tightening `converged`'s meaning is judged safe based on this repository's
own consumers (traced exhaustively — two cosmetic GUI string interpolations, zero test assertions)
but cannot rule out an external consumer outside this investigation's reach, since
`vw::model::AutoFitResult` is a public struct. Recommended default is to proceed as designed; flagged
for explicit user confirmation before this plan is executed, per the task's own instruction not to
decide this kind of thing silently.

---

**Plan complete and saved to `docs/superpowers/plans/2026-07-23-variowin-reborn-convergence-fix.md`.**
