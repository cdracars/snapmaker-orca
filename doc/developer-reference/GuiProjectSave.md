# GUI project save and reload

The GUI now imports a project's material table before its separately cloned
objects reach background slicing. Previously, opening a shared-material project
terminated in `flatten_material_overrides`: the copied parts retained material
IDs but their destination model had no corresponding records.

`Model::copy_materials` copies the complete table, including unused records,
and returns the binding map. Existing destination IDs remain intact. Collisions
receive unused suffixed IDs without consuming IDs reserved by incoming records.
The GUI copies each source table once and rebinds cloned parts to preserve sharing.
Resetting a project clears its old material table. The editable source model is
unchanged, and a copy into the same model retains its existing identities.

The focused material-import regression checks sharing, attributes, unused
records, collisions, independent configuration copies and print preparation.
The final native/configuration selection passes 39 cases with 15,710 assertions
using `--order rand --warn NoAssertions --rng-seed 0xBEEF`. The Windows build
returns zero.

## Actual GUI acceptance

Windows Computer Use drove the native Open and Save As dialogs. Six actual 3MF
projects were saved twice. Both generations of every project were reopened in
the GUI, checked independently as archives and reloaded by the CLI for slicing.
The run contains 12 accepted GUI saves, 12 GUI reopens and 18 source/reload slices.
It covers shared materials, enum vectors, height-range modifiers, painted and
fuzzy parts, and an 81,686-triangle parrot with five gradients.

The independent archive comparisons retain world geometry and placement,
material records and bindings, local overrides, modifier roles, paint, curves,
part flags, height ranges and selected process settings. Curves are compared as
parsed values because the GUI writes additional decimal digits. See the
[companion acceptance guide](https://github.com/cdracars/yab3u1/blob/feat/snapmaker-native-gradients/docs/snapmaker-gui-save-as.md)
for the hashed inputs, outputs, runtime and checks.

Independent G-code checks retain the distinct part shares, opposite physical
paint and fuzzy subdivisions/displacement. The parrot's maximum outer-wall
tool-share difference is 0.013 percentage points. All project-setting values
are identical between the first and second saved generations.

![Second GUI-saved parrot reopened in the native fork](images/gui-save-as-parrot.png)

The parrot source and preparation are recorded in the companion
[actual-file provenance](https://github.com/cdracars/yab3u1/blob/feat/snapmaker-native-gradients/docs/nonlinear-part-gradients.md#actual-files-and-execution).

## Preset declarations and limits

The GUI honors native `different_settings_to_system` declarations when loading
installed presets. CLI-only fixtures had changed fuzzy dimensions and enum
values without declaring those overrides. The companion's corrected GUI
derivatives change only these declarations. Original fixtures and earlier
receipts remain unchanged. Undeclared base values can follow installed preset
updates; this acceptance does not claim to freeze every base-preset value.

One test process stalled after its first save in the AMD OpenGL driver's
`SwapBuffers` path. Its saved archive passed checks and reopened in a fresh
process. The subsequent matrix completed in that process without another stall.
This change does not claim to fix the graphics-driver stall.
The [AMD follow-up](AmdOpenGLStall.md) records the unchanged-driver reproduction
attempt and calibrated response probe. The stall remains unresolved.

These results cover Windows native-fork persistence. Other operating systems,
physical prints and optical color remain unverified. The parrot retains its
earlier support-tree and plate-exclusion diagnostics; its support quality is
not qualified.
