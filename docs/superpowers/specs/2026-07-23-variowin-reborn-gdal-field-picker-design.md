# VarioWin Reborn — GDAL Vector Field-Picker UI Design

## Background

One of the remaining items from the whole-codebase improvement-ideation review (see
`.superpowers/sdd/progress.md`, "Remaining ideation items" note after Plan 12). Plan 9 (GDAL Modern
I/O) added `vw::io::gdal::readVectorPoints` for loading CSV/SHP/GeoPackage vector files, and its own
final review found and fixed a real HIGH-severity bug: `Project::loadVectorFile` could silently pick
a wrong/non-numeric field as the "value" column (fixed in commit `60485ea` by adding a numeric-type
filter to `readVectorPoints` itself, so non-numeric fields never reach `Project` at all). That fix
closed the *wrong-type* half of the problem. It did not touch the other half: when a file has
**multiple** numeric fields (e.g. a shapefile with both `gold` and `silver` assay columns), the app
still has no way for a user to choose — it silently uses whichever one happens to be first.

## Gap verification (done first, against current code, not assumed)

Read `VarioWinReborn/src/gui/Project.cpp`'s current `loadVectorFile` (lines 123-193 as of this
design). The exact line:

```cpp
const std::string valueFieldName = table.points[0].attributes[0].first;
```

This takes the first attribute of the first point — full stop. There is no field count check, no
user prompt, and no way to influence the choice short of removing every other numeric field from the
source file before loading. `VectorTable::fieldNames` (declared in
`VarioWinReborn/src/io/gdal/include/vw/io/gdal/vector_reader.hpp`) already carries the complete,
ordered list of numeric field names discovered by `readVectorPoints` — `Project::loadVectorFile`
currently ignores it entirely except implicitly through `table.points[0].attributes`. **The gap is
real and exactly as the ideation item describes it.**

By contrast, `Project::loadGeoEas` already takes an explicit `valueColumn` parameter, and
`DataTabWidget` already has a working inline column-picker for it (`xColumnCombo_`/`yColumnCombo_`/
`valueColumnCombo_`, populated by `peekGeoEasVariableNames()`, confirmed via `confirmLoad()`) — this
plan brings the vector path up to the same standard, reusing the same UI convention rather than
inventing a new one.

## Goal

When a loaded vector file has more than one numeric field, the user picks which one becomes the
dataset's value column, via an inline combo box in the Data tab matching the GeoEAS picker's existing
look and interaction pattern. When it has exactly one, behavior is unchanged: load immediately, no
extra click.

## Scope

**In scope:**
- `Project::loadVectorFile` gains a `valueField` parameter (default empty = auto-select-if-single).
  With 2+ numeric fields and no `valueField` given, it now **fails with a clear error** instead of
  silently guessing — the fix for the actual bug.
- `Project::vectorValueField()` getter + `vectorValueField_` member, persisted in the `.vwproj`
  recipe (`dataset.vectorValueField`) so a reload doesn't require re-picking — same pattern as
  `geoEasXColumn_`/`geoEasYColumn_`/`geoEasValueColumn_` in `dataset.geoEasColumns`.
- `peekVectorFieldNames(path)` free function (mirrors `peekGeoEasVariableNames`) so the GUI can list
  a file's numeric fields before committing to a load.
- `DataTabWidget`: an inline "Value field:" combo box + a confirm button, shown/populated whenever a
  browsed vector file has 2+ numeric fields; skipped (immediate load) when it has exactly 1.
- `DataTabWidget::refreshFromProject()` repopulates the vector picker from the reopened project's
  recorded field, mirroring how it already repopulates the GeoEAS column combos.

**Out of scope:**
- Non-numeric field display/selection — `readVectorPoints` already filters those out entirely (Plan
  9's fix); this plan only adds choice among the numeric fields that remain.
- Multi-variable datasets (picking *multiple* fields to load simultaneously) — `Project`/`Dataset`
  are univariate throughout this codebase today (same scope boundary Plan 13's LOOCV design and
  Plan 14's transforms design both already drew); out of scope here too.
- Changing GeoEAS's own already-working column picker — untouched, used only as the convention
  template.

## Design: `Project::loadVectorFile` signature change

```cpp
bool loadVectorFile(const QString& path, const QString& valueField = QString(),
                     QString* errorMessage = nullptr);
```

Parameter order (`path`, selection-params, `errorMessage`) matches `loadGeoEas(path, xColumn,
yColumn, valueColumn, errorMessage)`'s existing convention exactly.

Behavior:
- `valueField` empty + exactly 1 numeric field in the file → auto-select it (today's behavior for the
  common case, preserved byte-for-byte — every existing test fixture (`fixtures/points.csv`) has
  exactly one numeric field, so no existing call site needs to change its *intent*, only one needs a
  mechanical positional-argument fix, see Migration note below).
- `valueField` empty + 2+ numeric fields → **fail** with
  `"File has N numeric fields; specify which one to use as the value column."` — this is the actual
  bug fix. No more silent first-field guessing.
- `valueField` non-empty → used directly if present among `table.fieldNames`; fails with a named
  "field not found" error otherwise (e.g. a stale `.vwproj` referencing a field a since-edited source
  file no longer has).

**Migration note (a deliberate, disclosed behavior change, not a regression):** a `.vwproj` file
saved *before* this feature existed, whose vector source file has 2+ numeric fields, will — on next
open — get a clear "specify which field" error instead of the old silent (possibly wrong) auto-pick.
This is strictly better (a visible, actionable failure replacing a silent correctness bug) but is a
real behavior change for that one pre-existing edge case, worth stating plainly rather than leaving
implicit. Any `.vwproj` whose vector source has exactly one numeric field — the only case the old
code could have loaded correctly by construction — round-trips with zero behavior change.

**One real backward-compatibility fix required in-repo:** `tests/test_project.cpp`'s
`loadVectorFileFailsGracefullyOnBadPath` currently calls
`project.loadVectorFile("fixtures/DOES_NOT_EXIST.csv", &error)`, relying on the *old* 2-argument
overload where the second positional parameter is `errorMessage`. Under the new 3-parameter order
that same call would try to bind a `QString*` to `const QString& valueField` and fail to compile.
This is the one existing call site (of 7 found via `Grep` across the whole tree) that needs a
mechanical update to `project.loadVectorFile("fixtures/DOES_NOT_EXIST.csv", QString(), &error)` — the
other 6 either pass only `path` (unaffected) or are being rewritten by this same plan anyway
(`Project::loadFromFile`, `DataTabWidget::browseAndLoadVectorFile`). Caught by direct `Grep`, not
assumed.

## GUI placement decision

**Inline combo box in the Data tab, not a modal dialog** — matching this app's one existing
column-picker convention (GeoEAS's `xColumnCombo_`/`yColumnCombo_`/`valueColumnCombo_` +
`confirmButton_`, populated by a "peek" call, confirmed by an explicit button click) rather than
introducing a second, inconsistent UI pattern for what is conceptually the same kind of choice. The
task brief explicitly allowed either; inline combo is chosen for consistency, matching the app's own
established precedent rather than either developer's or the ideation review's stated preference.

Concretely, mirroring `openFile()`/`confirmLoad()`'s existing split (documented in
`DataTabWidget.hpp` as "testable without an interactive dialog"):
- `DataTabWidget::openVectorFile(path)` (new public slot) — calls `peekVectorFieldNames(path)`. If
  exactly one field, loads immediately (no picker shown — matches the "skip the picker" UX decision
  below). If 2+, populates a new `vectorValueFieldCombo_` and enables a new `vectorLoadButton_`,
  requiring an explicit click before loading. `browseAndLoadVectorFile()` (existing private slot,
  wraps `QFileDialog`) is trimmed to just get the path and call this.
- `DataTabWidget::confirmVectorLoad()` (new public slot) — loads
  `pendingVectorFilePath_`/`vectorValueFieldCombo_->currentText()`. Directly testable without a
  dialog, same reason `confirmLoad()` is split out today.
- After a successful load, the combo/button/pending-path are **left as-is** (not cleared) — same as
  GeoEAS's `pendingFilePath_`/`confirmButton_` staying populated after `confirmLoad()`, so the user
  can pick a *different* field from the same already-browsed file and reload without re-browsing.

**Single-numeric-field case: skip the picker, auto-select.** Decided per the task brief's own
framing of "sensible UX" — the common case (one value column) stays exactly as low-friction as it is
today, zero extra clicks. Only when there's a genuine choice to make does the picker appear at all.

**Staleness fix folded in (matching this codebase's established convention of not leaving stale
picker state — the exact bug class Plan 9's final review and Plan 14's Task 3 both hit):**
`browseAndLoadVectorFile()` already clears the GeoEAS column combos after a vector load (existing
code, Plan 9's fix). Symmetrically, `confirmLoad()` (GeoEAS) currently does **not** clear the vector
picker's state after a GeoEAS load — a real, previously-undetected instance of the same staleness gap
class, now closed as part of this plan by clearing `vectorValueFieldCombo_`/`pendingVectorFilePath_`/
disabling `vectorLoadButton_` there too.

## Persistence (Plan 12 recipe interaction)

Exact precedent: `geoEasColumns: {x, y, value}` inside `dataset` when `loader == "geoeas"`. This plan
adds `vectorValueField: "<field name>"` inside `dataset` when `loader == "vector"`, written
unconditionally by `saveToFile()` (empty string when no dataset or field recorded, matching how
`geoEasColumns` is written unconditionally too — see `saveToFile`'s existing `if
(datasetSourceKind_ != DatasetSourceKind::None)` guard, not further conditioned on the loader).
`loadFromFile()` reads it via `datasetObj.value("vectorValueField").toString()` (defaults to empty
`QString` when absent — the exact mechanism that makes old `.vwproj` files degrade gracefully per the
Migration note above, not crash or silently misbehave) and passes it straight through to
`loadVectorFile`'s new parameter.

Field **name**, not index, is stored — deliberately, unlike GeoEAS's index-based `geoEasColumns`.
GeoEAS's columns are positional by file-format definition (the file's own header row defines column
order, which `loadGeoEas`'s `xColumn`/`yColumn`/`valueColumn` integer parameters already index into).
A GDAL vector file's field *order* is not something this codebase's own code controls or guarantees
stable across re-reads/driver versions the way GeoEAS's fixed-format header is; the field *name* is
the stable, human-meaningful identity a user actually picked. This also produces a much clearer error
message on replay if the source file changes shape ("field \"gold\" not found" vs. a wrong index
silently reading a different column).

## Error handling

- `loadVectorFile` with an ambiguous (2+-field, unspecified) file: `errorMessage` names the field
  count so the caller (GUI or a hand-written `.vwproj`) knows exactly what to do next.
- `loadVectorFile` with a `valueField` absent from `table.fieldNames`: named "field not found" error
  (covers both a user typo in a future scripting path and the stale-`.vwproj`-after-file-edit case).
- `peekVectorFieldNames` returns an empty list on any failure (open error, zero numeric fields) and
  fills `errorMessage` — `DataTabWidget::openVectorFile` treats an empty result exactly like today's
  existing "no usable attribute field" failure path, just one step earlier (before any load is
  attempted, rather than after).

## Testing approach

`Project`-level (`tests/test_project.cpp`): a new 2-numeric-field CSV fixture
(`tests/fixtures/points_multi_value.csv`, `gold`/`silver` columns, matching this repo's naming
convention set by `GOSSAN.DAT`'s own gold/silver columns) drives: ambiguous-fields-without-a-choice
fails with the right message; an explicit valid field name loads correctly and records
`vectorValueField()`; an explicit invalid field name fails with the right message; the existing
single-field fixture's auto-select path is unchanged (no new test needed — existing
`loadVectorFileLoadsCsvPoints` already covers it, byte-for-byte, once the one positional-argument
fix above is applied); save/reload round-trips `vectorValueField` through a temp `.vwproj`.

`DataTabWidget`-level (`tests/test_data_tab_widget.cpp`): `openVectorFile()` on the single-field
fixture loads immediately with the picker left disabled/empty (mirrors existing
`confirmLoadPopulatesTableAndProject`'s assertion style); `openVectorFile()` on the multi-field
fixture populates the combo and leaves `project_` untouched until `confirmVectorLoad()` is called;
`confirmVectorLoad()` after selecting the second field loads that field, not the first;
`refreshFromProject()` after a multi-field vector load repopulates the combo with the recorded field
selected.

## Open questions for the user

None identified as blocking — this is a small, tightly-scoped gap-closing feature with a direct
existing UI convention (GeoEAS's picker) to follow, and the one real design choice with more than one
reasonable answer (field *name* vs. index for persistence) has a clear, defensible answer given
GDAL's field-order is not a first-class guarantee in this codebase, unlike GeoEAS's fixed columns.
Flagged for visibility, not because it's ambiguous: the "old ambiguous `.vwproj` now fails instead of
silently guessing" migration behavior (see Migration note above) is a judgment call made without
asking — it is unambiguously the more correct behavior (a visible failure beats a silent
possibly-wrong pick, the same principle Plan 9's original fix and this whole feature are grounded in)
so it was not treated as something needing a go/no-go decision, but a human reviewing this design
should know it's there.
