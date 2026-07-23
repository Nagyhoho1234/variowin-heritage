# VarioWin Reborn — Auto-Fit Convergence-Reporting Fix Design

## Background

Ranked as still-open follow-up debt from Plans 8, 10, and 15 (see
`.superpowers/sdd/progress.md`). Restated precisely from that ledger:

- **Plan 8's final review** (auto-fit's original delivery) found the LM solver could "falsely
  report convergence" in a specific edge case (nugget at a degenerate floor + a badly-wrong
  large-magnitude sill guess).
- **Plan 10's final review** independently reimplemented the optimizer from scratch to verify a
  different task's test-fix and found the true mechanism is broader than Plan 8's framing: an
  **ill-conditioned LM stall** — a near-singular normal-equations matrix from parameter
  collinearity (sill/exponent collinearity for the Power model is the concretely observed case,
  on ill-conditioned power-law data spanning only one decade of lags) — where `converged=true` is
  falsely reported despite a **large (~1e6), non-vanishing residual gradient**. The optimizer is
  not at a minimum; it is stuck, because damped LM steps get accepted (barely improving cost, due
  to conditioning) but never actually approach a stationary point. The code's convergence check
  only looks at cost improvement between iterations, never gradient magnitude, so it structurally
  cannot tell "stuck" from "converged."
- A **regression guard** was added at the time (`recoversKnownPowerModelExponent` now asserts
  `finalCost < 1e-6`) to catch a regression back into this specific stall for that one test's own
  initial guess. The general problem — `converged`'s accuracy, and the optimizer's robustness to
  bad starting guesses in general — was explicitly left unfixed, logged as "a future auto-fit
  refinement item."
- **Plan 15** (multi-direction anisotropic auto-fit, which added `autoFitAnisotropic` as a second
  LM implementation sharing the exact same convergence-check pattern) independently re-encountered
  the identical failure mode: a Power-exponent seed of `1.0` (true value `0.8`) "reproducibly
  stalled at a materially wrong, non-decreasing cost (~840, nowhere near noiseless-data machine
  precision) with... lambda grow[ing] to >1e5 with no further progress, i.e. a genuine
  ill-conditioned LM stall." Fixed there only by changing that one test's seed to `0.9` — the same
  narrow, per-test workaround pattern as Plan 10, not a fix to the detection logic itself.

This design closes that gap: it does not attempt to make the optimizer robust to arbitrary bad
starting guesses (a much larger, open-ended "global optimization" problem — multi-start, basin
hopping, trust-region-radius tuning, etc. — explicitly out of scope, still a future item). It
fixes the narrower, well-defined, and fully solvable problem: **making `converged` (and new
fields alongside it) tell the truth about whether the optimizer actually reached a stationary
point**, so a caller (today: `ModelTabWidget`'s status label; potentially future callers) is never
told "converged" when the fit is actually stuck.

## Diagnosis, confirmed directly from source (not just trusted from the ledger)

`VarioWinReborn/src/core/vw_model/src/auto_fit.cpp` has two LM implementations,
`autoFitUnivariate` (single direction) and `autoFitAnisotropic` (Plan 15, multi-direction), that
are structurally identical copies of the same loop (different residual/Jacobian builders,
identical convergence logic). Both contain, verbatim:

```cpp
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
```

This is the **entire** convergence check in both functions: `converged = true` fires whenever one
accepted step's cost improvement is smaller than `1e-12 * (cost + 1e-12)` — a purely
cost-improvement-based, relative test. Nowhere in either function is the gradient (`Jtr`, the
Gauss-Newton gradient `Jᵀr`, computed a few lines above for building the LM normal equations
`(JᵀJ + λD)δ = -Jᵀr`) consulted for the convergence decision. This confirms the ledger's diagnosis
exactly: the check is structurally blind to gradient magnitude, so an ill-conditioned stall (tiny
steps from a near-singular `JᵀJ`, not from an actual small gradient) is indistinguishable from
genuine convergence by this test alone.

**The fix is cheap because `Jtr` already exists.** Both loops already compute `Jtr` (size
`numParams`) on every outer iteration, immediately before the inner `attempt` loop that builds and
solves the damped normal equations:

```cpp
std::vector<double> Jtr(n, 0.0);
for (std::size_t i = 0; i < lags.size(); ++i) {
    for (std::size_t a = 0; a < n; ++a) {
        Jtr[a] += J[i][a] * residuals[i];
        ...
    }
}
```

Adding a gradient-norm check requires **no new expensive computation** — just an L2 norm over a
vector already sitting in memory (`O(numParams)`, negligible next to the `O(numParams² × m)` work
already done to build `JtJ`).

## Goal

Add a second, independent convergence criterion based on gradient norm — the standard,
well-established fix for exactly this failure mode in nonlinear least squares (e.g. MINPACK's
`lmder`/`lmdif` `gtol` criterion, or the `||∇f|| < tol` stopping test in any standard
trust-region/LM treatment, e.g. Nocedal & Wright §10) — alongside, not replacing, the existing
cost-improvement criterion. A genuine local minimum satisfies **both**: cost stops improving
*because* the gradient has actually vanished (first-order optimality condition `Jᵀr ≈ 0`). An
ill-conditioned stall satisfies only the first: cost stops improving because the *step size*
collapsed (matrix conditioning), while the gradient that would still want to move the parameters
remains large.

## Scope

**In scope:**
- A gradient-norm criterion added to both `autoFitUnivariate` and `autoFitAnisotropic` (both
  needed — see "Which functions need this" below).
- New `AutoFitResult` fields: `finalGradientNorm` (diagnostic) and `stalled` (the new boolean that
  distinguishes "cost-criterion fired but gradient did not" from genuine convergence).
- `converged`'s meaning tightened to require both criteria (see "Field decision" below).
- `ModelTabWidget`'s auto-fit status message updated to say something different for a stalled
  result, so a user is told to try different initial values instead of being falsely congratulated.
- Tests proving the new criterion distinguishes a known-good synthetic recovery (already
  converging to machine precision) from a known ill-conditioned stall (the exact
  historically-documented seeds from Plan 10's and Plan 15's own test comments), for **both**
  `autoFitUnivariate` and `autoFitAnisotropic`.

**Out of scope (explicitly deferred, not silently dropped):**
- Making the optimizer *escape* an ill-conditioned stall (restarts, multi-start, adaptive
  reparameterization, a trust-region radius strategy less prone to this failure mode). This design
  only makes the optimizer's *report* of what happened accurate; it does not change what the
  optimizer *does*. Confirmed safe: the fix does not alter `theta`'s trajectory, `finalCost`, or
  `iterations` for any existing input (see "Behavior-preservation" below) — it only reclassifies
  an already-existing stop event.
- General starting-guess robustness / basin-of-attraction improvements. Still future work, exactly
  as the ledger already logs it.
- Changing anything about how the GUI *seeds* auto-fit (e.g. multi-seed retry) — out of scope,
  the GUI change here is display-only.

## The gradient-norm criterion (the correctness-critical part)

**Metric.** `gradientNorm = ||Jᵀr||₂` — the Euclidean (L2) norm of the same `Jtr` vector already
computed each iteration for the LM normal equations. Reused as-is, in raw `theta`-space units (the
optimizer's existing square/logistic-reparameterized coordinates) — no new coordinate system, no
extra derivative evaluations.

**When it is checked.** Only inside the existing `if (improvement < 1e-12 * (cost + 1e-12))`
branch — i.e. exactly the moment the existing code was *about* to declare `converged = true`. The
`Jtr` consulted is the one computed at the **top of the current outer iteration**, i.e. the
gradient at the parameter values *before* this iteration's (tiny, by construction) step was taken.
This is a valid proxy for "gradient at the point where convergence is declared": the cost
improvement branch only triggers when the step barely moved `theta` at all (that is the definition
of "improvement < 1e-12 * (cost + 1e-12)"), so the pre-step and post-step gradients are
co-located to the same precision the step itself is negligible. Using it costs zero extra Jacobian
evaluations — the alternative (recomputing the Jacobian at the post-step `theta` just for this
check) would double the per-convergence-decision cost for no measurable accuracy gain.

**Threshold: relative-to-the-initial-gradient, not absolute, not cost-relative.**

Three options were considered:

1. **Absolute threshold** (`gradientNorm < 1e-6`, say). Rejected: this codebase's residuals are
   `sqrt(pairCount) * (modelValue - experimentalValue)`, and both `pairCount` (tens to hundreds)
   and the raw variogram values (anywhere from small synthetic-test units to GOSSAN.DAT's raw
   assay-covariance magnitudes) vary by many orders of magnitude across real datasets. A single
   absolute number would be either too loose for large-magnitude data (letting a real stall pass)
   or too tight for small-magnitude data (rejecting genuine convergence) — an arbitrary magic
   number the task explicitly asked to avoid.
2. **Cost-relative threshold** (`gradientNorm < tol * sqrt(2 * cost)`, i.e. relative to the
   residual norm `||r||` at the stop point). Rejected: this scales *correctly* toward zero for a
   noiseless synthetic recovery (where `cost → 0` forces the threshold to also → 0, correctly
   demanding `gradientNorm → 0` too) — good — **but** for a genuinely converged fit against noisy
   real data, `cost` does *not* go to zero at the true optimum (residual noise remains), so the
   threshold stays large and could let a real (smaller, but still nontrivial) stall pass
   undetected. It conflates "how well the model fits the data" with "how close the optimizer is to
   a stationary point" — two different things.
3. **Relative to the gradient's own value at the initial guess** (chosen). `gradientNorm` must
   have shrunk by at least `kGradientRelativeTolerance` (see below) from `initialGradientNorm` —
   the `Jtr` norm computed at the very first outer iteration, captured once and reused for every
   subsequent iteration's check. This is dimensionless and scale-free by construction: it doesn't
   matter whether the problem's raw units make gradients naturally large or small, because the
   test only asks "did the gradient meaningfully shrink from where it started," which is exactly
   the first-order-optimality signature of a genuine minimum (Gauss-Newton/LM convergence is
   locally quadratic once inside the basin of attraction, so a well-behaved run shows the gradient
   collapse by many orders of magnitude, not stay flat). This is also directly diagnostic of the
   documented failure mode: the ledger's stall shows a gradient that stays around `~1e6` and
   barely moves from iteration to iteration — i.e. it fails a *relative-to-start* test by
   construction, independent of whatever `~1e6`'s absolute scale happens to mean for that dataset.

**Threshold value: `kGradientRelativeTolerance = 1e-6`** (6 orders of magnitude of gradient
shrinkage required from the initial guess), **plus an absolute floor
`kGradientAbsoluteFloor = 1e-10`** added to the relative bound
(`gradientNorm < kGradientRelativeTolerance * initialGradientNorm + kGradientAbsoluteFloor`) so a
pathologically tiny *initial* gradient (an already-excellent starting guess, where
`initialGradientNorm` itself might be near machine epsilon) doesn't make the relative test
unreachable by ordinary floating-point noise — the same reason the existing cost-improvement check
already adds its own `+ 1e-12` floor to `(cost + 1e-12)`.

Justification for `1e-6` specifically: the existing synthetic-recovery tests (e.g.
`recoversKnownSingleStructureParameters`, `recoversKnownPowerModelExponent`) already converge to
`finalCost < 1e-6` to `1e-8` from deliberately-wrong-but-reasonable initial guesses — i.e. residual
norms around `1e-3` to `1e-4` at the finish, against initial residual norms of order 1-10 (the
`sill`/`range` guesses are wrong by 30-50%, not orders of magnitude). Because LM/Gauss-Newton
converges locally quadratically, the gradient at that near-perfect finish is expected to be many
orders of magnitude below its starting value — comfortably clearing a `1e-6` (six-orders) bar with
margin, not marginally. Meanwhile the diagnosed stall shows a gradient that is *still* `~1e6` at
the point convergence was (wrongly) declared — for that to pass a relative-to-initial test at
`1e-6`, the *initial* gradient would need to have been `~1e12`, which is not the documented
picture (the seeds documented, e.g. Power exponent `0.5` vs. true `1.2`, `sill=1.0` vs. true `2.0`,
are moderately-but-not-astronomically wrong guesses). `1e-6` is therefore chosen as comfortably
inside the gap between "genuine convergence's typical multi-order-of-magnitude gradient collapse"
and "a stall's near-zero gradient reduction," without being so tight (e.g. `1e-12`, matching the
cost criterion's own floor) that ordinary floating-point/numerical-Jacobian noise in a real
(non-noiseless) fit could spuriously trip `stalled = true` on a fit that is, in fact, fine. This
mirrors the standard practice of setting `gtol` a few orders looser than `ftol` in MINPACK-style
solvers (SciPy's `leastsq` defaults: `ftol=1.49e-8`, `gtol=0.0` disabled by default, but the
`lmder` documentation's own guidance is that `gtol` need not be as tight as `ftol` to be effective
as a *stall detector* specifically, which is this criterion's role here — not a replacement
"primary" stopping test).

## Field decision: `converged` tightened + new `stalled`/`finalGradientNorm` fields

The task's brief explicitly asked this to be grounded in how `converged` is actually consumed
today, not guessed. Checked directly:

- **`ModelTabWidget.cpp`** (`VarioWinReborn/src/gui/ModelTabWidget.cpp`, lines ~423 and ~489): the
  *only* two production consumers of `AutoFitResult::converged` in the whole codebase. Both are
  purely cosmetic: `.arg(result.converged ? "converged" : "stopped")`, interpolated into a status
  label string. Neither branches on the value for any control flow, gating, or persisted state.
- **Tests**: `grep -rn "converged" VarioWinReborn/tests/` returns **zero matches** — no existing
  test anywhere asserts on `AutoFitResult::converged`'s value.

Given this, tightening `converged`'s meaning (require *both* the cost-improvement *and*
gradient-norm criteria) is a genuinely safe change: it cannot break any existing test (none checks
it) and it can only *improve* the one production consumer's accuracy (a stalled fit that used to
print "converged" will now correctly print something else). This also matches the field's own
pre-existing doc comment, which already hedged: `"converged=false just means... not that the
result is unusable"` — the field was never a promise about fit quality, only about the optimizer's
own stop reason, and making that reason more truthful is a strict improvement, not a breaking
redefinition of a contract anything relies on.

However, a single tightened boolean alone would **lose information** the GUI step (below) needs:
"stopped because ran out of iterations while still improving" and "stopped because stuck in an
ill-conditioned stall" are both `converged == false` but call for different user-facing messages.
So this design adds:

- **`bool stalled`** — `true` exactly when the cost-improvement criterion fired but the
  gradient-norm criterion did not (the previously-mislabeled "false convergence" case).
  `converged` and `stalled` are mutually exclusive; both `false` means "ran to `maxIterations`
  while the cost was still genuinely improving" (the ordinary "give it more iterations" case,
  unchanged from today).
- **`double finalGradientNorm`** — the gradient-norm value at the most recently evaluated
  iterate, always populated (not just on a stall) — a diagnostic a future caller (or a developer
  investigating a fit) can inspect directly rather than only getting a boolean verdict.

This was judged preferable to inventing a `ConvergenceReason` enum: three flat fields
(`converged`, `stalled`, `finalGradientNorm`) cover every state this optimizer can actually be in,
match the codebase's existing flat-struct convention (`AutoFitResult` has no enums anywhere today),
and require no changes to the one existing consumer beyond adding one more `? :` branch.

## Which functions need the fix: both

`autoFitAnisotropic` (added in Plan 15) contains a byte-for-byte structural copy of
`autoFitUnivariate`'s convergence-check loop (confirmed by reading both in full — see
`auto_fit.cpp` lines ~296-357 and ~446-502). Plan 15's own final review already independently
re-encountered this exact failure mode for the anisotropic path (Power-exponent seed `1.0`,
documented in `recoversAnisotropicAndPowerStructuresTogether`'s test comment as "a genuine
ill-conditioned LM stall"), fixed there only by changing that one test's seed — the identical
narrow workaround pattern Plan 10 used for the univariate path. Fixing only `autoFitUnivariate`
would leave the anisotropic path (the more complex, more collinearity-prone fit, since it has more
free parameters per structure) with the exact same undetected gap. Both functions get the
identical fix (same threshold constants, same logic, shared via the same anonymous-namespace
helper), since they already share the same duplicated loop pattern and there is no reason for
their convergence semantics to diverge.

## Behavior-preservation: the fix does not change the optimizer's trajectory

The break condition changes from `if (!stepAccepted || converged) break;` to
`if (!stepAccepted || converged || stalled) break;`. Because `converged` and `stalled` are set from
disjoint branches of the exact same `if (improvement < 1e-12 * (cost + 1e-12))` test that
previously set only `converged`, the union `(converged || stalled)` fires in **exactly the same
set of circumstances** the old bare `converged` used to. This means: for every existing test and
every existing caller, `theta`'s final value, `finalCost`, and `iterations` are **bit-for-bit
unchanged** — the loop stops at the same point it always did. Only the *classification* of that
stop (via the new `converged`/`stalled` split) is new. This is a deliberate, low-risk design
choice: this fix corrects what the optimizer *reports*, not what it *does* — changing the latter
(e.g. trying to escape the stall) is explicitly out of scope (see Scope, above).

## GUI: `ModelTabWidget` status message

`ModelTabWidget::runAutoFit()` (isotropic and anisotropic branches both build a
`.arg(result.converged ? "converged" : "stopped")` status string) is the fix's one production
consumer. Both call sites get a three-way message instead of the current two-way one:

```cpp
QString convergenceWord = result.converged
    ? "converged"
    : (result.stalled
           ? "stalled (ill-conditioned fit -- try different initial values)"
           : "stopped");
```

This directly answers the task's "what should the GUI do differently" question: a genuinely stuck
fit now tells the user to change their initial guess (the actual, actionable remedy — a different
starting point moves the optimizer out of the collinear region, as every one of the ledger's own
fixes did by changing a test's seed) instead of silently reporting success on a fit that is
materially wrong. This matches `ModelTabWidget`'s existing status-reporting convention exactly (a
single `statusLabel_->setText(...)` sentence per action, no new UI chrome, no new widgets, no
behavior change to what values get written back into the spin boxes — those are unconditionally
written today regardless of `converged`, and stay that way, since a stalled *and* a maxed-out
result are both still "the best the optimizer found," just not to be described as "converged").

## Testing approach

Reuses this codebase's existing "noiseless synthetic recovery" test convention
(`test_auto_fit.cpp`'s `syntheticFrom`/`syntheticMultiDirectionFrom` helpers) for both the positive
(genuine convergence) and negative (stall) cases, rather than inventing a new test style:

- **Genuine convergence, isotropic:** reuse `recoversKnownSingleStructureParameters`'s exact
  setup (already known to converge to `finalCost < 1e-6` from a moderately-wrong seed) — assert
  `result.converged == true` and `result.stalled == false`.
- **Ill-conditioned stall, isotropic:** the exact historically-diagnosed scenario from the ledger
  — Power true model `(sill=2.0, exponent=1.2)`, initial guess `(sill=1.0, exponent=0.5)` (Plan
  10's own original, pre-adjustment seed, explicitly on record in the progress ledger as the
  diagnosed stall) — assert `result.converged == false` and `result.stalled == true`.
- **Genuine convergence, anisotropic:** reuse `recoversKnownAnisotropicParametersFromMultipleDirections`'s
  exact setup (already known to converge cleanly) — assert `converged == true`, `stalled == false`.
- **Ill-conditioned stall, anisotropic:** the exact historically-diagnosed Plan 15 scenario —
  `recoversAnisotropicAndPowerStructuresTogether`'s dataset with the Power exponent seeded at its
  *original* (pre-fix) value of `1.0` instead of the test's current `0.9` — the seed Plan 15's own
  test comment documents as reproducibly stalling at "~840, nowhere near noiseless-data machine
  precision" — assert `converged == false`, `stalled == true`.
- **GUI:** a `ModelTabWidgetTest` case that drives a stall through `runAutoFit()` (same seed as the
  isotropic stall case above, via the GUI's spin boxes) and asserts the status label's text
  contains `"stalled"`, distinct from a passing `autoFitUpdatesSpinBoxesTowardBetterFit`-style case
  whose status text contains `"converged"`.

Because the fix is provably behavior-preserving for the optimizer's trajectory (see above), no
existing test's numeric assertions (`sill`/`range`/`finalCost` tolerances) are put at risk by this
change — the only new risk is the new tests themselves not reproducing the documented seeds'
behavior under the codebase's *current* state (possible drift since Plan 10/15 were written); the
implementation plan instructs the implementer to verify against the actually-compiled test and
adjust the seed via the same investigate-before-adjusting discipline the ledger already establishes
as this project's convention, rather than weakening the assertions, if drift is found.

## Open questions for the user

**Not a blocker, but flagged per the task's explicit instruction to surface it rather than decide
silently:** this design tightens `AutoFitResult::converged`'s meaning (previously: cost stopped
improving; now: cost stopped improving *and* the gradient actually vanished). The investigation
above found zero production or test consumers that would behave differently as a result — but
`converged` is a public field on a public struct (`vw::model::AutoFitResult`, declared in
`auto_fit.hpp`), and this repository does not have external consumers outside itself to check. If
there is any use of `vw::model::autoFitUnivariate`/`autoFitAnisotropic` this investigation could
not see (e.g. a script, a notebook, an external tool consuming this library), a stricter
`converged` could change its behavior. Recommended default: proceed with tightening `converged`
(as designed above) since the in-repo evidence supports it being safe and it is the more correct
semantics going forward — but this is the one genuine judgment call in this design or its
alternative — the user should confirm before implementation, in case there is a consumer outside
this investigation's reach.

No other open questions identified as blocking. The gradient-norm formula, threshold, and both
target functions were all confirmed against the actual source rather than assumed from the ledger
alone.
