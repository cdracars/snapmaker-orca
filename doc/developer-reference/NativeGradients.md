# Native gradient fork

This experimental fork adds nonlinear Hermite curves and independent part
domains to Snapmaker's Local-Z planner. It does not approximate curves with
color bands or split the project's meshes. It is not an official Snapmaker
release. The fork uses a separate application settings key. CMake generates
`NativeBuildIdentity.hpp` from `version.inc` for both the CLI and GUI. The
acceptance checks inspect the generated G-code version and hash both the
executable and engine DLL; package metadata alone does not qualify a build.

The product version is `2.5.0-native-gradients.1`. Native projects retain the
`Snapmaker_Orca` Application prefix with that version. Stock Snapmaker 2.4.2's
CLI rejects the newer minor version, so it cannot silently slice a nonlinear
project as a linear gradient. Do not remove the version label to force import.
The fork skips official binary update checks because official binaries cannot
execute these fields. Help's update action points to this fork's source and build
instructions. Profile synchronization remains on its existing path.

## Representation and execution

Existing mixed-filament rows remain valid. Two optional tokens extend them:

- `rc` followed by anchors separated by `|`. Each anchor uses `:` between
  its `x,y` or `x,y,incoming tangent,outgoing tangent` fields. For example,
  `rc0:0.8:0:0|0.4:0.35:0:0|1:0.2:0:0`.
- `rp1` requests a separate gradient domain for each eligible native part.
  `rp0` retains the object domain.

The existing `r1/start/end` token enables the gradient. A nonempty custom curve
takes precedence over its linear range. Zero endpoint tangents give smoothstep.
Missing or `nan` tangents use the default Fritsch-Carlson slopes. This follows
OrcaSlicer's [FilamentMixer implementation at 580338b](https://github.com/OrcaSlicer/OrcaSlicer/blob/580338b4b534a4bf68f01e56ef797e42aa1ca424/src/libslic3r/FilamentMixer.cpp).
Custom curve shares clamp to 10% through 90%, matching that representation.
The sampler evaluates the cubic at each native layer's gradient progress.
Active advanced gradients require two ingredients without a manual pattern.

Full domain and infill subdivision are required for the new modes. The mix
dialog enables those settings when an advanced gradient is applied. Choose
sublayer height bounds that accommodate the curve. Nonlinear execution fails
when a sampled sublayer would exceed those bounds, rather than flattening the
curve to satisfy them.
The first layer follows the existing unsplit path. Its nominal height is not
subject to sublayer bounds; later generated sublayers remain checked.

The print-only model compiler assigns distinct internal virtual recipes to
each eligible part. It uses the slicer's effective region settings, including
wall and infill selectors. Unrelated physical-feature assignments survive. The Local-Z planner then measures its domain separately.
The editable model's geometry, IDs and recipe assignments are unchanged.
Painted and fuzzy volumes use independent part domains too. Paint-only gradient
references allocate aliases even when the unpainted base is physical. Only the
print copy remaps MMU facet states, preserving split triangles, implicit defaults,
physical paint and the separate fuzzy-facet annotation. Repeated compilation
compares derived paint contents before invalidating cached objects; real paint
edits and alias-map changes still invalidate them. Fuzzy settings and painted
fuzzy regions retain those aliases through the native perimeter pipeline.
See the [painted/fuzzy acceptance guide](https://github.com/cdracars/yab3u1/blob/feat/snapmaker-native-gradients/docs/snapmaker-painted-gradients.md).

Parameter modifiers, height ranges and material overrides resolve against the originating part's
print-only recipe aliases. Nested modifiers inherit that part context. A physical
filament override can replace the gradient in a band without restarting or
truncating its full part domain. Shared modifiers get a separate alias for each
part they overlap. Material region settings are folded into the print copy with
native precedence; editable material assignments remain unchanged.

Native 3MF now persists shared material records and volume bindings. The
versioned `<materials version="1">` table in `Metadata/model_settings.config`
contains `<material id="...">` records with `metadata` entries typed as
`attribute` or `config`. Parts reference them with `material_id`. Configuration
uses native option serialization; attributes retain escaped text and whitespace.
Unused records survive. Existing destination IDs are preserved and imported
bindings use suffixed IDs. Invalid tables, unknown options, invalid values and
undefined references fail explicitly, including when the caller enables general
forward-compatibility substitutions.

The material integration tests load the actual three-part fixture, save and
reload twice, and slice the restored model. Set `SNAPMAKER_MATERIAL_TEST_OUTPUT`
to a fresh directory to retain both saved files. Reader fixtures exercise
malformed records and occupied IDs. Actual parameter modifiers, height ranges
and serialized material projects have independent toolpath checks in the
[YAB material acceptance guide](https://github.com/cdracars/yab3u1/blob/feat/snapmaker-native-gradients/docs/snapmaker-material-overrides.md).
YAB preserves the table only for explicit native-fork output. Other targets
refuse it. The internal filament count retains the existing engine limit.

The CLI export follow-up removes the reduced-setting workaround. Static enum
vectors now receive their definition's name table, and offscreen thumbnail
rendering uses an explicit shader without GUI preferences. Standard build items
also receive plate membership when input plate metadata is absent. The full
configuration now saves and reloads in the native integration test. See
[CLI project export](CliProjectExport.md) for its actual-file acceptance.
[GUI project save](GuiProjectSave.md) covers the later native-dialog checks and
the material-table import repair.

The mix dialog offers linear and smooth curves, retains imported custom curves,
and exposes per-part restart. Its preview samples the selected curve. Custom
anchor editing remains available in the originating project editor.

![Imported custom curve with per-part restart enabled](images/native-gradient-controls.jpg)

The native dialog was checked with an imported custom-curve project. Applying
per-part restart and reopening the editor retained the curve and checkbox.
The earlier Windows Save As automation timed out and did not establish
saved-file persistence. The later [GUI save/reload acceptance](GuiProjectSave.md)
checks saved archives and downstream slicing separately.

## Build and checks

Use the normal Windows build prerequisites, including native Perl and CMake
3.31.x. Build dependencies before configuring the application:

```powershell
cmake -S deps -B build-gradient-deps -G "Visual Studio 17 2022" -A x64 -DDESTDIR="$PWD/build-gradient-deps/prefix" -DCMAKE_BUILD_TYPE=Release
cmake --build build-gradient-deps --config Release --target deps
cmake -S . -B build-gradients -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH="$PWD/build-gradient-deps/prefix/usr/local" -DOPENSSL_ROOT_DIR="$PWD/build-gradient-deps/prefix/usr/local" -DBUILD_TESTS=ON
cmake --build build-gradients --config Release
```

The curve-only Catch2 target can run while the full dependencies build:

```powershell
cmake -S tests/gradient_curve -B build-gradient-unit -G "Visual Studio 17 2022" -A x64
cmake --build build-gradient-unit --config Release
ctest --test-dir build-gradient-unit -C Release --output-on-failure
```

The standalone target passed 13,134 assertions in three cases. After adding
painted/fuzzy coverage, all 20 native cases passed 13,264 assertions. These include
a material API slice using the committed three-part 3MF. Each native run used
`--order rand --warn NoAssertions --rng-seed 0xBEEF`. The combined native,
legacy serialization, gradient and resolution selection passed 22,215
assertions in 56 cases after the painted/fuzzy changes.

Twelve actual modifier projects pass independent G-code checks for physical
filament overrides, per-part domains, introduced gradients, nested modifiers
and density effects. Five production-session downloads also slice and retain
those measured effects. All 18 earlier gradient projects pass their behavior
checks on the same staged engine. The YAB acceptance guide records the source,
engine and G-code hashes.

Generated curves and sample positions exercise interpolation and bounds;
malformed inputs exercise the parser. Model integration tests cover
feature-specific assignments, inactive data, modifiers and the filament limit.

A broader `[native],[MixedFilament]` run completed 225 cases with 215 passes,
seven failures, one skip and two expected failures. Six failing cases contain
assertion-free sections under `--warn NoAssertions`. The seventh is the unchanged
hidden `config_extruder cascade` test labelled `CURRENT BUG`, selected by the
explicit tag filter. This is not a clean full-suite result.

The full Windows GUI and CLI build completed. All 18 prepared projects produced
G-code in the native fork. Independent toolpath checks cover nonlinear behavior,
independent domains on three unequal-height parts, wall-only assignments, reversed
ingredients, inactive controls and a painted parrot. Both legacy linear controls
had equal measured physical shares in stock 2.4.2 and the fork. A curve outside
the configured sublayer bounds was rejected without G-code.

Six return conversions sliced in Bambu Studio 2.9.1.70 and OrcaSlicer 2.5.3.
These use a pinned Bambu destination-profile base and do not establish a production
Orca profile adapter. Sixteen independent forward and return archive comparisons
passed. See YAB's [acceptance record](https://github.com/cdracars/yab3u1/blob/feat/snapmaker-native-gradients/docs/snapmaker-native-gradients.md)
for commands and scope. No physical print or optical color claim follows from
these checks.

The actual-file first-layer regression uses the prepared smooth cube. It checks
a 0.3 mm unsplit first layer, later sublayers within 0.01 through 0.2 mm, and a
paired invalid 0.15 mm upper bound that must still fail without G-code:

```powershell
python tests/gradient_curve/check_first_layer.py <cube-smooth-object.3mf> <slicer.exe> <fresh-output>
```

The original native build rejected the valid case. The regression records both
case hashes and the executable and engine DLL hashes. Every archive member
other than project settings must match the source file.
